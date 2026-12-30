// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// The program as a whole, driven through its command line: what happens to the user's files
// when something goes wrong. Every test gets a home and a runtime folder of its own, no
// session bus and no display, so nothing of the real desktop is touched.
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

namespace {

struct Result {
    int code = -1;
    QString out;
    QString err;
};

class Home
{
public:
    Home()
    {
        QDir().mkpath(m_dir.path() + QStringLiteral("/.config/pindesk"));
        write(QStringLiteral(".config/pindesk/pindesk.conf"), "[session]\nrestore=true\n[shortcuts]\nenabled=false\n");
        write(QStringLiteral("example.ppm"), "P6\n30 30\n255\n" + QByteArray("\x0a\x5a\x96").repeated(900));
    }

    QString path(const QString &name) const { return m_dir.path() + QLatin1Char('/') + name; }
    QString data(const QString &name = {}) const { return path(QStringLiteral(".local/share/pindesk/pindesk")) + name; }
    QString index() const { return data(QStringLiteral("/session/v1/index.json")); }
    QStringList images() const { return QDir(data(QStringLiteral("/session/v1/images"))).entryList({QStringLiteral("*.png")}, QDir::Files); }

    void write(const QString &name, const QByteArray &bytes) const
    {
        QFile file(QDir::isAbsolutePath(name) ? name : path(name));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(bytes);
    }
    QByteArray read(const QString &name) const
    {
        QFile file(QDir::isAbsolutePath(name) ? name : path(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    // `display` tells graphical sessions of the same user apart.
    QProcessEnvironment environment(int display) const
    {
        QProcessEnvironment env;
        env.insert(QStringLiteral("HOME"), m_dir.path());
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), m_dir.path());
        env.insert(QStringLiteral("TMPDIR"), m_dir.path());
        env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"), QStringLiteral("unix:path=/nonexistent"));
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("DISPLAY"), QStringLiteral(":%1").arg(display));
        env.insert(QStringLiteral("LANG"), QStringLiteral("C.UTF-8"));
        env.insert(QStringLiteral("PATH"), QStringLiteral("/usr/bin:/bin"));
        return env;
    }

    Result cli(const QStringList &arguments, int display = 101) const
    {
        QProcess process;
        process.setProcessEnvironment(environment(display));
        process.setWorkingDirectory(m_dir.path());
        process.start(QStringLiteral(PINDESK_PROGRAM), arguments);
        if (!process.waitForFinished(15000))
            return {};
        return {process.exitCode(), QString::fromUtf8(process.readAllStandardOutput()), QString::fromUtf8(process.readAllStandardError())};
    }

    std::unique_ptr<QProcess> start(int display = 101) const
    {
        auto process = std::make_unique<QProcess>();
        process->setProcessEnvironment(environment(display));
        process->setWorkingDirectory(m_dir.path());
        process->setProcessChannelMode(QProcess::MergedChannels);
        process->start(QStringLiteral(PINDESK_PROGRAM), {QStringLiteral("background")});
        for (int i = 0; i < 100; ++i) {
            if (cli({QStringLiteral("list")}, display).code == 0)
                return process;
            QTest::qWait(50);
        }
        return {};
    }

    bool stop(QProcess &process, int display = 101) const
    {
        return cli({QStringLiteral("quit")}, display).code == 0 && process.waitForFinished(8000) && process.exitCode() == 0;
    }

private:
    QTemporaryDir m_dir;
};

}  // namespace

class TestProgram : public QObject
{
    Q_OBJECT
private slots:
    void aFailedExportKeepsTheOldFile()
    {
        Home home;
        const auto program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        home.write("user.unknown", "safe");
        const Result result = home.cli({"save", "1", "user.unknown"});
        QCOMPARE(result.code, 1);
        QVERIFY(!result.err.isEmpty());
        QCOMPARE(home.read("user.unknown"), QByteArray("safe"));
        QCOMPARE(home.cli({"save", "1", "out.png"}).code, 0);
        QCOMPARE(QImage(home.path("out.png")).size(), QSize(30, 30));
        QVERIFY(home.stop(*program));
    }

    void aDamagedIndexCostsNothing()
    {
        Home home;
        auto program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        QVERIFY(home.stop(*program));
        QCOMPARE(home.images().size(), 1);
        home.write(home.index(), "{broken");

        program = home.start();
        QVERIFY(program);
        QVERIFY(home.cli({"doctor"}).out.contains(QStringLiteral("会话索引损坏")));
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        const Result quit = home.cli({"quit"});
        QCOMPARE(quit.code, 0);
        QVERIFY2(quit.err.contains(QStringLiteral("没有保存")), qPrintable(quit.err));
        QVERIFY(program->waitForFinished(8000));
        QCOMPARE(home.images().size(), 1);
        QCOMPARE(home.read(home.index()), QByteArray("{broken"));
    }

