// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "platform/windows/win_hotkeys.h"

#include "core/i18n.h"
#include "core/shortcut_spec.h"
#include "platform/platform.h"

#include <QCoreApplication>
#include <QSettings>

#include <qt_windows.h>

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif

namespace pd {

namespace {

static_assert(MOD_ALT == 0x0001 && MOD_CONTROL == 0x0002 && MOD_SHIFT == 0x0004 && MOD_WIN == 0x0008
              && MOD_NOREPEAT == 0x4000);
static_assert(VK_SNAPSHOT == 0x2C && VK_F1 == 0x70 && VK_F24 == 0x87 && VK_NUMPAD0 == 0x60 && VK_MULTIPLY == 0x6A
              && VK_ADD == 0x6B && VK_SUBTRACT == 0x6D && VK_DECIMAL == 0x6E && VK_DIVIDE == 0x6F);
static_assert(VK_OEM_1 == 0xBA && VK_OEM_PLUS == 0xBB && VK_OEM_COMMA == 0xBC && VK_OEM_MINUS == 0xBD
              && VK_OEM_PERIOD == 0xBE && VK_OEM_2 == 0xBF && VK_OEM_3 == 0xC0 && VK_OEM_4 == 0xDB
              && VK_OEM_5 == 0xDC && VK_OEM_6 == 0xDD && VK_OEM_7 == 0xDE);

}  // namespace

WinHotkeys::WinHotkeys(QObject *parent) : QObject(parent)
{
    QCoreApplication::instance()->installNativeEventFilter(this);
}

WinHotkeys::~WinHotkeys()
{
    unregisterAll();
    if (QCoreApplication::instance())
        QCoreApplication::instance()->removeNativeEventFilter(this);
}

bool WinHotkeys::registerHotkey(const QString &action, const QKeySequence &sequence, QString *error)
{
    if (const QString problem = winKeyProblem(sequence); !problem.isEmpty()) {
        if (error)
            *error = problem;
        return false;
    }
    const WinHotkeySpec native = toWinHotkey(sequence);
    const int id = m_nextId++;
    // No window: WM_HOTKEY is posted to this thread's message queue.
    if (!RegisterHotKey(nullptr, id, native.modifiers, native.vk)) {
        if (error)
            *error = i18n("%1 is taken by another program; choose another key").arg(sequence.toString());
        return false;
    }
    m_actions.insert(id, action);
    return true;
}

void WinHotkeys::unregisterAll()
{
    for (auto it = m_actions.cbegin(); it != m_actions.cend(); ++it)
        UnregisterHotKey(nullptr, it.key());
    m_actions.clear();
}

bool WinHotkeys::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *)
{
    if (eventType != "windows_generic_MSG" && eventType != "windows_dispatcher_MSG")
        return false;
    const MSG *msg = static_cast<const MSG *>(message);
    if (msg->message != WM_HOTKEY)
        return false;
    const auto it = m_actions.constFind(int(msg->wParam));
    if (it == m_actions.constEnd())
        return false;
    emit triggered(it.value());
    return true;
}

}  // namespace pd

namespace pd::platform {

QString shortcutStatus()
{
    QSettings settings;
    QStringList items;
    for (const ShortcutAction &action : defaultShortcutActions()) {
        const QString keys = settings.value(QStringLiteral("hotkeys/") + action.id).toString().trimmed();
        if (!keys.isEmpty())
            items.append(QStringLiteral("%1 %2").arg(action.description, keys));
    }
    if (items.isEmpty())
        return i18n("No global hotkeys (set them under “Options → Global hotkeys…” in the tray menu or in the registry under %1\\hotkeys)")
            .arg(settingsLocation());
    return i18n("Configured global hotkeys: %1 (registered when the background process starts; this answer does not come from it)")
        .arg(items.join(i18n("; ")));
}

}  // namespace pd::platform
