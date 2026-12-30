// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Chooses the pieces that fit the running desktop.
#pragma once

#include "platform/capture_backend.h"
#include "platform/window_backend.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <memory>

namespace pd::platform {

struct SessionInfo {
    QString qtPlatform;    // QGuiApplication::platformName()
    QString sessionType;   // XDG_SESSION_TYPE
    QString desktop;       // XDG_CURRENT_DESKTOP
    bool wayland = false;  // the Qt platform plugin in use is Wayland
    bool waylandSession = false;  // the login session is Wayland (also true for an XWayland client)
    bool windows = false;
};
SessionInfo sessionInfo();

// The screen the user is working on, by name, where the desktop tells (KWin). Empty otherwise.
QString activeScreenName();

// Installs the display round trip used before reading the screen. Call once at start.
void installDisplaySync();

std::unique_ptr<WindowBackend> createWindowBackend(QStringList *notes);

// In the order they are tried. PINDESK_CAPTURE_BACKEND=kwin|portal|qt forces one.
QList<CaptureBackend *> createCaptureBackends(QObject *parent, bool removePortalFile, QStringList *notes);

// How global shortcuts work here when this program does not register them itself.
QString shortcutStatus();

// The name under which the desktop knows this program (its launcher entry without ".desktop").
QString desktopId();

// A launcher entry for the running executable: in the user's applications folder on Linux, a
// Start menu shortcut on Windows. On macOS it is the app bundle, and installing only checks its place.
// On KDE it is also what authorises direct per-screen capture through KWin, and it is
// what lets the desktop file the global shortcuts under this program's name.
QString desktopEntryPath();
bool installDesktopEntry(QString *message);
bool uninstallDesktopEntry(QString *message);
// The entry the desktop would use: the user's own or one installed by a package. Empty when none.
QString installedDesktopEntry();

// Start with the desktop session: an entry in the user's autostart folder on Linux, a value under
// the user's Run key in the registry on Windows, a property list in LaunchAgents on macOS.
QString autostartEntryPath();
bool autostartEnabled();
bool setAutostart(bool on, QString *message);

// Removes the key bindings the desktop saved for this program (KDE). Call after the
// main process has exited; true when nothing is left.
bool forgetDesktopShortcuts(QString *message);

// Makes this program the active one, so that a window it is about to open has the keyboard (macOS).
void activateProgram();

// macOS files permissions such as the one to record the screen under the program that started this
// one: started from a terminal, that is the terminal. Then the main process is started anew the way
// the desktop does it. False on the other systems, and with PINDESK_FOREGROUND set.
bool startedOutsideDesktop();
bool startThroughDesktop(QString *error);  // runs `background`

// Where QSettings stores preferences (a file path, or a registry path on Windows).
QString settingsLocation();
bool hasSavedSettings();
// Why they cannot be looked at or removed; empty when they can, or when there are none.
QString savedSettingsProblem();
bool removeSavedSettings(QString *error = nullptr);  // true when nothing is left

}  // namespace pd::platform
