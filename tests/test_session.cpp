// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "storage/session_store.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace pd;

static PinState pin(const QColor &colour, int w = 40, int h = 30)
{
    PinState s;
    s.id = QUuid::createUuid();
    s.image = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
    s.image.fill(colour);
    s.baseSize = QSizeF(w / 1.5, h / 1.5);
    s.screenName = QStringLiteral("DP-1");
    s.pos = QPoint(120, 80);
    s.hasPos = true;
    s.screenSize = QSize(2604, 1465);
    return s;
}

static QString imageOf(const QTemporaryDir &dir, const PinState &s)
{
    return dir.path() + QStringLiteral("/session/v1/images/") + s.id.toString(QUuid::WithoutBraces) + QStringLiteral(".png");
}

static QString indexOf(const QTemporaryDir &dir)
{
    return dir.path() + QStringLiteral("/session/v1/index.json");
}

static QByteArray bytesOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

static void overwrite(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(bytes);
}

// One saved session with these pins, written by a store that is gone again.
static void savedSession(const QTemporaryDir &dir, const QList<PinState> &pins, const QSet<QUuid> &hidden = {})
{
    SessionStore store(dir.path());
    store.save({pins, hidden});
    store.flush();
    QVERIFY2(store.lastError().isEmpty(), qPrintable(store.lastError()));
}

