// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "platform/mac/mac_launch.h"

#include <QTest>
#include <QXmlStreamReader>

using namespace pd;

class TestMacLaunch : public QObject
{
    Q_OBJECT

private slots:
    void bundleOfAnExecutable_data()
    {
        QTest::addColumn<QString>("executable");
        QTest::addColumn<QString>("bundle");
        QTest::newRow("installed") << QStringLiteral("/Applications/PinDesk.app/Contents/MacOS/PinDesk") << QStringLiteral("/Applications/PinDesk.app");
        QTest::newRow("spaces") << QStringLiteral("/Users/a b/My Apps/PinDesk 2.app/Contents/MacOS/PinDesk")
                                << QStringLiteral("/Users/a b/My Apps/PinDesk 2.app");
        QTest::newRow("inside another one") << QStringLiteral("/A.app/Contents/Helpers/B.app/Contents/MacOS/b")
                                            << QStringLiteral("/A.app/Contents/Helpers/B.app");
        QTest::newRow("no bundle") << QStringLiteral("/usr/local/bin/pindesk") << QString();
        QTest::newRow("no name") << QStringLiteral("/tmp/.app/Contents/MacOS/pindesk") << QString();
        QTest::newRow("another folder") << QStringLiteral("/Applications/PinDesk.app/Contents/Resources/pindesk") << QString();
        QTest::newRow("empty") << QString() << QString();
    }

    void bundleOfAnExecutable()
    {
        QFETCH(QString, executable);
        QFETCH(QString, bundle);
        QCOMPARE(mac::bundleOf(executable), bundle);
    }

    void launchAgentIsAPropertyList()
    {
        const QString program = QStringLiteral("/Users/张三/A & B <x>/PinDesk.app/Contents/MacOS/PinDesk");
        const QByteArray text = mac::launchAgent(QStringLiteral("io.github.pindesk"), program);
        QVERIFY(text.contains("<!DOCTYPE plist PUBLIC"));
        QXmlStreamReader xml(text);
        QHash<QString, QStringList> values;  // key -> its strings, or the name of its element
        QString key;
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement)
                continue;
            const QString name = xml.name().toString();
            if (name == QLatin1String("key"))
                key = xml.readElementText();
            else if (name == QLatin1String("string"))
                values[key].append(xml.readElementText());
            else if (name == QLatin1String("true"))
                values[key].append(name);
        }
        QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
        QCOMPARE(values.value(QStringLiteral("Label")), QStringList{QStringLiteral("io.github.pindesk")});
        QCOMPARE(values.value(QStringLiteral("ProgramArguments")), (QStringList{program, QStringLiteral("background")}));
        QCOMPARE(values.value(QStringLiteral("RunAtLoad")), QStringList{QStringLiteral("true")});
        QCOMPARE(values.value(QStringLiteral("LimitLoadToSessionType")), QStringList{QStringLiteral("Aqua")});
    }
};

QTEST_APPLESS_MAIN(TestMacLaunch)
#include "test_mac_launch.moc"
