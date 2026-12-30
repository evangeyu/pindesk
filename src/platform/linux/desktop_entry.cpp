// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Launcher entry for the running executable, written into the user's own folders.
#include "core/i18n.h"
#include "platform/platform.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>

namespace pd::platform {

namespace {

QString iconPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/icons/hicolor/scalable/apps/pindesk.svg");
}

QString quoted(const QString &path)
{
    // Desktop entry quoting for the Exec key.
    if (!path.contains(QLatin1Char(' ')))
        return path;
    QString escaped = path;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString commentLines()
{
    return QStringLiteral("Comment=Capture a region and keep it on the desktop\nComment[zh_CN]=%1\n")
        .arg(i18n("Capture a region and keep it on the desktop", Language::Chinese));
}

void refreshDesktopCaches()
{
    // KDE finds the entry through its service cache; rebuilding is quick and optional.
    const QString tool = QStandardPaths::findExecutable(QStringLiteral("kbuildsycoca6"));
    if (tool.isEmpty())
        return;
    QProcess process;
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());  // it announces itself on stderr
    process.start(tool, {QStringLiteral("--noincremental")});
    process.waitForFinished(15000);
}

}  // namespace

QString desktopEntryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + QLatin1Char('/') + desktopId()
        + QStringLiteral(".desktop");
}

QString installedDesktopEntry()
{
    return QStandardPaths::locate(QStandardPaths::ApplicationsLocation, desktopId() + QStringLiteral(".desktop"));
}

bool installDesktopEntry(QString *message)
{
    const QString exe = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    const QString path = desktopEntryPath();
    const QString exec = quoted(exe);
    if (!QDir().mkpath(QFileInfo(path).absolutePath()) || !QDir().mkpath(QFileInfo(iconPath()).absolutePath())) {
        if (message)
            *message = i18n("Cannot create the folder %1").arg(QFileInfo(path).absolutePath());
        return false;
    }

    QFile::remove(iconPath());
    QFile::copy(QStringLiteral(":/pindesk/pindesk.svg"), iconPath());
    QFile::setPermissions(iconPath(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);

    // KWin grants org.kde.KWin.ScreenShot2 to the program whose executable is the first
    // word of Exec in an entry that asks for it with X-KDE-DBUS-Restricted-Interfaces.
    QString text;
    text += QStringLiteral("[Desktop Entry]\nType=Application\nName=PinDesk\n");
    text += QStringLiteral("GenericName=Screenshot pins\nGenericName[zh_CN]=%1\n").arg(i18n("Screenshot pins", Language::Chinese));
    text += commentLines();
    text += QStringLiteral("Exec=%1\nIcon=pindesk\nTerminal=false\nCategories=Utility;Graphics;\n").arg(exec);
    text += QStringLiteral("StartupNotify=false\nX-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2\n");
    text += QStringLiteral("Actions=Capture;CaptureCopy;Toggle;UndoClose;Manage;\n\n");
    const struct {
        const char *id;
        const char *name;
        QString zh;
        const char *args;
    } actions[] = {
        {"Capture", "Capture and pin", i18n("Capture and pin", Language::Chinese), "capture"},
        {"CaptureCopy", "Capture to clipboard", i18n("Capture to clipboard", Language::Chinese), "capture --copy-only"},
        {"Toggle", "Show or hide all pins", i18n("Show or hide all pins", Language::Chinese), "toggle"},
        {"UndoClose", "Reopen the last closed pin", i18n("Undo close", Language::Chinese), "undo-close"},
        {"Manage", "Manage pins", i18n("Manage pins", Language::Chinese), "manage"},
    };
    for (const auto &a : actions) {
        text += QStringLiteral("[Desktop Action %1]\nName=%2\nName[zh_CN]=%3\nExec=%4 %5\n\n")
                    .arg(QLatin1String(a.id), QLatin1String(a.name), a.zh, exec, QLatin1String(a.args));
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.commit()) {
        if (message)
            *message = i18n("Cannot write %1: %2").arg(path, file.errorString());
        return false;
    }
    refreshDesktopCaches();
    if (message) {
        const bool kde = sessionInfo().desktop.contains(QLatin1String("KDE"), Qt::CaseInsensitive);
        *message = kde
            ? i18n("Written: %1\nIt starts %2\nOn KDE, KWin captures screen by screen from the next capture on.").arg(path, exe)
            : i18n("Written: %1\n"
                   "It starts %2\n"
                   "The desktop can now recognise this program by the entry and register its global shortcuts.").arg(path, exe);
    }
    return true;
}

bool uninstallDesktopEntry(QString *message)
{
    const QString path = desktopEntryPath();
    const bool existed = QFile::exists(path);
    if (existed && !QFile::remove(path)) {
        if (message)
            *message = i18n("Cannot delete %1").arg(path);
        return false;
    }
    QFile::remove(iconPath());
    refreshDesktopCaches();
    if (message)
        *message = existed ? i18n("Deleted: %1").arg(path) : i18n("No launcher entry was installed");
    return true;
}

// ---------------------------------------------------------------------------------------
// Start at login

QString autostartEntryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/") + desktopId()
        + QStringLiteral(".desktop");
}

