// SPDX-FileCopyrightText: 2026 EvangeYu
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
#include <QLockFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

#include <chrono>
#include <memory>
#include <thread>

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

    QString language = QStringLiteral("C.UTF-8");  // what the system is set to

    QString path(const QString &name) const { return m_dir.path() + QLatin1Char('/') + name; }
    QString data(const QString &name = {}) const { return path(QStringLiteral(".local/share/pindesk/pindesk")) + name; }
    QString index() const { return data(QStringLiteral("/session/v1/index.json")); }
    QStringList images() const { return QDir(data(QStringLiteral("/session/v1/images"))).entryList({QStringLiteral("*.png")}, QDir::Files); }

    // Which pins a running program has, and which ones are in the saved session.
    QSet<QString> pins(int display = 101) const { return idsIn(cli({QStringLiteral("list"), QStringLiteral("--json")}, display).out.toUtf8()); }
    QSet<QString> savedPins() const { return idsIn(read(index())); }
    static QSet<QString> idsIn(const QByteArray &json)
    {
        QSet<QString> ids;
        const QJsonArray pins = QJsonDocument::fromJson(json).object().value(QStringLiteral("pins")).toArray();
        for (const QJsonValue &pin : pins)
            ids.insert(QUuid::fromString(pin.toObject().value(QStringLiteral("id")).toString()).toString(QUuid::WithoutBraces));
        return ids;
    }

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
        env.insert(QStringLiteral("LANG"), language);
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
    void theLanguageIsThatOfTheSystemUnlessItIsSet()
    {
        Home home;
        const auto chinese = [&home](const QString &language, const QByteArray &settings) {
            home.language = language;
            home.write(QStringLiteral(".config/pindesk/pindesk.conf"), settings);
            const Result help = home.cli({"--help"});
            return help.code == 0 && help.out.contains(QRegularExpression(QStringLiteral("[\\x{4e00}-\\x{9fff}]")));
        };
        QVERIFY(!chinese("C.UTF-8", ""));
        QVERIFY(!chinese("de_DE.UTF-8", ""));
        QVERIFY(chinese("zh_CN.UTF-8", ""));
        QVERIFY(chinese("en_US.UTF-8", "[ui]\nlanguage=zh_CN\n"));
        QVERIFY(!chinese("zh_CN.UTF-8", "[ui]\nlanguage=en\n"));
    }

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

    void aStartWaitsForTheOneThatIsLeaving()
    {
        Home home;
        auto program = home.start();
        QVERIFY(program);
        const QStringList locks = QDir(home.path(QString())).entryList({QStringLiteral("pindesk-*.lock")}, QDir::Files | QDir::Hidden);
        QCOMPARE(locks.size(), 1);
        QVERIFY(home.stop(*program));

        // No longer answering, but not gone yet: that is what the next one finds right after `quit`.
        QLockFile leaving(home.path(locks.first()));
        leaving.setStaleLockTime(0);
        QVERIFY(leaving.tryLock(0));
        std::thread gone([&leaving] {
            std::this_thread::sleep_for(std::chrono::milliseconds(700));
            leaving.unlock();
        });
        program = home.start();
        gone.join();
        QVERIFY(program);
        QCOMPARE(home.cli({"list"}).code, 0);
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
        QVERIFY(home.cli({"doctor"}).out.contains(QStringLiteral("session index is damaged")));
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        const Result quit = home.cli({"quit"});
        QCOMPARE(quit.code, 0);
        QVERIFY2(quit.err.contains(QStringLiteral("have not been saved")), qPrintable(quit.err));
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
        QVERIFY2(cleared.out.contains(QStringLiteral("not saved any more during this run")), qPrintable(cleared.out));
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
        QVERIFY(refused.err.contains(QStringLiteral("Another PinDesk")));
        const Result standalone = home.cli({"clear-session"}, 103);
        QCOMPARE(standalone.code, 1);
        QCOMPARE(home.images().size(), 1);

        // A refused request changes nothing: what comes after it is saved as if it had not been made.
        const QSet<QString> ofFirst = home.pins(101);
        QCOMPARE(ofFirst.size(), 1);
        QSet<QString> expected = ofFirst;
        if (firstStopsFirst) {
            QVERIFY(home.stop(*first, 101));
            QCOMPARE(home.cli({"pin", "example.ppm"}, 102).code, 0);
            const QSet<QString> ofSecond = home.pins(102);
            QCOMPARE(ofSecond.size(), 2);
            expected += ofSecond;
            QVERIFY(home.stop(*second, 102));
        } else {
            QVERIFY(home.stop(*second, 102));
            QVERIFY(home.stop(*first, 101));
        }
        QCOMPARE(home.savedPins(), expected);
        const QJsonArray pins = QJsonDocument::fromJson(home.read(home.index())).object().value("pins").toArray();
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
        const QByteArray settings = home.read(".config/pindesk/pindesk.conf");
        QVERIFY(!settings.isEmpty());
        const Result refused = home.cli({"uninstall", "--purge"}, 102);
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.err.contains(QStringLiteral("settings and the saved session were not deleted")), qPrintable(refused.err));
        QCOMPARE(home.images().size(), 1);
        QCOMPARE(home.read(".config/pindesk/pindesk.conf"), settings);  // both or neither
        QVERIFY(home.stop(*other, 101));
        home.cli({"uninstall", "--purge"}, 102);
        QVERIFY(!QDir(home.data()).exists());
        QVERIFY(!QFile::exists(home.path(".config/pindesk/pindesk.conf")));
    }

    void purgeLeavesOtherFilesAlone()
    {
        Home home;
        const auto program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        QVERIFY(home.stop(*program));
        home.write(home.data("/mine.txt"), "keep");
        const Result result = home.cli({"uninstall", "--purge"});
        QCOMPARE(QDir(home.data()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{"mine.txt"});
        QVERIFY2(result.out.contains(QStringLiteral("contains other files")), qPrintable(result.out));
    }

    // Without seeing both the settings and the data nobody knows whether something would stay
    // behind or is in use, so nothing is removed.
    void purgeNeedsToSeeEverything_data()
    {
        QTest::addColumn<QString>("folder");
        QTest::newRow("data") << QStringLiteral(".local/share/pindesk");
        QTest::newRow("settings") << QStringLiteral(".config/pindesk");
    }

    void purgeNeedsToSeeEverything()
    {
        QFETCH(QString, folder);
        Home home;
        const auto program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        QTRY_COMPARE(home.savedPins().size(), 1);  // also while it still runs: its lock cannot be seen either
        const QString settings = home.path(QStringLiteral(".config/pindesk/pindesk.conf"));
        const auto usual = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
        QVERIFY(QFile::setPermissions(home.path(folder), QFileDevice::Permissions()));
        if (QFileInfo(home.path(folder)).isReadable()) {
            QFile::setPermissions(home.path(folder), usual);
            QSKIP("folder permissions do not apply here");
        }
        const Result refused = home.cli({"uninstall", "--purge"}, 102);
        QFile::setPermissions(home.path(folder), usual);
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.err.contains(home.path(folder)), qPrintable(refused.err));
        QVERIFY(QFile::exists(settings));
        QCOMPARE(home.savedPins().size(), 1);
        QCOMPARE(home.images().size(), 1);
        QVERIFY(home.stop(*program));
        QCOMPARE(home.cli({"uninstall", "--purge"}).code, 0);
        QVERIFY(!QFile::exists(settings));
        QVERIFY(!QDir(home.data()).exists());
    }

    void purgeDoesNotFollowALinkToOtherFiles()
    {
        Home home;
        const auto program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        QVERIFY(home.stop(*program));
        QVERIFY(QDir().rename(home.data("/session"), home.path("elsewhere")));
        QVERIFY(QFile::link(home.path("elsewhere"), home.data("/session")));
        QVERIFY(QDir().mkpath(home.path("elsewhere/photos")));
        const QStringList others{"elsewhere/notes.txt", "elsewhere/photos/a.png", "elsewhere/v1/readme", "elsewhere/v1/images/b.png"};
        for (const QString &other : others)
            home.write(other, "keep");
        home.cli({"uninstall", "--purge"});
        for (const QString &other : others)
            QCOMPARE(home.read(other), QByteArray("keep"));
    }

    void aLastCloseThatWasNotSavedIsReported()
    {
        Home home;
        auto program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        QTRY_COMPARE(home.savedPins().size(), 1);
        const QString folder = home.data("/session");
        const auto usual = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
        QVERIFY(QFile::setPermissions(folder, QFileDevice::Permissions()));
        if (QFileInfo(folder).isReadable()) {
            QFile::setPermissions(folder, usual);
            QSKIP("folder permissions do not apply here");
        }
        QCOMPARE(home.cli({"close", "all"}).code, 0);
        const Result quit = home.cli({"quit"});
        const bool ended = program->waitForFinished(8000);
        QFile::setPermissions(folder, usual);
        QVERIFY(ended);
        QVERIFY2(quit.err.contains(QStringLiteral("may come back at the next start")), qPrintable(quit.err));

        // Closed and saved, there is nothing to say.
        program = home.start();
        QVERIFY(program);
        QCOMPARE(home.pins().size(), 1);
        QCOMPARE(home.cli({"close", "all"}).code, 0);
        const Result quiet = home.cli({"quit"});
        QVERIFY(program->waitForFinished(8000));
        QCOMPARE(quiet.code, 0);
        QVERIFY2(quiet.err.isEmpty(), qPrintable(quiet.err));
    }

    void aPlaceOutsideTheScreenIsCorrected()
    {
        Home home;
        auto program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        QVERIFY(home.stop(*program));
        const QByteArray saved = home.read(home.index());
        for (const QPoint &place : {QPoint(-900000, 40), QPoint(40, 900000), QPoint(900000, -900000), QPoint(60, 70)}) {
            for (const bool withScreen : {true, false}) {
                QJsonObject root = QJsonDocument::fromJson(saved).object();
                QJsonObject pin = root.value(QStringLiteral("pins")).toArray().at(0).toObject();
                pin.insert(QStringLiteral("x"), place.x());
                pin.insert(QStringLiteral("y"), place.y());
                pin.remove(QStringLiteral("nx"));
                pin.remove(QStringLiteral("ny"));
                if (!withScreen) {
                    pin.remove(QStringLiteral("screenWidth"));
                    pin.remove(QStringLiteral("screenHeight"));
                }
                root.insert(QStringLiteral("pins"), QJsonArray{pin});
                home.write(home.index(), QJsonDocument(root).toJson());
                program = home.start();
                QVERIFY(program);
                const QJsonObject shown = QJsonDocument::fromJson(home.cli({"list", "--json"}).out.toUtf8()).object()
                                              .value(QStringLiteral("pins")).toArray().at(0).toObject();
                QVERIFY(home.stop(*program));
                const QRect rect(shown.value(QStringLiteral("x")).toInt(), shown.value(QStringLiteral("y")).toInt(),
                                 shown.value(QStringLiteral("width")).toInt(), shown.value(QStringLiteral("height")).toInt());
                const QRect seen = rect.intersected(QRect(0, 0, 800, 800));  // the offscreen display
                QVERIFY2(seen.width() >= 16 && seen.height() >= 16,
                         qPrintable(QStringLiteral("%1,%2 -> %3,%4").arg(place.x()).arg(place.y()).arg(rect.x()).arg(rect.y())));
                if (place == QPoint(60, 70))
                    QCOMPARE(rect.topLeft(), place);  // a good one is not touched
            }
        }
    }

    void anImageFolderThatCannotBeRead()
    {
        Home home;
        auto program = home.start();
        QVERIFY(program);
        QCOMPARE(home.cli({"pin", "example.ppm"}).code, 0);
        const QSet<QString> pins = home.pins();
        QVERIFY(home.stop(*program));
        const QString folder = home.data("/session/v1/images");
        const auto usual = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;

        // Nothing may be called cleared that is still there.
        QVERIFY(QFile::setPermissions(folder, QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        if (!QDir(folder).entryList(QDir::Files).isEmpty()) {
            QFile::setPermissions(folder, usual);
            QSKIP("folder permissions do not apply here");
        }
        const Result refused = home.cli({"clear-session"});
        QFile::setPermissions(folder, usual);
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.err.contains(folder), qPrintable(refused.err));
        QCOMPARE(home.images().size(), 1);
        QCOMPARE(home.savedPins(), pins);

        // A start at such a moment says what is wrong and does not cost the pin.
        QVERIFY(QFile::setPermissions(folder, QFileDevice::Permissions()));
        program = home.start();
        const QString report = home.cli({"doctor"}).out;
        const bool stopped = program && home.stop(*program);
        QFile::setPermissions(folder, usual);
        QVERIFY(stopped);
        QVERIFY2(report.contains(QStringLiteral("was not restored")), qPrintable(report));
        program = home.start();
        QVERIFY(program);
        QCOMPARE(home.pins(), pins);
        QVERIFY(home.stop(*program));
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
