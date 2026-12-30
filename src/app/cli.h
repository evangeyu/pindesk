// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// One parser for every entry point: the command line of a new process and the
// commands a running instance receives from other processes.
#pragma once

#include <QString>
#include <QStringList>

namespace pd {

struct Command {
    enum class Kind {
        Background,   // start (or keep) the main process, nothing else
        Capture,
        Pin,          // pin image files
        Paste,        // pin the clipboard image
        Toggle,
        UndoClose,
        Manage,
        Cancel,
        Quit,
        List,
        Save,
        Close,
        Doctor,
        ClearSession,
        Install,      // launcher entry + start at login + start the main process
        Uninstall,
        InstallDesktop,
        UninstallDesktop,
        Reload,       // internal: the main process looks at its desktop integration again
        Help,
        Version,
        Invalid,
    };

    Kind kind = Kind::Background;
    bool copy = false;         // capture: also copy
    bool copyOnly = false;     // capture: copy, no pin
    bool includePins = false;  // capture: keep existing pins in the picture
    bool json = false;
    bool noAutostart = false;  // install: do not start at login
    bool purge = false;        // uninstall: also delete settings and the saved session
    QStringList files;
    QString target;            // save / close: index (1-based), id, or "all"
    QString error;

    // May become the main process when none is running.
    bool canStartMainProcess() const;
    // Something the user does that may put a window on the screen, unlike a mere question.
    bool opensWindows() const;
    // Works without a main process and without a display.
    bool isLocal() const;
};

Command parseCommand(const QStringList &arguments);
QString helpText();

}  // namespace pd
