// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "platform/windows/win_hotkeys.h"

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
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        code = UINT('A' + (key - Qt::Key_A));
    else if (key >= Qt::Key_0 && key <= Qt::Key_9)
        code = UINT('0' + (key - Qt::Key_0));
    else if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        code = UINT(VK_F1 + (key - Qt::Key_F1));
    else if (key == Qt::Key_Print)
        code = VK_SNAPSHOT;
    else
        return false;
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
    UINT modifiers = 0, vk = 0;
    if (!toNative(sequence, &modifiers, &vk)) {
        if (error)
            *error = QStringLiteral("不支持的按键组合：%1").arg(sequence.toString());
        return false;
    }
    const int id = m_nextId++;
    // No window: WM_HOTKEY is posted to this thread's message queue.
    if (!RegisterHotKey(nullptr, id, modifiers, vk)) {
        if (error)
            *error = QStringLiteral("%1 已被其他程序占用，请换一个按键").arg(sequence.toString());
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
    const QString capture = settings.value(QStringLiteral("hotkeys/capture")).toString();
    const QString toggle = settings.value(QStringLiteral("hotkeys/toggle")).toString();
    if (capture.isEmpty() && toggle.isEmpty())
        return QStringLiteral("未启用全局热键（在设置文件的 hotkeys/capture、hotkeys/toggle 中填写按键后生效）");
    return QStringLiteral("设置里的全局热键：截图 %1，显隐 %2（常驻进程启动时注册；现在应答的不是常驻进程）").arg(capture.isEmpty() ? QStringLiteral("无") : capture,
                                                       toggle.isEmpty() ? QStringLiteral("无") : toggle);
}

}  // namespace pd::platform