    void clearedMeansClearedUntilTheNextStart()
    {
        Home home;
        auto program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        QVERIFY(home.stop(*program));
        QVERIFY(QFile::exists(home.index()));

        program = home.start();
        QVERIFY(program);
        const Result cleared = home.cli({"clear-session"});
        QCOMPARE(cleared.code, 0);
        QVERIFY2(cleared.out.contains(QStringLiteral("本次运行不再保存")), qPrintable(cleared.out));
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        QTest::qWait(800);  // longer than the delay before a change is saved
        QVERIFY(home.stop(*program));
        QVERIFY(!QFile::exists(home.index()));
        QVERIFY(home.images().isEmpty());

        // The setting itself is untouched: the next run saves as usual.
        program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        QVERIFY(home.stop(*program));
        QCOMPARE(home.images().size(), 1);
    }

    void twoGraphicalSessionsKeepEachOthersImages_data()
    {
        QTest::addColumn<bool>("firstStopsFirst");
        QTest::newRow("second stops first") << false;
        QTest::newRow("first stops first") << true;
    }
    void twoGraphicalSessionsKeepEachOthersImages()
    {
        QFETCH(bool, firstStopsFirst);
        Home home;
        const auto first = home.start(101);
        QVERIFY(first);
        QCOMPARE(home.cli({"pin", "example.ppm"}, 101).code, 0);
        QTRY_COMPARE(home.images().size(), 1);
        const auto second = home.start(102);
        QVERIFY(second);
        QCOMPARE(home.cli({"pin", "example.ppm"}, 102).code, 0);

        // While the other one is at it, nobody deletes the shared folder from under it.
        const Result refused = home.cli({"clear-session"}, 102);
        QCOMPARE(refused.code, 1);
        QVERIFY(refused.err.contains(QStringLiteral("另一个 PinDesk")));
        const Result standalone = home.cli({"clear-session"}, 103);
        QCOMPARE(standalone.code, 1);
        QCOMPARE(home.images().size(), 1);

        if (firstStopsFirst) {
            QVERIFY(home.stop(*first, 101));
            QVERIFY(home.stop(*second, 102));
        } else {
            QVERIFY(home.stop(*second, 102));
            QVERIFY(home.stop(*first, 101));
        }
        const QJsonArray pins = QJsonDocument::fromJson(home.read(home.index())).object().value("pins").toArray();
        QVERIFY(!pins.isEmpty());
        for (const QJsonValue &pin : pins) {
            const QString file = home.data("/session/v1/") + pin.toObject().value("image").toString();
            QVERIFY2(!QImage(file).isNull(), qPrintable(file));
        }
    }

    void aSecondSessionTakesOverWhenTheFirstIsGone()
    {
        Home home;
        const auto first = home.start(101);
        QVERIFY(first);
        QCOMPARE(home.cli({"pin", "example.ppm"}, 101).code, 0);
        QTRY_COMPARE(home.images().size(), 1);
        const auto second = home.start(102);
        QVERIFY(second);
        first->kill();  // no chance to clean up: the lock is left behind
        QVERIFY(first->waitForFinished(5000));
        QCOMPARE(home.cli({"pin", "example.ppm"}, 102).code, 0);
        QVERIFY(home.stop(*second, 102));
        QCOMPARE(QJsonDocument::fromJson(home.read(home.index())).object().value("pins").toArray().size(), 2);
        QCOMPARE(home.images().size(), 2);
    }

    void purgeWaitsForTheOtherSession()
    {
        Home home;
        const auto other = home.start(101);
        QVERIFY(other);
        QCOMPARE(home.cli({"pin", "example.ppm"}, 101).code, 0);
        QTRY_VERIFY(QFile::exists(home.index()));
        const Result refused = home.cli({"uninstall", "--purge"}, 102);
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.err.contains(QStringLiteral("没有删除保存的会话")), qPrintable(refused.err));
        QCOMPARE(home.images().size(), 1);
        QVERIFY(home.stop(*other, 101));
        home.cli({"uninstall", "--purge"}, 102);
        QVERIFY(!QDir(home.data()).exists());
    }

    void clearingWithoutARunningProgram()
    {
        Home home;
        const auto program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        QVERIFY(home.stop(*program));
        QCOMPARE(home.cli({"clear-session"}).code, 0);
        QVERIFY(!QFile::exists(home.index()));
        QVERIFY(home.images().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestProgram)
#include "test_program.moc"
