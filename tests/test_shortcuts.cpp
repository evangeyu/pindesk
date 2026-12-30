// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/i18n.h"
#include "core/shortcut_spec.h"

#include <QSet>
#include <QtTest>

using namespace pd;

class TestShortcuts : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { setLanguage(QStringLiteral("en")); }

    void triggerNotation()
    {
        QCOMPARE(xdgTrigger(QStringLiteral("Ctrl+Alt+1")), QStringLiteral("CTRL+ALT+1"));
        QCOMPARE(xdgTrigger(QStringLiteral("Ctrl+Alt+V")), QStringLiteral("CTRL+ALT+v"));
        QCOMPARE(xdgTrigger(QStringLiteral("Meta+Shift+S")), QStringLiteral("LOGO+SHIFT+s"));
        QCOMPARE(xdgTrigger(QStringLiteral(" ctrl + shift + f5 ")), QStringLiteral("CTRL+SHIFT+F5"));
        QCOMPARE(xdgTrigger(QStringLiteral("F1")), QStringLiteral("F1"));
        QCOMPARE(xdgTrigger(QStringLiteral("Print")), QStringLiteral("Print"));
        QCOMPARE(xdgTrigger(QStringLiteral("Ctrl+PgUp")), QStringLiteral("CTRL+Prior"));
        QCOMPARE(xdgTrigger(QStringLiteral("Ctrl+`")), QStringLiteral("CTRL+grave"));
        QCOMPARE(xdgTrigger(QStringLiteral("Ctrl+,")), QStringLiteral("CTRL+comma"));
    }

    void whatCannotBeAGlobalKey()
    {
        QVERIFY(xdgTrigger(QString()).isEmpty());
        QVERIFY(xdgTrigger(QStringLiteral("none")).isEmpty());
        QVERIFY(xdgTrigger(QStringLiteral("Ctrl+")).isEmpty());             // no key
        QVERIFY(xdgTrigger(QStringLiteral("Ctrl+Alt")).isEmpty());          // a modifier is not a key
        QVERIFY(xdgTrigger(QStringLiteral("Hyper+A")).isEmpty());           // unknown modifier
        QVERIFY(xdgTrigger(QStringLiteral("Ctrl+Ctrl+A")).isEmpty());       // repeated modifier
        QVERIFY(xdgTrigger(QStringLiteral("Ctrl+K, Ctrl+C")).isEmpty());    // chord
        QVERIFY(xdgTrigger(QStringLiteral("Ctrl+F99")).isEmpty());
        QVERIFY(xdgTrigger(QStringLiteral("Ctrl+\u4e2d")).isEmpty());       // not a key name
    }

    void defaults()
    {
        const QList<ShortcutAction> actions = defaultShortcutActions();
        QSet<QString> ids;
        QSet<QString> keys;
        for (const ShortcutAction &action : actions) {
            QVERIFY(!action.id.isEmpty());
            QVERIFY(!action.description.isEmpty());
            QVERIFY2(!ids.contains(action.id), qPrintable(action.id));
            ids.insert(action.id);
            if (action.defaultKeys.isEmpty())
                continue;
            // Every default must be expressible, and no two actions may share a key.
            QVERIFY2(!xdgTrigger(action.defaultKeys).isEmpty(), qPrintable(action.defaultKeys));
            QVERIFY2(!keys.contains(action.defaultKeys), qPrintable(action.defaultKeys));
            keys.insert(action.defaultKeys);
        }
        QVERIFY(ids.contains(QStringLiteral("capture")));
        QVERIFY(ids.contains(QStringLiteral("toggle")));
    }

    void keysThatOtherProgramsNeed_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<bool>("usable");
        for (const char *keys : {"Ctrl+Alt+1", "Ctrl+Shift+A", "Meta+S", "Alt+Space", "F1", "Shift+F5", "F24", "Print", "Shift+Print", "Pause"})
            QTest::newRow(keys) << QString::fromLatin1(keys) << true;
        for (const char *keys : {"A", "Shift+A", "1", "Space", "Return", "Esc", "Tab", "Shift+Tab", "Del", "Left", "/", "Ctrl+K, Ctrl+C"})
            QTest::newRow(keys) << QString::fromLatin1(keys) << false;
        QTest::newRow("none") << QString() << false;
    }

    void keysThatOtherProgramsNeed()
    {
        QFETCH(QString, keys);
        QFETCH(bool, usable);
        QCOMPARE(globalKeyProblem(QKeySequence(keys, QKeySequence::PortableText)).isEmpty(), usable);
    }

    void defaultKeysAreUsable()
    {
        for (const ShortcutAction &action : defaultShortcutActions()) {
            if (!action.defaultKeys.isEmpty()) {
                const QKeySequence seq(action.defaultKeys, QKeySequence::PortableText);
                QCOMPARE(globalKeyProblem(seq), QString());
                QCOMPARE(winKeyProblem(seq), QString());
            }
        }
    }

    void winHotkeyHandlesShiftedAndKeypadKeys()
    {
        auto spec = [](const char *keys) { return toWinHotkey(QKeySequence(QString::fromLatin1(keys), QKeySequence::PortableText)); };
        auto valid = [](const char *keys) { return winKeyProblem(QKeySequence(QString::fromLatin1(keys), QKeySequence::PortableText)).isEmpty(); };

        const WinHotkeySpec ctrlShift1 = spec("Ctrl+Shift+1");
        QVERIFY(ctrlShift1.valid());
        QCOMPARE(ctrlShift1.vk, quint32('1'));
        QCOMPARE(ctrlShift1.modifiers, quint32(0x4000 | 0x0002 | 0x0004));
        QCOMPARE(spec("Ctrl+!"), ctrlShift1);
        QCOMPARE(spec("Ctrl+Shift+!"), ctrlShift1);
        QVERIFY(valid("Ctrl+!"));
        QVERIFY(valid("Ctrl+Shift+1"));

        QCOMPARE(spec("Ctrl++"), spec("Ctrl+Shift+="));
        QCOMPARE(spec("Ctrl+_"), spec("Ctrl+Shift+-"));
        QCOMPARE(spec("Ctrl+?"), spec("Ctrl+Shift+/"));
        QVERIFY(valid("Ctrl++"));
        QVERIFY(valid("Ctrl+_"));
        QVERIFY(valid("Ctrl+?"));

        const WinHotkeySpec num1 = spec("Ctrl+Num+1");
        QVERIFY(num1.valid());
        QCOMPARE(num1.vk, quint32(0x61));  // VK_NUMPAD1
        QVERIFY(!(num1 == spec("Ctrl+1")));
        QVERIFY(valid("Ctrl+Num+1"));

        for (const char *bad : {"F25", "Ctrl+F25", "Ctrl+CapsLock", "Media Play", "!", "Shift+!"})
            QVERIFY2(!valid(bad), bad);
    }

    void macHotkeysUseTheCommandKeyForCtrl()
    {
        auto keys = [](const char *text) { return QKeySequence(QString::fromLatin1(text), QKeySequence::PortableText); };
        auto spec = [keys](const char *text) { return toMacHotkey(keys(text)); };
        constexpr quint32 command = 0x0100, shift = 0x0200, option = 0x0800, control = 0x1000;

        QCOMPARE(spec("Ctrl+Alt+1"), (MacHotkeySpec{command | option, 0x12}));
        QCOMPARE(spec("Ctrl+Alt+V"), (MacHotkeySpec{command | option, 0x09}));
        QCOMPARE(spec("Meta+Shift+F5"), (MacHotkeySpec{control | shift, 0x60}));
        QVERIFY(spec("Ctrl+A").valid());  // its key code is 0
        QCOMPARE(spec("Ctrl+A").keyCode, quint32(0));
        QCOMPARE(spec("Ctrl+!"), spec("Ctrl+Shift+1"));
        QCOMPARE(spec("Ctrl+?"), spec("Ctrl+Shift+/"));
        QCOMPARE(spec("Ctrl+Num+1"), (MacHotkeySpec{command, 0x53}));
        QCOMPARE(spec("Ctrl+Num++"), (MacHotkeySpec{command, 0x45}));

        for (const ShortcutAction &action : defaultShortcutActions()) {
            if (!action.defaultKeys.isEmpty())
                QCOMPARE(macKeyProblem(QKeySequence(action.defaultKeys, QKeySequence::PortableText)), QString());
        }
        for (const char *good : {"F1", "Shift+F19", "Meta+Space", "Alt+Left"})
            QVERIFY2(macKeyProblem(keys(good)).isEmpty(), good);
        for (const char *bad : {"", "A", "Shift+!", "F24", "Print", "Ctrl+Ins", "Ctrl+K, Ctrl+C", "Ctrl+Media Play"})
            QVERIFY2(!macKeyProblem(keys(bad)).isEmpty(), bad);

        // No two keys share a code, or one of them would take the other's place.
        QHash<MacHotkeySpec, QString> seen;
        for (int key = Qt::Key_Space; key <= Qt::Key_Z; ++key) {
            const QKeySequence sequence(QKeyCombination(Qt::ControlModifier, Qt::Key(key)));
            const MacHotkeySpec native = toMacHotkey(sequence);
            if (!native.valid())
                continue;
            QVERIFY2(!seen.contains(native), qPrintable(sequence.toString() + QLatin1String(" and ") + seen.value(native)));
            seen.insert(native, sequence.toString());
        }
        QVERIFY(seen.size() >= 36);
    }

    void macKeyNamesAreTheSignsOnTheKeyboard()
    {
        QCOMPARE(macKeyNames(QStringLiteral("Copy\tCtrl+C")), QStringLiteral("Copy\t⌘C"));
        QCOMPARE(macKeyNames(QStringLiteral("Ctrl+Alt+Shift+V")), QStringLiteral("⌘⌥⇧V"));
        QCOMPARE(macKeyNames(QStringLiteral("Unfold\tDouble click")), QStringLiteral("Unfold\tDouble click"));
    }

    void hotkeyReportTellsWhatIsReallyRegistered()
    {
        QCOMPARE(hotkeyReport({{QStringLiteral("Capture"), QStringLiteral("Ctrl+1"), {}},
                               {QStringLiteral("Toggle"), QStringLiteral("Ctrl+2"), QStringLiteral("Ctrl+2 is taken")}}),
                 QStringLiteral("Global hotkeys: Capture Ctrl+1; Toggle not registered (Ctrl+2 is taken)"));
    }
};

QTEST_APPLESS_MAIN(TestShortcuts)
#include "test_shortcuts.moc"