bool autostartEnabled()
{
    return QFile::exists(autostartEntryPath());
}

bool setAutostart(bool on, QString *message)
{
    const QString path = autostartEntryPath();
    if (!on) {
        const bool existed = QFile::exists(path);
        if (existed && !QFile::remove(path)) {
            if (message)
                *message = i18n("Cannot delete %1").arg(path);
            return false;
        }
        if (message)
            *message = existed ? i18n("No longer starts at login (deleted %1)").arg(path) : QString();
        return true;
    }

    const QString exe = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    QString text;
    text += QStringLiteral("[Desktop Entry]\nType=Application\nName=PinDesk\n");
    text += commentLines();
    text += QStringLiteral("Exec=%1 background\nIcon=pindesk\nTerminal=false\nStartupNotify=false\n").arg(quoted(exe));
    QSaveFile file(path);
    if (!QDir().mkpath(QFileInfo(path).absolutePath()) || !file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0
        || !file.commit()) {
        if (message)
            *message = i18n("Cannot write %1: %2").arg(path, file.errorString());
        return false;
    }
    if (message)
        *message = i18n("Starts at login (%1)").arg(path);
    return true;
}

// ---------------------------------------------------------------------------------------
// Saved key bindings

bool forgetDesktopShortcuts(QString *message)
{
    // KDE keeps the bindings of an application whose shortcuts came through the portal in
    // its global shortcut service, under the application's desktop id. Once the program
    // has exited they are inactive, and the service drops inactive ones on request.
    const QString service = QStringLiteral("org.kde.kglobalaccel");
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface() || !bus.interface()->isServiceRegistered(service)) {
        if (message)
            *message = i18n("Please delete the shortcut bindings in this desktop's own settings");
        return true;
    }
    bool hadAny = false;
    bool allGone = true;
    // The second name is what KDE uses when it could not tell which application asked.
    for (const QString &component : {desktopId(), QStringLiteral("token_pindesk")}) {
        bool gone = false;
        // The portal releases the actions a moment after the program has left the bus.
        for (int attempt = 0; attempt < 20 && !gone; ++attempt) {
            QDBusMessage find = QDBusMessage::createMethodCall(service, QStringLiteral("/kglobalaccel"), QStringLiteral("org.kde.KGlobalAccel"),
                                                               QStringLiteral("getComponent"));
            find << component;
            const QDBusReply<QDBusObjectPath> path = bus.call(find, QDBus::Block, 3000);
            if (!path.isValid()) {
                gone = true;  // no such component
                break;
            }
            const QString iface = QStringLiteral("org.kde.kglobalaccel.Component");
            const QDBusReply<QStringList> before = bus.call(QDBusMessage::createMethodCall(service, path.value().path(), iface,
                                                                                           QStringLiteral("shortcutNames")),
                                                            QDBus::Block, 3000);
            if (before.isValid() && before.value().isEmpty()) {
                gone = true;
                break;
            }
            hadAny = true;
            bus.call(QDBusMessage::createMethodCall(service, path.value().path(), iface, QStringLiteral("cleanUp")), QDBus::Block, 3000);
            const QDBusReply<QStringList> after = bus.call(QDBusMessage::createMethodCall(service, path.value().path(), iface,
                                                                                          QStringLiteral("shortcutNames")),
                                                           QDBus::Block, 3000);
            if (!after.isValid() || after.value().isEmpty())
                gone = true;
            else
                QThread::msleep(200);
        }
        allGone = allGone && gone;
    }
    if (message) {
        if (!allGone)
            *message = i18n("The desktop still keeps this program's shortcut bindings; delete them in System Settings → Keyboard → "
                            "Shortcuts");
        else
            *message = hadAny ? i18n("The shortcut bindings the desktop kept for this program have been deleted")
                              : i18n("The desktop kept no shortcut bindings for this program");
    }
    return allGone;
}

}  // namespace pd::platform
