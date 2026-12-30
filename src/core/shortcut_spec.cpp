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

QString globalKeyProblem(const QKeySequence &keys)
{
    if (keys.isEmpty())
        return i18n("No valid key");
    if (keys.count() != 1)
        return i18n("A global hotkey has to be a single key combination");
    const int key = keys[0].key();
    if (key == Qt::Key_unknown)
        return i18n("No valid key");
    if ((key >= Qt::Key_F1 && key <= Qt::Key_F35) || key == Qt::Key_Print || key == Qt::Key_Pause)
        return {};
    if (keys[0].keyboardModifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return {};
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
