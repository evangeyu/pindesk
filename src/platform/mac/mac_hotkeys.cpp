// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "platform/mac/mac_hotkeys.h"

#include "core/i18n.h"
#include "core/shortcut_spec.h"
#include "platform/platform.h"

#include <QSettings>

#include <Carbon/Carbon.h>

namespace pd {

namespace {

constexpr OSType kSignature = 0x506E446B;  // 'PnDk'

// The numbers in shortcut_spec.cpp, which is compiled and tested without this header.
static_assert(cmdKey == 0x0100 && shiftKey == 0x0200 && optionKey == 0x0800 && controlKey == 0x1000);
static_assert(kVK_ANSI_A == 0x00 && kVK_ANSI_B == 0x0B && kVK_ANSI_C == 0x08 && kVK_ANSI_D == 0x02 && kVK_ANSI_E == 0x0E
              && kVK_ANSI_F == 0x03 && kVK_ANSI_G == 0x05 && kVK_ANSI_H == 0x04 && kVK_ANSI_I == 0x22 && kVK_ANSI_J == 0x26
              && kVK_ANSI_K == 0x28 && kVK_ANSI_L == 0x25 && kVK_ANSI_M == 0x2E && kVK_ANSI_N == 0x2D && kVK_ANSI_O == 0x1F
              && kVK_ANSI_P == 0x23 && kVK_ANSI_Q == 0x0C && kVK_ANSI_R == 0x0F && kVK_ANSI_S == 0x01 && kVK_ANSI_T == 0x11
              && kVK_ANSI_U == 0x20 && kVK_ANSI_V == 0x09 && kVK_ANSI_W == 0x0D && kVK_ANSI_X == 0x07 && kVK_ANSI_Y == 0x10
              && kVK_ANSI_Z == 0x06);
static_assert(kVK_ANSI_0 == 0x1D && kVK_ANSI_1 == 0x12 && kVK_ANSI_2 == 0x13 && kVK_ANSI_3 == 0x14 && kVK_ANSI_4 == 0x15
              && kVK_ANSI_5 == 0x17 && kVK_ANSI_6 == 0x16 && kVK_ANSI_7 == 0x1A && kVK_ANSI_8 == 0x1C && kVK_ANSI_9 == 0x19);
static_assert(kVK_ANSI_Equal == 0x18 && kVK_ANSI_Minus == 0x1B && kVK_ANSI_RightBracket == 0x1E && kVK_ANSI_LeftBracket == 0x21
              && kVK_ANSI_Quote == 0x27 && kVK_ANSI_Semicolon == 0x29 && kVK_ANSI_Backslash == 0x2A && kVK_ANSI_Comma == 0x2B
              && kVK_ANSI_Slash == 0x2C && kVK_ANSI_Period == 0x2F && kVK_ANSI_Grave == 0x32);
static_assert(kVK_ANSI_Keypad0 == 0x52 && kVK_ANSI_Keypad7 == 0x59 && kVK_ANSI_Keypad8 == 0x5B && kVK_ANSI_Keypad9 == 0x5C
              && kVK_ANSI_KeypadDecimal == 0x41 && kVK_ANSI_KeypadMultiply == 0x43 && kVK_ANSI_KeypadPlus == 0x45
              && kVK_ANSI_KeypadDivide == 0x4B && kVK_ANSI_KeypadEnter == 0x4C && kVK_ANSI_KeypadMinus == 0x4E
              && kVK_ANSI_KeypadEquals == 0x51);
static_assert(kVK_Return == 0x24 && kVK_Tab == 0x30 && kVK_Space == 0x31 && kVK_Delete == 0x33 && kVK_Escape == 0x35
              && kVK_ForwardDelete == 0x75 && kVK_Home == 0x73 && kVK_End == 0x77 && kVK_PageUp == 0x74 && kVK_PageDown == 0x79
              && kVK_LeftArrow == 0x7B && kVK_RightArrow == 0x7C && kVK_DownArrow == 0x7D && kVK_UpArrow == 0x7E);
static_assert(kVK_F1 == 0x7A && kVK_F2 == 0x78 && kVK_F3 == 0x63 && kVK_F4 == 0x76 && kVK_F5 == 0x60 && kVK_F6 == 0x61
              && kVK_F7 == 0x62 && kVK_F8 == 0x64 && kVK_F9 == 0x65 && kVK_F10 == 0x6D && kVK_F11 == 0x67 && kVK_F12 == 0x6F
              && kVK_F13 == 0x69 && kVK_F14 == 0x6B && kVK_F15 == 0x71 && kVK_F16 == 0x6A && kVK_F17 == 0x40 && kVK_F18 == 0x4F
              && kVK_F19 == 0x50 && kVK_F20 == 0x5A);

OSStatus onHotkey(EventHandlerCallRef, EventRef event, void *self)
{
    EventHotKeyID id{};
    const OSStatus status = GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr, sizeof(id), nullptr, &id);
    if (status != noErr)
        return status;
    if (id.signature != kSignature)
        return eventNotHandledErr;
    static_cast<MacHotkeys *>(self)->pressed(id.id);
    return noErr;
}

}  // namespace

