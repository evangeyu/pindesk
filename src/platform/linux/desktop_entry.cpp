// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// Launcher entry for the running executable, written into the user's own folders.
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
            *message = QStringLiteral("无法创建目录 %1").arg(QFileInfo(path).absolutePath());
        return false;
    }

    QFile::remove(iconPath());
    QFile::copy(QStringLiteral(":/pindesk/pindesk.svg"), iconPath());
    QFile::setPermissions(iconPath(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);

    // KWin grants org.kde.KWin.ScreenShot2 to the program whose executable is the first
    // word of Exec in an entry that asks for it with X-KDE-DBUS-Restricted-Interfaces.
    QString text;
    text += QStringLiteral("[Desktop Entry]\nType=Application\nName=PinDesk\n");
    text += QStringLiteral("GenericName=Screenshot pins\nGenericName[zh_CN]=截图贴图\n");
    text += QStringLiteral("Comment=Capture a region and keep it on the desktop\nComment[zh_CN]=截一块屏幕并贴在桌面上\n");
    text += QStringLiteral("Exec=%1\nIcon=pindesk\nTerminal=false\nCategories=Utility;Graphics;\n").arg(exec);
    text += QStringLiteral("StartupNotify=false\nX-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2\n");
    text += QStringLiteral("Actions=Capture;CaptureCopy;Toggle;UndoClose;Manage;\n\n");
    const struct {
        const char *id;
        const char *name;
        const char *zh;
        const char *args;
    } actions[] = {
        {"Capture", "Capture and pin", "截图并贴图", "capture"},
        {"CaptureCopy", "Capture to clipboard", "截图并复制", "capture --copy-only"},
        {"Toggle", "Show or hide all pins", "显示或隐藏全部贴图", "toggle"},
        {"UndoClose", "Reopen the last closed pin", "撤销关闭", "undo-close"},
        {"Manage", "Manage pins", "管理贴图", "manage"},
    };
    for (const auto &a : actions) {
        text += QStringLiteral("[Desktop Action %1]\nName=%2\nName[zh_CN]=%3\nExec=%4 %5\n\n")
                    .arg(QLatin1String(a.id), QLatin1String(a.name), QString::fromUtf8(a.zh), exec, QLatin1String(a.args));
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.commit()) {
        if (message)
            *message = QStringLiteral("无法写入 %1：%2").arg(path, file.errorString());
        return false;
    }
    refreshDesktopCaches();
    if (message) {
        const bool kde = sessionInfo().desktop.contains(QLatin1String("KDE"), Qt::CaseInsensitive);
        *message = kde
            ? QStringLiteral("已写入 %1\n指向 %2\nKDE 上从下一次截图起改用 KWin 逐屏原生取图。").arg(path, exe)
            : QStringLiteral("已写入 %1\n指向 %2\n桌面现在可按此条目识别本程序并登记全局快捷键。").arg(path, exe);
    }
    return true;
}

bool uninstallDesktopEntry(QString *message)
{
    const QString path = desktopEntryPath();
    const bool existed = QFile::exists(path);
    if (existed && !QFile::remove(path)) {
        if (message)
            *message = QStringLiteral("无法删除 %1").arg(path);
        return false;
    }
    QFile::remove(iconPath());
    refreshDesktopCaches();
    if (message)
        *message = existed ? QStringLiteral("已删除 %1").arg(path) : QStringLiteral("没有安装过启动器条目");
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
                *message = QStringLiteral("无法删除 %1").arg(path);
            return false;
        }
        if (message)
            *message = existed ? QStringLiteral("已取消登录时自动启动（删除 %1）").arg(path) : QStringLiteral("没有设置过登录时自动启动");
        return true;
    }

    const QString exe = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    QString text;
    text += QStringLiteral("[Desktop Entry]\nType=Application\nName=PinDesk\n");
    text += QStringLiteral("Comment=Capture a region and keep it on the desktop\nComment[zh_CN]=截一块屏幕并贴在桌面上\n");
    text += QStringLiteral("Exec=%1 background\nIcon=pindesk\nTerminal=false\nStartupNotify=false\n").arg(quoted(exe));
    QSaveFile file(path);
    if (!QDir().mkpath(QFileInfo(path).absolutePath()) || !file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0
        || !file.commit()) {
        if (message)
            *message = QStringLiteral("无法写入 %1：%2").arg(path, file.errorString());
        return false;
    }
    if (message)
        *message = QStringLiteral("已设置登录时自动启动（%1）").arg(path);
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
            *message = QStringLiteral("这个桌面的快捷键绑定请在它自己的设置里删除");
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
            *message = QStringLiteral("桌面仍保留着本程序的快捷键绑定，可在 系统设置 → 键盘 → 快捷键 里删除");
        else
            *message = hadAny ? QStringLiteral("已删除桌面为本程序保存的快捷键绑定") : QStringLiteral("桌面没有为本程序保存快捷键绑定");
    }
    return allGone;
}

}  // namespace pd::platform
