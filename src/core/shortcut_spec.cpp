// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/shortcut_spec.h"

#include "core/i18n.h"

#include <QHash>
#include <QStringList>

namespace pd {

QList<ShortcutAction> defaultShortcutActions()
{
    // Ctrl+Alt+digit: free on a stock Plasma, GNOME and Windows desktop, and not the
    // Ctrl+1 / Ctrl+2 that browsers use for tabs and other pin tools claim for themselves.
    return {
        {QStringLiteral("capture"), i18n("Capture and pin"), QStringLiteral("Ctrl+Alt+1")},
        {QStringLiteral("toggle"), i18n("Show or hide all pins"), QStringLiteral("Ctrl+Alt+2")},
        {QStringLiteral("paste"), i18n("Pin the image on the clipboard"), QStringLiteral("Ctrl+Alt+V")},
        {QStringLiteral("capture_copy"), i18n("Capture to clipboard (no pin)"), QString()},
        {QStringLiteral("undo_close"), i18n("Reopen the last closed pin"), QString()},
        {QStringLiteral("manage"), i18n("Open the management window"), QString()},
    };
}

QString xdgTrigger(const QString &portableKeys)
{
    static const QHash<QString, QString> modifiers = {
        {QStringLiteral("ctrl"), QStringLiteral("CTRL")},   {QStringLiteral("control"), QStringLiteral("CTRL")},
        {QStringLiteral("alt"), QStringLiteral("ALT")},     {QStringLiteral("shift"), QStringLiteral("SHIFT")},
        {QStringLiteral("meta"), QStringLiteral("LOGO")},   {QStringLiteral("super"), QStringLiteral("LOGO")},
        {QStringLiteral("win"), QStringLiteral("LOGO")},    {QStringLiteral("logo"), QStringLiteral("LOGO")},
    };
    // xkb key names for the keys whose Qt name differs.
    static const QHash<QString, QString> named = {
        {QStringLiteral("print"), QStringLiteral("Print")},       {QStringLiteral("printscreen"), QStringLiteral("Print")},
        {QStringLiteral("prtsc"), QStringLiteral("Print")},       {QStringLiteral("space"), QStringLiteral("space")},
        {QStringLiteral("esc"), QStringLiteral("Escape")},        {QStringLiteral("escape"), QStringLiteral("Escape")},
        {QStringLiteral("return"), QStringLiteral("Return")},     {QStringLiteral("enter"), QStringLiteral("Return")},
        {QStringLiteral("tab"), QStringLiteral("Tab")},           {QStringLiteral("backspace"), QStringLiteral("BackSpace")},
        {QStringLiteral("del"), QStringLiteral("Delete")},        {QStringLiteral("delete"), QStringLiteral("Delete")},
        {QStringLiteral("ins"), QStringLiteral("Insert")},        {QStringLiteral("insert"), QStringLiteral("Insert")},
        {QStringLiteral("home"), QStringLiteral("Home")},         {QStringLiteral("end"), QStringLiteral("End")},
        {QStringLiteral("pgup"), QStringLiteral("Prior")},        {QStringLiteral("pageup"), QStringLiteral("Prior")},
        {QStringLiteral("pgdown"), QStringLiteral("Next")},       {QStringLiteral("pagedown"), QStringLiteral("Next")},
        {QStringLiteral("left"), QStringLiteral("Left")},         {QStringLiteral("right"), QStringLiteral("Right")},
        {QStringLiteral("up"), QStringLiteral("Up")},             {QStringLiteral("down"), QStringLiteral("Down")},
        {QStringLiteral("pause"), QStringLiteral("Pause")},       {QStringLiteral("`"), QStringLiteral("grave")},
        {QStringLiteral("-"), QStringLiteral("minus")},           {QStringLiteral("="), QStringLiteral("equal")},
        {QStringLiteral(","), QStringLiteral("comma")},           {QStringLiteral("."), QStringLiteral("period")},
        {QStringLiteral("/"), QStringLiteral("slash")},           {QStringLiteral(";"), QStringLiteral("semicolon")},
        {QStringLiteral("'"), QStringLiteral("apostrophe")},      {QStringLiteral("["), QStringLiteral("bracketleft")},
        {QStringLiteral("]"), QStringLiteral("bracketright")},    {QStringLiteral("\\"), QStringLiteral("backslash")},
    };

    const QString text = portableKeys.trimmed();
    if (text.isEmpty() || text.contains(QLatin1String(", ")))
        return {};  // "Ctrl+K, Ctrl+C": key chords cannot be global shortcuts
    const QStringList parts = text.split(QLatin1Char('+'));
    if (parts.isEmpty() || parts.last().trimmed().isEmpty())
        return {};  // also the "+" key itself, which this notation cannot carry

    QStringList out;
    for (int i = 0; i + 1 < parts.size(); ++i) {
        const QString modifier = modifiers.value(parts.at(i).trimmed().toLower());
        if (modifier.isEmpty() || out.contains(modifier))
            return {};
        out.append(modifier);
    }

    const QString key = parts.last().trimmed();
    const QString lower = key.toLower();
    QString name = named.value(lower);
    if (name.isEmpty()) {
        if (key.size() == 1 && key.at(0).unicode() < 128 && key.at(0).isLetterOrNumber()) {
            name = lower;
        } else if (lower.size() >= 2 && lower.at(0) == QLatin1Char('f')) {
            bool ok = false;
            const int number = lower.mid(1).toInt(&ok);
            if (ok && number >= 1 && number <= 35)
                name = QStringLiteral("F%1").arg(number);
        }
    }
    if (name.isEmpty() || modifiers.contains(lower))
        return {};
    out.append(name);
    return out.join(QLatin1Char('+'));
}

// The part of the check that is the same everywhere. *needsModifier: it lacks one.
static QString keyProblem(const QKeySequence &keys, bool *needsModifier)
{
    *needsModifier = false;
    if (keys.isEmpty())
        return i18n("No valid key");
    if (keys.count() != 1)
        return i18n("A global hotkey has to be a single key combination");
    const int key = keys[0].key();
    if (key == Qt::Key_unknown)
        return i18n("No valid key");
    if ((key >= Qt::Key_F1 && key <= Qt::Key_F35) || key == Qt::Key_Print || key == Qt::Key_Pause)
        return {};
    *needsModifier = !(keys[0].keyboardModifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    return {};
}

QString globalKeyProblem(const QKeySequence &keys)
{
    bool needsModifier = false;
    const QString problem = keyProblem(keys, &needsModifier);
    if (!needsModifier)
        return problem;
    return i18n("%1 needs Ctrl, Alt or Win; otherwise it would stop working in other programs").arg(keys.toString(QKeySequence::PortableText));
}

size_t qHash(const WinHotkeySpec &key, size_t seed) noexcept
{
    return qHashMulti(seed, key.modifiers, key.vk);
}

WinHotkeySpec toWinHotkey(const QKeySequence &keys)
{
    if (keys.count() != 1)
        return {};
    const QKeyCombination combo = keys[0];
    const Qt::KeyboardModifiers mods = combo.keyboardModifiers();
    const int key = combo.key();

    constexpr quint32 kModAlt = 0x0001;
    constexpr quint32 kModControl = 0x0002;
    constexpr quint32 kModShift = 0x0004;
    constexpr quint32 kModWin = 0x0008;
    constexpr quint32 kModNoRepeat = 0x4000;

    quint32 m = kModNoRepeat;
    if (mods & Qt::ControlModifier)
        m |= kModControl;
    if (mods & Qt::AltModifier)
        m |= kModAlt;
    if (mods & Qt::ShiftModifier)
        m |= kModShift;
    if (mods & Qt::MetaModifier)
        m |= kModWin;

    quint32 code = 0;
    if (mods & Qt::KeypadModifier) {
        if (key >= Qt::Key_0 && key <= Qt::Key_9) {
            code = 0x60 + quint32(key - Qt::Key_0);  // VK_NUMPAD0..9
        } else {
            switch (key) {
            case Qt::Key_Asterisk: code = 0x6A; break;  // VK_MULTIPLY
            case Qt::Key_Plus: code = 0x6B; break;      // VK_ADD
            case Qt::Key_Minus: code = 0x6D; break;     // VK_SUBTRACT
            case Qt::Key_Period: code = 0x6E; break;    // VK_DECIMAL
            case Qt::Key_Slash: code = 0x6F; break;     // VK_DIVIDE
            default: break;
            }
        }
        if (code != 0)
            return {m, code};
    }

    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        code = quint32('A' + (key - Qt::Key_A));
    } else if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        code = quint32('0' + (key - Qt::Key_0));
    } else if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        code = 0x70 + quint32(key - Qt::Key_F1);  // VK_F1..24
    } else {
        switch (key) {
        case Qt::Key_Print: code = 0x2C; break;       // VK_SNAPSHOT
        case Qt::Key_Space: code = 0x20; break;       // VK_SPACE
        case Qt::Key_Escape: code = 0x1B; break;      // VK_ESCAPE
        case Qt::Key_Return:
        case Qt::Key_Enter: code = 0x0D; break;       // VK_RETURN
        case Qt::Key_Tab: code = 0x09; break;         // VK_TAB
        case Qt::Key_Backtab:
            code = 0x09;  // VK_TAB
            m |= kModShift;
            break;
        case Qt::Key_Backspace: code = 0x08; break;   // VK_BACK
        case Qt::Key_Insert: code = 0x2D; break;      // VK_INSERT
        case Qt::Key_Delete: code = 0x2E; break;      // VK_DELETE
        case Qt::Key_Home: code = 0x24; break;        // VK_HOME
        case Qt::Key_End: code = 0x23; break;         // VK_END
        case Qt::Key_PageUp: code = 0x21; break;      // VK_PRIOR
        case Qt::Key_PageDown: code = 0x22; break;    // VK_NEXT
        case Qt::Key_Left: code = 0x25; break;        // VK_LEFT
        case Qt::Key_Up: code = 0x26; break;          // VK_UP
        case Qt::Key_Right: code = 0x27; break;       // VK_RIGHT
        case Qt::Key_Down: code = 0x28; break;        // VK_DOWN
        case Qt::Key_Pause: code = 0x13; break;       // VK_PAUSE
        case Qt::Key_Semicolon: code = 0xBA; break;   // VK_OEM_1
        case Qt::Key_Equal: code = 0xBB; break;       // VK_OEM_PLUS
        case Qt::Key_Comma: code = 0xBC; break;       // VK_OEM_COMMA
        case Qt::Key_Minus: code = 0xBD; break;       // VK_OEM_MINUS
        case Qt::Key_Period: code = 0xBE; break;      // VK_OEM_PERIOD
        case Qt::Key_Slash: code = 0xBF; break;       // VK_OEM_2
        case Qt::Key_QuoteLeft: code = 0xC0; break;   // VK_OEM_3
        case Qt::Key_BracketLeft: code = 0xDB; break; // VK_OEM_4
        case Qt::Key_Backslash: code = 0xDC; break;   // VK_OEM_5
        case Qt::Key_BracketRight: code = 0xDD; break;// VK_OEM_6
        case Qt::Key_Apostrophe: code = 0xDE; break;  // VK_OEM_7
        // Shifted digits and punctuation as QKeySequenceEdit records them on US layouts.
        case Qt::Key_ParenRight: code = '0'; m |= kModShift; break;
        case Qt::Key_Exclam: code = '1'; m |= kModShift; break;
        case Qt::Key_At: code = '2'; m |= kModShift; break;
        case Qt::Key_NumberSign: code = '3'; m |= kModShift; break;
        case Qt::Key_Dollar: code = '4'; m |= kModShift; break;
        case Qt::Key_Percent: code = '5'; m |= kModShift; break;
        case Qt::Key_AsciiCircum: code = '6'; m |= kModShift; break;
        case Qt::Key_Ampersand: code = '7'; m |= kModShift; break;
        case Qt::Key_Asterisk: code = '8'; m |= kModShift; break;
        case Qt::Key_ParenLeft: code = '9'; m |= kModShift; break;
        case Qt::Key_Colon: code = 0xBA; m |= kModShift; break;       // VK_OEM_1
        case Qt::Key_Plus: code = 0xBB; m |= kModShift; break;        // VK_OEM_PLUS
        case Qt::Key_Less: code = 0xBC; m |= kModShift; break;        // VK_OEM_COMMA
        case Qt::Key_Underscore: code = 0xBD; m |= kModShift; break;  // VK_OEM_MINUS
        case Qt::Key_Greater: code = 0xBE; m |= kModShift; break;     // VK_OEM_PERIOD
        case Qt::Key_Question: code = 0xBF; m |= kModShift; break;    // VK_OEM_2
        case Qt::Key_AsciiTilde: code = 0xC0; m |= kModShift; break;  // VK_OEM_3
        case Qt::Key_BraceLeft: code = 0xDB; m |= kModShift; break;   // VK_OEM_4
        case Qt::Key_Bar: code = 0xDC; m |= kModShift; break;         // VK_OEM_5
        case Qt::Key_BraceRight: code = 0xDD; m |= kModShift; break;  // VK_OEM_6
        case Qt::Key_QuoteDbl: code = 0xDE; m |= kModShift; break;    // VK_OEM_7
        default: return {};
        }
    }
    return {m, code};
}