MacHotkeys::MacHotkeys(QObject *parent) : QObject(parent)
{
    const EventTypeSpec pressedEvent{kEventClassKeyboard, kEventHotKeyPressed};
    if (InstallEventHandler(GetApplicationEventTarget(), onHotkey, 1, &pressedEvent, this, &m_handler) != noErr)
        m_handler = nullptr;
}

MacHotkeys::~MacHotkeys()
{
    unregisterAll();
    if (m_handler)
        RemoveEventHandler(m_handler);
}

bool MacHotkeys::registerHotkey(const QString &action, const QKeySequence &sequence, QString *error)
{
    if (const QString problem = macKeyProblem(sequence); !problem.isEmpty()) {
        if (error)
            *error = problem;
        return false;
    }
    const MacHotkeySpec spec = toMacHotkey(sequence);
    const quint32 id = m_nextId++;
    EventHotKeyRef ref = nullptr;
    const OSStatus status = m_handler ? RegisterEventHotKey(spec.keyCode, spec.modifiers, EventHotKeyID{kSignature, id},
                                                            GetApplicationEventTarget(), kEventHotKeyNoOptions, &ref)
                                      : OSStatus(eventNotHandledErr);
    if (status != noErr || !ref) {
        if (error) {
            // Only a key another program has claimed for itself alone is reported by the system. One
            // that is merely used there as well works in both.
            *error = status == eventHotKeyExistsErr
                ? i18n("%1 is taken by another program; choose another key").arg(shownKeys(sequence))
                : i18n("%1 could not be registered (error code %2)").arg(shownKeys(sequence)).arg(status);
        }
        return false;
    }
    m_entries.insert(id, {action, ref});
    return true;
}

void MacHotkeys::unregisterAll()
{
    for (const Entry &entry : std::as_const(m_entries))
        UnregisterEventHotKey(entry.ref);
    m_entries.clear();
}

QStringList MacHotkeys::registered() const
{
    QStringList actions;
    for (const Entry &entry : m_entries)
        actions.append(entry.action);
    return actions;
}

void MacHotkeys::pressed(quint32 id)
{
    // Not from inside the handler: a dialog opened by the action would keep the event waiting.
    if (const auto it = m_entries.constFind(id); it != m_entries.constEnd())
        QMetaObject::invokeMethod(this, [this, action = it->action] { emit triggered(action); }, Qt::QueuedConnection);
}

}  // namespace pd

namespace pd::platform {

QString shortcutStatus()
{
    QSettings settings;
    QStringList items;
    for (const ShortcutAction &action : defaultShortcutActions()) {
        const QString keys = settings.value(QStringLiteral("hotkeys/") + action.id, action.defaultKeys).toString().trimmed();
        if (!keys.isEmpty())
            items.append(QStringLiteral("%1 %2").arg(action.description, shownKeys(QKeySequence(keys, QKeySequence::PortableText))));
    }
    if (items.isEmpty())
        return i18n("No global hotkeys (set them under “Options → Global hotkeys…” in the tray menu)");
    return i18n("Configured global hotkeys: %1 (registered when the background process starts; this answer does not come from it)")
        .arg(items.join(i18n("; ")));
}

}  // namespace pd::platform
