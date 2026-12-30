// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// macOS desktop integration: the app bundle takes the place of a launcher entry, and a property list
// in the user's LaunchAgents folder starts the program at login.
#include "core/i18n.h"
#include "platform/mac/mac_launch.h"
#include "platform/platform.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QStorageInfo>

#include <unistd.h>

namespace pd::platform {

namespace {

QString executable()
{
    return QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
}

QString bundle()
{
    return mac::bundleOf(executable());
}

}  // namespace

QString desktopEntryPath()
{
    return bundle();
}

QString installedDesktopEntry()
{
    return bundle();
}

// Nothing to write: Launchpad and Spotlight find the app where it is. But it has to be in a place that lasts.
bool installDesktopEntry(QString *message)
{
    const QString app = bundle();
    if (app.isEmpty()) {
        if (message)
            *message = i18n("This program has to be started from PinDesk.app");
        return false;
    }
    // From the disk image, or moved by the system to a random folder because it was started from Downloads.
    if (app.contains(QLatin1String("/AppTranslocation/")) || QStorageInfo(app).isReadOnly()) {
        if (message)
            *message = i18n("Move PinDesk.app to the Applications folder first and run this again from there (now it is in %1)").arg(app);
        return false;
    }
    if (message)
        *message = i18n("The program is %1").arg(app);
    return true;
}

bool uninstallDesktopEntry(QString *message)
{
    if (message)
        *message = i18n("%1 itself stays; move it to the Trash if you do not need it any more").arg(bundle().isEmpty() ? executable() : bundle());
    return true;
}

QString autostartEntryPath()
{
    return QDir::homePath() + QStringLiteral("/Library/LaunchAgents/") + desktopId() + QStringLiteral(".plist");
}

bool autostartEnabled()
{
    return QFile::exists(autostartEntryPath());
}

// The file takes effect at the next login. It is not loaded now, which would start the program a second time.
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
    if (!installDesktopEntry(message))
        return false;
    const QByteArray text = mac::launchAgent(desktopId(), executable());
    QSaveFile file(path);
    if (!QDir().mkpath(QFileInfo(path).absolutePath()) || !file.open(QIODevice::WriteOnly) || file.write(text) != text.size()
        || !file.commit()) {
        if (message)
            *message = i18n("Cannot write %1: %2").arg(path, file.errorString());
        return false;
    }
    if (message)
        *message = i18n("Starts at login (%1)").arg(path);
    return true;
}

bool forgetDesktopShortcuts(QString *message)
{
    if (message)
        message->clear();  // they are in the settings of this program
    return true;
}

bool startedOutsideDesktop()
{
    // The desktop and launchd start programs as children of process 1.
    return getppid() != 1 && !bundle().isEmpty() && qEnvironmentVariableIsEmpty("PINDESK_FOREGROUND");
}

bool startThroughDesktop(QString *error)
{
    const QString app = bundle();
    if (app.isEmpty()) {
        if (error)
            *error = i18n("This program has to be started from PinDesk.app");
        return false;
    }
    // -n: a new process even while an old one is just leaving; -g: the program in front stays there.
    QProcess open;
    open.start(QStringLiteral("/usr/bin/open"), {QStringLiteral("-n"), QStringLiteral("-g"), app, QStringLiteral("--args"),
                                                 QStringLiteral("background")});
    if (open.waitForFinished(15000) && open.exitStatus() == QProcess::NormalExit && open.exitCode() == 0)
        return true;
    if (error) {
        const QString text = QString::fromUtf8(open.readAllStandardError()).trimmed();
        *error = text.isEmpty() ? open.errorString() : text;
    }
    return false;
}

}  // namespace pd::platform
