// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "storage/session_store.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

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
        QVERIFY(!loaded.readOnly);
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

    void damagedEntriesAreSkippedOneByOne()
    {
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::green);
        SessionStore store(dir.path());
        store.save({{a, b}, {}});
        store.flush();
        // Destroy one image file.
        QFile broken(dir.path() + QStringLiteral("/session/v1/images/") + a.id.toString(QUuid::WithoutBraces) + QStringLiteral(".png"));
        QVERIFY(broken.open(QIODevice::WriteOnly | QIODevice::Truncate));
        broken.write("not a png");
        broken.close();
        SessionStore reader(dir.path());
        const SessionStore::LoadResult loaded = reader.load();
        QCOMPARE(loaded.snapshot.pins.size(), 1);
        QCOMPARE(loaded.snapshot.pins.first().id, b.id);
        QCOMPARE(loaded.warnings.size(), 1);
    }

    void newerVersionIsLeftAlone()
    {
        QTemporaryDir dir;
        const QString path = dir.path() + QStringLiteral("/session/v1");
        QVERIFY(QDir().mkpath(path));
        QJsonObject root;
        root.insert(QStringLiteral("version"), 99);
        root.insert(QStringLiteral("future"), QStringLiteral("data"));
        QFile index(path + QStringLiteral("/index.json"));
        QVERIFY(index.open(QIODevice::WriteOnly));
        index.write(QJsonDocument(root).toJson());
        index.close();

        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QVERIFY(loaded.found);
        QVERIFY(loaded.readOnly);
        QVERIFY(loaded.snapshot.pins.isEmpty());
        // Saving must not overwrite data this version does not understand.
        store.save({{pin(Qt::red)}, {}});
        store.flush();
        QVERIFY(index.open(QIODevice::ReadOnly));
        QCOMPARE(QJsonDocument::fromJson(index.readAll()).object().value(QStringLiteral("version")).toInt(), 99);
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
        store.clear();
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
