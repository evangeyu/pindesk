// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// The actions that can be bound to a global key, and the key notation the desktop expects.
#pragma once

#include <QList>
#include <QString>

namespace pd {

struct ShortcutAction {
    QString id;           // stable name, also what the desktop stores the binding under
    QString description;  // shown in the desktop's shortcut settings
    QString defaultKeys;  // Qt portable text such as "Ctrl+Alt+1"; empty for no default
};

// Capture and show/hide have a default key, the rest wait for the user to assign one.
QList<ShortcutAction> defaultShortcutActions();

// "Ctrl+Alt+1" -> "CTRL+ALT+1", the notation of the XDG shortcuts specification that
// the GlobalShortcuts portal takes as preferred_trigger. Empty when the text is not one
// key with optional modifiers.
QString xdgTrigger(const QString &portableKeys);

// One key the program asked the system for (Windows), and what came of it.
struct HotkeyResult {
    QString description;
    QString keys;
    QString error;  // empty: registered
};
QString hotkeyReport(const QList<HotkeyResult> &results);

}  // namespace pd