class TestSession : public QObject
{
    Q_OBJECT
private slots:
    void roundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        PinState a = pin(Qt::red);
        a.zoom = 1.21;
        a.opacity = 0.7;
        a.compact = true;
        a.compactAnchorPx = QPointF(12.5, 7);
        PinState b = pin(Qt::blue, 64, 64);
        {
            SessionStore store(dir.path());
            store.save({{a, b}, {a.id}});
            store.flush();
            QVERIFY2(store.lastError().isEmpty(), qPrintable(store.lastError()));
        }
        QVERIFY(QFile::exists(dir.path() + QStringLiteral("/session/v1/index.json")));
        QVERIFY(QFile::exists(dir.path() + QStringLiteral("/session/v1/images/") + a.id.toString(QUuid::WithoutBraces) + QStringLiteral(".png")));

        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QVERIFY(loaded.found);
        QCOMPARE(store.access(), SessionStore::Access::Ready);
        QCOMPARE(loaded.snapshot.pins.size(), 2);
        const PinState &ra = loaded.snapshot.pins.at(0);
        QCOMPARE(ra.id, a.id);
        QCOMPARE(ra.image.size(), a.image.size());
        QCOMPARE(ra.image.pixelColor(5, 5), QColor(Qt::red));
        QCOMPARE(ra.zoom, 1.21);
        QCOMPARE(ra.opacity, 0.7);
        QVERIFY(ra.compact);
        QCOMPARE(ra.compactAnchorPx, QPointF(12.5, 7));
        QCOMPARE(ra.screenName, QStringLiteral("DP-1"));
        QCOMPARE(ra.pos, QPoint(120, 80));
        QCOMPARE(ra.screenSize, QSize(2604, 1465));
        QVERIFY(qAbs(ra.baseSize.width() - 40 / 1.5) < 1e-9);
        QCOMPARE(loaded.snapshot.hidden, QSet<QUuid>{a.id});
        QCOMPARE(loaded.snapshot.pins.at(1).image.pixelColor(1, 1), QColor(Qt::blue));
    }

    void closedPinsLoseTheirImageFile()
    {
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::green), c = pin(Qt::blue);
        SessionStore store(dir.path());
        store.save({{a, b, c}, {a.id, c.id}});
        store.flush();
        const QString images = dir.path() + QStringLiteral("/session/v1/images");
        QCOMPARE(QDir(images).entryList(QDir::Files).size(), 3);
        // B is closed; A and C stay hidden.
        store.save({{a, c}, {a.id, c.id}});
        store.flush();
        QCOMPARE(QDir(images).entryList(QDir::Files).size(), 2);
        const SessionStore::LoadResult loaded = store.load();
        QCOMPARE(loaded.snapshot.pins.size(), 2);
        QCOMPARE(loaded.snapshot.hidden, (QSet<QUuid>{a.id, c.id}));
    }

    void anUnreadableImageIsKeptForTheNextStart()
    {
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::green), c = pin(Qt::blue);
        savedSession(dir, {a, b, c}, {a.id});
        const QByteArray good = bytesOf(imageOf(dir, a));
        overwrite(imageOf(dir, a), "not a png");
        QVERIFY(QFile::remove(imageOf(dir, c)));
        {
            SessionStore store(dir.path());
            const SessionStore::LoadResult loaded = store.load();
            QCOMPARE(loaded.snapshot.pins.size(), 1);
            QCOMPARE(loaded.snapshot.pins.first().id, b.id);
            QCOMPARE(loaded.warnings.size(), 2);
            // B is closed and everything saved again: A was never closed, so it stays.
            store.save({{}, {}});
            store.flush();
            QVERIFY(!QFile::exists(imageOf(dir, b)));
            QCOMPARE(bytesOf(imageOf(dir, a)), QByteArray("not a png"));
        }
        overwrite(imageOf(dir, a), good);  // e.g. the disk is readable again
        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QCOMPARE(loaded.snapshot.pins.size(), 1);  // C is gone for good and no longer listed
        QCOMPARE(loaded.snapshot.pins.first().id, a.id);
        QCOMPARE(loaded.snapshot.hidden, QSet<QUuid>{a.id});
        QVERIFY(loaded.warnings.isEmpty());
    }

    void aDamagedIndexProtectsWhatIsThere_data()
    {
        QTest::addColumn<QByteArray>("index");
        QTest::newRow("cut off") << QByteArray("{broken");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("no version") << QByteArray("{\"pins\":[]}");
        QTest::newRow("no pins") << QByteArray("{\"version\":1}");
        QTest::newRow("pins of another type") << QByteArray("{\"version\":1,\"pins\":{},\"hidden\":[]}");
        QTest::newRow("hidden of another type") << QByteArray("{\"version\":1,\"pins\":[],\"hidden\":7}");
        QTest::newRow("newer version") << QByteArray("{\"version\":99,\"future\":\"data\"}");
    }
    void aDamagedIndexProtectsWhatIsThere()
    {
        QFETCH(QByteArray, index);
        QTemporaryDir dir;
        const PinState a = pin(Qt::red);
        savedSession(dir, {a});
        const QByteArray image = bytesOf(imageOf(dir, a));
        overwrite(indexOf(dir), index);

        // Whether it was loaded at the start or restoring was switched on later.
        for (const bool loadFirst : {true, false}) {
            SessionStore store(dir.path());
            QSignalSpy problems(&store, &SessionStore::problemChanged);
            if (loadFirst)
                QVERIFY(store.load().snapshot.pins.isEmpty());
            store.save({{pin(Qt::blue)}, {}});
            store.flush();
            QCOMPARE(store.access(), SessionStore::Access::Protected);
            QCOMPARE(problems.size(), 1);
            QVERIFY(store.lastError().contains(dir.path()));
            QCOMPARE(bytesOf(indexOf(dir)), index);
            QCOMPARE(bytesOf(imageOf(dir, a)), image);
            QCOMPARE(QDir(dir.path() + QStringLiteral("/session/v1/images")).entryList(QDir::Files).size(), 1);
        }

        // Clearing is the user's decision; after that saving works again.
        SessionStore store(dir.path());
        store.load();
        QVERIFY(store.clear());
        QVERIFY(!QFile::exists(imageOf(dir, a)));
        QVERIFY(store.lastError().isEmpty());
        store.save({{a}, {}});
        store.flush();
        QCOMPARE(store.access(), SessionStore::Access::Ready);
        QVERIFY(QFile::exists(imageOf(dir, a)));
    }

    void aLostIndexDoesNotCostTheImages()
    {
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::blue);
        savedSession(dir, {a});
        QVERIFY(QFile::remove(indexOf(dir)));
        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QVERIFY(!loaded.found);
        QCOMPARE(loaded.warnings.size(), 1);
        store.save({{b}, {}});
        store.save({{}, {}});
        store.flush();
        QVERIFY(QFile::exists(imageOf(dir, a)));
        QVERIFY(!QFile::exists(imageOf(dir, b)));  // its own images are cleaned up as before
    }

    void switchingRestoreOnLaterKeepsTheOldSession()
    {
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::blue);
        savedSession(dir, {a}, {a.id});
        {
            SessionStore store(dir.path());  // no load(): restoring was off at the start
            store.save({{b}, {}});
            store.flush();
        }
        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QCOMPARE(loaded.snapshot.pins.size(), 2);
        QCOMPARE(loaded.snapshot.hidden, QSet<QUuid>{a.id});
    }

    void onlyOneStoreWritesAtATime()
    {
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::blue);
        auto first = std::make_unique<SessionStore>(dir.path());
        first->save({{a}, {}});
        first->flush();
        SessionStore second(dir.path());
        QVERIFY(second.load().snapshot.pins.isEmpty());
        QCOMPARE(second.access(), SessionStore::Access::Busy);
        QVERIFY(!second.lastError().isEmpty());
        const QByteArray index = bytesOf(indexOf(dir));
        second.save({{b}, {}});
        second.flush();
        QString why;
        QVERIFY(!second.clear(&why));
        QVERIFY(!why.isEmpty());
        QCOMPARE(bytesOf(indexOf(dir)), index);
        QVERIFY(QFile::exists(imageOf(dir, a)));
        QVERIFY(!QFile::exists(imageOf(dir, b)));

        // The first one ends: the second joins its pins to what is there.
        first.reset();
        second.save({{b}, {}});
        second.flush();
        QCOMPARE(second.access(), SessionStore::Access::Ready);
        QVERIFY(second.lastError().isEmpty());
        QCOMPARE(QJsonDocument::fromJson(bytesOf(indexOf(dir))).object().value(QStringLiteral("pins")).toArray().size(), 2);
        QVERIFY(QFile::exists(imageOf(dir, a)));
        QVERIFY(QFile::exists(imageOf(dir, b)));
    }

    void aRemovedImageIsWrittenAgain()
    {
        QTemporaryDir dir;
        const PinState a = pin(Qt::red);
        SessionStore store(dir.path());
        store.save({{a}, {}});
        store.flush();
        QVERIFY(QFile::remove(imageOf(dir, a)));
        store.save({{a}, {}});
        store.flush();
        QCOMPARE(QImage(imageOf(dir, a)).size(), a.image.size());
    }

    void aFolderThatCannotBeWrittenIsReported()
    {
#ifdef Q_OS_UNIX
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::blue);
        SessionStore store(dir.path());
        store.save({{a}, {}});
        store.flush();
        QSignalSpy problems(&store, &SessionStore::problemChanged);
        // A folder in the way of an image file: this one pin cannot be stored.
        QVERIFY(QDir().mkpath(imageOf(dir, b) + QStringLiteral("/x")));
        store.save({{a, b}, {}});
        store.flush();
        QTRY_COMPARE(problems.size(), 1);
        QVERIFY(!store.lastError().isEmpty());
        const SessionStore::LoadResult loaded = store.load();
        QCOMPARE(loaded.snapshot.pins.size(), 1);
        QCOMPARE(loaded.snapshot.pins.first().id, a.id);
