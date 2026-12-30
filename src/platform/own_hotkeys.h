// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// On Windows and macOS the program registers its global keys itself. The controller uses these names
// and does not need to know which of the two it is. On Linux the desktop's portal keeps the keys.
#pragma once

#include "core/shortcut_spec.h"

#include <QtGlobal>

#if defined(Q_OS_WIN)
#include "platform/windows/win_hotkeys.h"
#define PINDESK_OWN_HOTKEYS
namespace pd {
using OwnHotkeySpec = WinHotkeySpec;
inline OwnHotkeySpec toOwnHotkey(const QKeySequence &keys) { return toWinHotkey(keys); }
inline QString ownKeyProblem(const QKeySequence &keys) { return winKeyProblem(keys); }
}  // namespace pd
#elif defined(Q_OS_MACOS)
#include "platform/mac/mac_hotkeys.h"
#define PINDESK_OWN_HOTKEYS
namespace pd {
using OwnHotkeySpec = MacHotkeySpec;
inline OwnHotkeySpec toOwnHotkey(const QKeySequence &keys) { return toMacHotkey(keys); }
inline QString ownKeyProblem(const QKeySequence &keys) { return macKeyProblem(keys); }
}  // namespace pd
#endif