QString winKeyProblem(const QKeySequence &keys)
{
    if (const QString problem = globalKeyProblem(keys); !problem.isEmpty())
        return problem;
    if (!toWinHotkey(keys).valid())
        return i18n("Unsupported key combination: %1").arg(keys.toString(QKeySequence::PortableText));
    return {};
}

size_t qHash(const MacHotkeySpec &key, size_t seed) noexcept
{
    return qHashMulti(seed, key.modifiers, key.keyCode);
}

MacHotkeySpec toMacHotkey(const QKeySequence &keys)
{
    if (keys.count() != 1)
        return {};
    // Values from HIToolbox/Events.h; mac_hotkeys.cpp compares them with the header.
    static const QHash<int, quint32> codes = {
        {Qt::Key_A, 0x00}, {Qt::Key_B, 0x0B}, {Qt::Key_C, 0x08}, {Qt::Key_D, 0x02}, {Qt::Key_E, 0x0E}, {Qt::Key_F, 0x03},
        {Qt::Key_G, 0x05}, {Qt::Key_H, 0x04}, {Qt::Key_I, 0x22}, {Qt::Key_J, 0x26}, {Qt::Key_K, 0x28}, {Qt::Key_L, 0x25},
        {Qt::Key_M, 0x2E}, {Qt::Key_N, 0x2D}, {Qt::Key_O, 0x1F}, {Qt::Key_P, 0x23}, {Qt::Key_Q, 0x0C}, {Qt::Key_R, 0x0F},
        {Qt::Key_S, 0x01}, {Qt::Key_T, 0x11}, {Qt::Key_U, 0x20}, {Qt::Key_V, 0x09}, {Qt::Key_W, 0x0D}, {Qt::Key_X, 0x07},
        {Qt::Key_Y, 0x10}, {Qt::Key_Z, 0x06},
        {Qt::Key_0, 0x1D}, {Qt::Key_1, 0x12}, {Qt::Key_2, 0x13}, {Qt::Key_3, 0x14}, {Qt::Key_4, 0x15},
        {Qt::Key_5, 0x17}, {Qt::Key_6, 0x16}, {Qt::Key_7, 0x1A}, {Qt::Key_8, 0x1C}, {Qt::Key_9, 0x19},
        {Qt::Key_Equal, 0x18}, {Qt::Key_Minus, 0x1B}, {Qt::Key_BracketRight, 0x1E}, {Qt::Key_BracketLeft, 0x21},
        {Qt::Key_Apostrophe, 0x27}, {Qt::Key_Semicolon, 0x29}, {Qt::Key_Backslash, 0x2A}, {Qt::Key_Comma, 0x2B},
        {Qt::Key_Slash, 0x2C}, {Qt::Key_Period, 0x2F}, {Qt::Key_QuoteLeft, 0x32},
        {Qt::Key_Return, 0x24}, {Qt::Key_Enter, 0x4C}, {Qt::Key_Tab, 0x30}, {Qt::Key_Space, 0x31}, {Qt::Key_Backspace, 0x33},
        {Qt::Key_Escape, 0x35}, {Qt::Key_Delete, 0x75}, {Qt::Key_Home, 0x73}, {Qt::Key_End, 0x77}, {Qt::Key_PageUp, 0x74},
        {Qt::Key_PageDown, 0x79}, {Qt::Key_Left, 0x7B}, {Qt::Key_Right, 0x7C}, {Qt::Key_Down, 0x7D}, {Qt::Key_Up, 0x7E},
        {Qt::Key_F1, 0x7A}, {Qt::Key_F2, 0x78}, {Qt::Key_F3, 0x63}, {Qt::Key_F4, 0x76}, {Qt::Key_F5, 0x60},
        {Qt::Key_F6, 0x61}, {Qt::Key_F7, 0x62}, {Qt::Key_F8, 0x64}, {Qt::Key_F9, 0x65}, {Qt::Key_F10, 0x6D},
        {Qt::Key_F11, 0x67}, {Qt::Key_F12, 0x6F}, {Qt::Key_F13, 0x69}, {Qt::Key_F14, 0x6B}, {Qt::Key_F15, 0x71},
        {Qt::Key_F16, 0x6A}, {Qt::Key_F17, 0x40}, {Qt::Key_F18, 0x4F}, {Qt::Key_F19, 0x50}, {Qt::Key_F20, 0x5A},
    };
    static const QHash<int, quint32> keypad = {
        {Qt::Key_0, 0x52}, {Qt::Key_1, 0x53}, {Qt::Key_2, 0x54}, {Qt::Key_3, 0x55}, {Qt::Key_4, 0x56},
        {Qt::Key_5, 0x57}, {Qt::Key_6, 0x58}, {Qt::Key_7, 0x59}, {Qt::Key_8, 0x5B}, {Qt::Key_9, 0x5C},
        {Qt::Key_Period, 0x41}, {Qt::Key_Asterisk, 0x43}, {Qt::Key_Plus, 0x45}, {Qt::Key_Slash, 0x4B},
        {Qt::Key_Minus, 0x4E}, {Qt::Key_Equal, 0x51}, {Qt::Key_Enter, 0x4C},
    };
    // Shifted digits and punctuation as QKeySequenceEdit records them on US layouts.
    static const QHash<int, int> shifted = {
        {Qt::Key_ParenRight, Qt::Key_0},  {Qt::Key_Exclam, Qt::Key_1},      {Qt::Key_At, Qt::Key_2},
        {Qt::Key_NumberSign, Qt::Key_3},  {Qt::Key_Dollar, Qt::Key_4},      {Qt::Key_Percent, Qt::Key_5},
        {Qt::Key_AsciiCircum, Qt::Key_6}, {Qt::Key_Ampersand, Qt::Key_7},   {Qt::Key_Asterisk, Qt::Key_8},
        {Qt::Key_ParenLeft, Qt::Key_9},   {Qt::Key_Colon, Qt::Key_Semicolon}, {Qt::Key_Plus, Qt::Key_Equal},
        {Qt::Key_Less, Qt::Key_Comma},    {Qt::Key_Underscore, Qt::Key_Minus}, {Qt::Key_Greater, Qt::Key_Period},
        {Qt::Key_Question, Qt::Key_Slash}, {Qt::Key_AsciiTilde, Qt::Key_QuoteLeft}, {Qt::Key_BraceLeft, Qt::Key_BracketLeft},
        {Qt::Key_Bar, Qt::Key_Backslash}, {Qt::Key_BraceRight, Qt::Key_BracketRight}, {Qt::Key_QuoteDbl, Qt::Key_Apostrophe},
        {Qt::Key_Backtab, Qt::Key_Tab},
    };

    const Qt::KeyboardModifiers mods = keys[0].keyboardModifiers();
    int key = keys[0].key();
    MacHotkeySpec spec;
    if (mods & Qt::ControlModifier)
        spec.modifiers |= 0x0100;  // cmdKey
    if (mods & Qt::ShiftModifier)
        spec.modifiers |= 0x0200;  // shiftKey
    if (mods & Qt::AltModifier)
        spec.modifiers |= 0x0800;  // optionKey
    if (mods & Qt::MetaModifier)
        spec.modifiers |= 0x1000;  // controlKey

    if ((mods & Qt::KeypadModifier) && keypad.contains(key)) {
        spec.keyCode = keypad.value(key);
        return spec;
    }
    if (const auto it = shifted.constFind(key); it != shifted.constEnd()) {
        key = it.value();
        spec.modifiers |= 0x0200;
    }
    const auto it = codes.constFind(key);
    if (it == codes.constEnd())
        return {};
    spec.keyCode = it.value();
    return spec;
}