#endif
    }

    void filesArePrivate()
    {
#ifdef Q_OS_UNIX
        QTemporaryDir dir;
        const PinState a = pin(Qt::red);
        savedSession(dir, {a});
        const auto others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ReadOther | QFileDevice::WriteOther;
        QVERIFY(!(QFile::permissions(imageOf(dir, a)) & others));
        QVERIFY(!(QFile::permissions(indexOf(dir)) & others));
        QVERIFY(!(QFile::permissions(dir.path() + QStringLiteral("/session/v1/images")) & others));
#endif
    }

    void clearRemovesOnlyTheSession()
    {
        QTemporaryDir dir;
        // A file the user exported next to the session must survive.
        QFile exported(dir.path() + QStringLiteral("/my-export.png"));
        QVERIFY(exported.open(QIODevice::WriteOnly));
        exported.write("keep");
        exported.close();

        SessionStore store(dir.path());
        store.save({{pin(Qt::red), pin(Qt::blue)}, {}});
        store.flush();
        QVERIFY(store.clear());
        QVERIFY(!QFile::exists(dir.path() + QStringLiteral("/session/v1/index.json")));
        QVERIFY(!QDir(dir.path() + QStringLiteral("/session")).exists());
        QVERIFY(QFile::exists(exported.fileName()));
        QVERIFY(!store.load().found);
    }

    void missingSessionIsNotAnError()
    {
        QTemporaryDir dir;
        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QVERIFY(!loaded.found);
        QVERIFY(loaded.warnings.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestSession)
#include "test_session.moc"
