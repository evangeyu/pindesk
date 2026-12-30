// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// The actions that can be bound to a global key, and the key notation the desktop expects.
#pragma once

#include <QKeySequence>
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

// Why this cannot be taken as a global key; empty when it can. A key that types or moves something
// has to come with Ctrl, Alt or Meta: taken alone it would stop working in every other program.
QString globalKeyProblem(const QKeySequence &keys);

// Windows RegisterHotKey parameters (MOD_* | MOD_NOREPEAT, VK_*); vk is 0 when unsupported.
struct WinHotkeySpec {
    quint32 modifiers = 0;
    quint32 vk = 0;
    bool valid() const { return vk != 0; }
    bool operator==(const WinHotkeySpec &) const = default;
};
size_t qHash(const WinHotkeySpec &key, size_t seed = 0) noexcept;
WinHotkeySpec toWinHotkey(const QKeySequence &keys);

// Why this cannot be registered as a Windows global hotkey; empty when it can.
QString winKeyProblem(const QKeySequence &keys);

// macOS RegisterEventHotKey parameters: Carbon modifier bits and a virtual key code (kVK_*), which
// stands for a place on the US keyboard. Qt calls the Command key Ctrl and the Control key Meta there.
struct MacHotkeySpec {
    static constexpr quint32 kNone = 0xffff;  // 0 is the A key
    quint32 modifiers = 0;
    quint32 keyCode = kNone;
    bool valid() const { return keyCode != kNone; }
    bool operator==(const MacHotkeySpec &) const = default;
};
size_t qHash(const MacHotkeySpec &key, size_t seed = 0) noexcept;
MacHotkeySpec toMacHotkey(const QKeySequence &keys);

// Why this cannot be registered as a global hotkey on macOS; empty when it can.
QString macKeyProblem(const QKeySequence &keys);

// Keys as the user knows them: "Ctrl+Alt+1", on macOS with the signs of its keyboard.
QString shownKeys(const QKeySequence &keys);
// The same for a text that names keys, such as "Copy\tCtrl+C". macKeyNames() always translates.
QString keyNames(const QString &text);
QString macKeyNames(QString text);

// One key the program asked the system for (Windows and macOS), and what came of it.
struct HotkeyResult {
    QString description;
    QString keys;
    QString error;  // empty: registered
};
QString hotkeyReport(const QList<HotkeyResult> &results);

}  // namespace pd