QString macKeyProblem(const QKeySequence &keys)
{
    bool needsModifier = false;
    if (const QString problem = keyProblem(keys, &needsModifier); !problem.isEmpty())
        return problem;
    if (needsModifier)
        return i18n("%1 needs ⌘, ⌥ or ⌃; otherwise it would stop working in other programs").arg(shownKeys(keys));
    if (!toMacHotkey(keys).valid())
        return i18n("Unsupported key combination: %1").arg(shownKeys(keys));
    return {};
}

QString shownKeys(const QKeySequence &keys)
{
#ifdef Q_OS_MACOS
    return keys.toString(QKeySequence::NativeText);
#else
    return keys.toString(QKeySequence::PortableText);
#endif
}

QString keyNames(const QString &text)
{
#ifdef Q_OS_MACOS
    return macKeyNames(text);
#else
    return text;
#endif
}

QString macKeyNames(QString text)
{
    return text.replace(QLatin1String("Ctrl+"), QStringLiteral("⌘"))
        .replace(QLatin1String("Alt+"), QStringLiteral("⌥"))
        .replace(QLatin1String("Shift+"), QStringLiteral("⇧"))
        .replace(QLatin1String("Meta+"), QStringLiteral("⌃"));
}

QString hotkeyReport(const QList<HotkeyResult> &results)
{
    QStringList parts;
    for (const HotkeyResult &result : results) {
        parts.append(result.error.isEmpty() ? QStringLiteral("%1 %2").arg(result.description, result.keys)
                                            : i18n("%1 not registered (%2)").arg(result.description, result.error));
    }
    return i18n("Global hotkeys: ") + parts.join(i18n("; "));
}

}  // namespace pd
