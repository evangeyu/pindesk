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
    if (keys.count() != 1)
        return i18n("A global hotkey has to be a single key combination");
    const int key = keys[0].key();
    if ((key >= Qt::Key_F1 && key <= Qt::Key_F35) || key == Qt::Key_Print || key == Qt::Key_Pause)
        return {};
    if (keys[0].keyboardModifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return {};
    return i18n("%1 needs Ctrl, Alt or Win; otherwise it would stop working in other programs").arg(keys.toString(QKeySequence::PortableText));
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
