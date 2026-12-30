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

bool toNative(const QKeySequence &sequence, UINT *modifiers, UINT *vk)
{
    if (sequence.count() != 1)
        return false;
    const QKeyCombination combo = sequence[0];
    const Qt::KeyboardModifiers mods = combo.keyboardModifiers();
    const int key = combo.key();
    UINT m = MOD_NOREPEAT;  // one WM_HOTKEY per press, not one per auto-repeat
    if (mods & Qt::ControlModifier)
        m |= MOD_CONTROL;
    if (mods & Qt::AltModifier)
        m |= MOD_ALT;
    if (mods & Qt::ShiftModifier)
        m |= MOD_SHIFT;
    if (mods & Qt::MetaModifier)
        m |= MOD_WIN;
    UINT code = 0;
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        code = UINT('A' + (key - Qt::Key_A));
    } else if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        code = UINT('0' + (key - Qt::Key_0));
    } else if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        code = UINT(VK_F1 + (key - Qt::Key_F1));
    } else {
        switch (key) {
        case Qt::Key_Print: code = VK_SNAPSHOT; break;
        case Qt::Key_Space: code = VK_SPACE; break;
        case Qt::Key_Escape: code = VK_ESCAPE; break;
        case Qt::Key_Return:
        case Qt::Key_Enter: code = VK_RETURN; break;
        case Qt::Key_Tab: code = VK_TAB; break;
        case Qt::Key_Backspace: code = VK_BACK; break;
        case Qt::Key_Insert: code = VK_INSERT; break;
        case Qt::Key_Delete: code = VK_DELETE; break;
        case Qt::Key_Home: code = VK_HOME; break;
        case Qt::Key_End: code = VK_END; break;
        case Qt::Key_PageUp: code = VK_PRIOR; break;
        case Qt::Key_PageDown: code = VK_NEXT; break;
        case Qt::Key_Left: code = VK_LEFT; break;
        case Qt::Key_Right: code = VK_RIGHT; break;
        case Qt::Key_Up: code = VK_UP; break;
        case Qt::Key_Down: code = VK_DOWN; break;
        case Qt::Key_Pause: code = VK_PAUSE; break;
        case Qt::Key_QuoteLeft: code = VK_OEM_3; break;
        case Qt::Key_Minus: code = VK_OEM_MINUS; break;
        case Qt::Key_Equal: code = VK_OEM_PLUS; break;
        case Qt::Key_BracketLeft: code = VK_OEM_4; break;
        case Qt::Key_BracketRight: code = VK_OEM_6; break;
        case Qt::Key_Backslash: code = VK_OEM_5; break;
        case Qt::Key_Semicolon: code = VK_OEM_1; break;
        case Qt::Key_Apostrophe: code = VK_OEM_7; break;
        case Qt::Key_Comma: code = VK_OEM_COMMA; break;
        case Qt::Key_Period: code = VK_OEM_PERIOD; break;
        case Qt::Key_Slash: code = VK_OEM_2; break;
        default: return false;
        }
    }
    *modifiers = m;
    *vk = code;
    return true;
}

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
    if (const QString problem = globalKeyProblem(sequence); !problem.isEmpty()) {
        if (error)
            *error = problem;
        return false;
    }
    UINT modifiers = 0, vk = 0;
    if (!toNative(sequence, &modifiers, &vk)) {
        if (error)
            *error = i18n("Unsupported key combination: %1").arg(sequence.toString());
        return false;
    }
    const int id = m_nextId++;
    // No window: WM_HOTKEY is posted to this thread's message queue.
    if (!RegisterHotKey(nullptr, id, modifiers, vk)) {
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
