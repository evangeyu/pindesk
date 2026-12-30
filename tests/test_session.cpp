// SPDX-FileCopyrightText: 2026 EvangeYu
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

static QSet<QUuid> idsOf(const QList<PinState> &pins)
{
    QSet<QUuid> ids;
    for (const PinState &s : pins)
        ids.insert(s.id);
    return ids;
}

// Changes what a folder allows, for as long as this object lives. Root is not stopped by that.
class Mode
{
public:
    Mode(const QString &path, QFileDevice::Permissions mode) : m_path(path) { QFile::setPermissions(path, mode); }
    ~Mode() { QFile::setPermissions(m_path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); }
    Q_DISABLE_COPY_MOVE(Mode)
    static bool works()
    {
        QTemporaryDir dir;
        const Mode closed(dir.path(), {});
        return !QFile(dir.path() + QStringLiteral("/x")).open(QIODevice::WriteOnly);
    }

private:
    QString m_path;
};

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
        QCOMPARE(store.clear(), SessionStore::Cleared::All);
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
        QCOMPARE(second.clear(&why), SessionStore::Cleared::Nothing);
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

    void clearSaysSoWhenItCannotLook()
    {
        if (!Mode::works())
            QSKIP("folder permissions do not apply here");
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::blue);
        savedSession(dir, {a});
        const QString images = dir.path() + QStringLiteral("/session/v1/images");
        SessionStore store(dir.path());
        QCOMPARE(store.load().snapshot.pins.size(), 1);
        for (const QFileDevice::Permissions mode : {QFileDevice::Permissions(QFileDevice::WriteOwner | QFileDevice::ExeOwner), QFileDevice::Permissions()}) {
            const Mode closed(images, mode);
            QString why;
            QCOMPARE(store.clear(&why), SessionStore::Cleared::Nothing);
            QVERIFY2(why.contains(images), qPrintable(why));
        }
        QVERIFY(QFile::exists(imageOf(dir, a)));
        QVERIFY(QFile::exists(indexOf(dir)));
        // Refused means unchanged: saving goes on, and the next attempt can succeed.
        store.save({{a, b}, {}});
        store.flush();
        QVERIFY(QFile::exists(imageOf(dir, b)));
        QCOMPARE(store.clear(), SessionStore::Cleared::All);
        QVERIFY(!QDir(dir.path() + QStringLiteral("/session")).exists());
    }

    void clearNamesWhatIsLeft()
    {
        if (!Mode::works())
            QSKIP("folder permissions do not apply here");
        QTemporaryDir dir;
        const PinState a = pin(Qt::red);
        savedSession(dir, {a});
        const QString session = dir.path() + QStringLiteral("/session/v1");
        const auto readOnly = QFileDevice::ReadOwner | QFileDevice::ExeOwner;
        SessionStore store(dir.path());
        QString why;
        {
            const Mode images(session + QStringLiteral("/images"), readOnly);
            {
                const Mode index(session, readOnly);
                QCOMPARE(store.clear(&why), SessionStore::Cleared::Nothing);  // not one file could go
                QVERIFY(QFile::exists(indexOf(dir)));
            }
            QCOMPARE(store.clear(&why), SessionStore::Cleared::Partly);
            QVERIFY2(why.contains(imageOf(dir, a)), qPrintable(why));
            QVERIFY(store.lastError().contains(imageOf(dir, a)));
            QVERIFY(!QFile::exists(indexOf(dir)));
        }
        QCOMPARE(store.clear(), SessionStore::Cleared::All);
        QVERIFY(!QFile::exists(imageOf(dir, a)));
        QVERIFY(store.lastError().isEmpty());
    }

    void aFolderThatCannotBeEnteredCostsNothing_data()
    {
        QTest::addColumn<QString>("folder");
        QTest::addColumn<bool>("readable");  // the index itself
        QTest::newRow("images") << QStringLiteral("/session/v1/images") << true;
        QTest::newRow("session") << QStringLiteral("/session/v1") << false;
    }
    void aFolderThatCannotBeEnteredCostsNothing()
    {
        if (!Mode::works())
            QSKIP("folder permissions do not apply here");
        QFETCH(QString, folder);
        QFETCH(bool, readable);
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::green), c = pin(Qt::blue);
        savedSession(dir, {a, b}, {a.id});
        {
            const Mode closed(dir.path() + folder, {});
            SessionStore store(dir.path());
            const SessionStore::LoadResult loaded = store.load();
            QVERIFY(loaded.found);
            QVERIFY(loaded.snapshot.pins.isEmpty());
            QCOMPARE(store.access(), readable ? SessionStore::Access::Ready : SessionStore::Access::Protected);
            QCOMPARE(loaded.warnings.size(), readable ? 2 : 0);
            QCOMPARE(store.lastError().isEmpty(), readable);
            store.save({{c}, {}});
            store.flush();
        }
        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QCOMPARE(idsOf(loaded.snapshot.pins), readable ? (QSet<QUuid>{a.id, b.id, c.id}) : (QSet<QUuid>{a.id, b.id}));
        QCOMPARE(loaded.snapshot.hidden, QSet<QUuid>{a.id});
        QVERIFY(loaded.warnings.isEmpty());
    }

    void entriesWithoutAnImageAreNotCarriedAlong()
    {
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::green), c = pin(Qt::blue);
        savedSession(dir, {a, b});
        QVERIFY(QFile::remove(imageOf(dir, b)));
        {
            SessionStore store(dir.path());  // no load(): restoring was off at the start
            store.save({{c}, {}});
            store.flush();
        }
        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QCOMPARE(idsOf(loaded.snapshot.pins), (QSet<QUuid>{a.id, c.id}));
        QVERIFY(loaded.warnings.isEmpty());
    }

    void aBadFieldGetsItsDefaultAndIsReported()
    {
        QTemporaryDir dir;
        PinState a = pin(Qt::red);
        a.zoom = 2;
        a.opacity = 0.5;
        const PinState b = pin(Qt::blue);
        savedSession(dir, {a, b});
        QJsonObject root = QJsonDocument::fromJson(bytesOf(indexOf(dir))).object();
        QJsonArray pins = root.value(QStringLiteral("pins")).toArray();
        QJsonObject first = pins.at(0).toObject();
        first.insert(QStringLiteral("zoom"), QStringLiteral("big"));
        first.insert(QStringLiteral("compact"), QStringLiteral("yes"));
        first.insert(QStringLiteral("x"), QJsonArray{1});
        first.insert(QStringLiteral("baseWidth"), -5);
        first.insert(QStringLiteral("baseHeight"), 0);  // nothing that could be shown
        first.remove(QStringLiteral("anchorX"));  // only missing: nothing to report
        pins.replace(0, first);
        root.insert(QStringLiteral("pins"), pins);
        overwrite(indexOf(dir), QJsonDocument(root).toJson());

        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QCOMPARE(loaded.snapshot.pins.size(), 2);
        const PinState &s = loaded.snapshot.pins.first();
        QCOMPARE(s.zoom, 1.0);
        QVERIFY(!s.compact);
        QCOMPARE(s.pos, QPoint(0, 80));
        QCOMPARE(s.baseSize, QSizeF(40, 30));
        QCOMPARE(s.opacity, 0.5);  // the good ones stay
        QCOMPARE(loaded.warnings.size(), 1);
        for (const char *name : {"zoom", "compact", "x", "baseWidth", "baseHeight"})
            QVERIFY2(loaded.warnings.first().contains(QLatin1String(name)), qPrintable(loaded.warnings.first()));
        QVERIFY(!loaded.warnings.first().contains(QLatin1String("anchorX")));
    }

    void cropAndOrientationComeBack()
    {
        QTemporaryDir dir;
        PinState a = pin(Qt::red);
        a.image.setPixelColor(5, 10, Qt::blue);
        a.crop = QRect(5, 10, 20, 12);
        a.orientation = {270, true};
        a.boxes = {{QRect(6, 11, 10, 9), 2}, {QRect(0, 0, 40, 30), 3}};
        const PinState b = pin(Qt::blue);
        savedSession(dir, {a, b});
        // The file on the disk is the whole image, so everything can be restored later.
        QCOMPARE(QImage(imageOf(dir, a)).size(), QSize(40, 30));
        // A pin nobody has touched has the same record as before.
        const QJsonArray records = QJsonDocument::fromJson(bytesOf(indexOf(dir))).object().value(QStringLiteral("pins")).toArray();
        for (const char *name : {"cropX", "cropY", "cropWidth", "cropHeight", "rotation", "mirrored", "boxes"}) {
            QVERIFY2(records.at(0).toObject().contains(QLatin1String(name)), name);
            QVERIFY2(!records.at(1).toObject().contains(QLatin1String(name)), name);
        }

        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QVERIFY(loaded.warnings.isEmpty());
        const PinState &s = loaded.snapshot.pins.at(0);
        QCOMPARE(s.crop, a.crop);
        QVERIFY(s.orientation == a.orientation);
        QCOMPARE(s.boxes, a.boxes);
        QCOMPARE(s.image.size(), QSize(40, 30));
        QCOMPARE(s.picture(), a.picture());
        QCOMPARE(s.fullSize(), a.fullSize());
        QVERIFY(!loaded.snapshot.pins.at(1).isRearranged());
    }

    void aSessionOfAnOlderVersionIsRead()
    {
        // As version 0.3.0 wrote it.
        QTemporaryDir dir;
        const PinState a = pin(Qt::red);
        savedSession(dir, {a});
        const QByteArray id = a.id.toString(QUuid::WithoutBraces).toLatin1();
        overwrite(indexOf(dir), R"({"app": "pindesk", "version": 1, "hidden": [], "pins": [{"id": ")" + id + R"(", "image": "images/)" + id
                      + R"(.png", "anchorX": 3, "anchorY": 4, "baseHeight": 20, "baseWidth": 26.5, "compact": true, "hasPos": true,
                      "nx": 0.1, "ny": 0.1, "opacity": 0.85, "order": 0, "screen": "DP-1", "screenHeight": 1465, "screenWidth": 2604,
                      "x": 11, "y": 12, "zoom": 1.1}]})");
        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QVERIFY2(loaded.warnings.isEmpty(), qPrintable(loaded.warnings.join(QLatin1Char('\n'))));
        QCOMPARE(loaded.snapshot.pins.size(), 1);
        const PinState &s = loaded.snapshot.pins.first();
        QVERIFY(!s.isRearranged());
        QCOMPARE(s.baseSize, QSizeF(26.5, 20));
        QCOMPARE(s.compactAnchorPx, QPointF(3, 4));
        QCOMPARE(s.pos, QPoint(11, 12));
    }

    void aBadCropShowsTheWholeImage_data()
    {
        QTest::addColumn<QJsonObject>("fields");
        QTest::addColumn<QString>("bad");
        const auto crop = [](const QJsonValue &x, const QJsonValue &y, const QJsonValue &w, const QJsonValue &h) {
            return QJsonObject{{QStringLiteral("cropX"), x}, {QStringLiteral("cropY"), y}, {QStringLiteral("cropWidth"), w}, {QStringLiteral("cropHeight"), h}};
        };
        const QString name = QStringLiteral("crop");
        QTest::newRow("too wide") << crop(30, 0, 11, 5) << name;
        QTest::newRow("too high") << crop(0, 29, 5, 2) << name;
        QTest::newRow("negative") << crop(-1, 0, 5, 5) << name;
        QTest::newRow("empty") << crop(3, 3, 0, 5) << name;
        QTest::newRow("huge") << crop(5, 5, 2147483647, 2147483647) << name;
        QTest::newRow("beyond an integer") << crop(1e300, 0, 5, 5) << name;
        QTest::newRow("a fraction") << crop(1.5, 0, 5, 5) << name;
        QTest::newRow("not a number") << crop(QStringLiteral("1"), 0, 5, 5) << name;
        QTest::newRow("incomplete") << QJsonObject{{QStringLiteral("cropX"), 1}} << name;
        QTest::newRow("angle") << QJsonObject{{QStringLiteral("rotation"), 45}} << QStringLiteral("rotation");
        QTest::newRow("negative angle") << QJsonObject{{QStringLiteral("rotation"), -90}} << QStringLiteral("rotation");
        QTest::newRow("angle in words") << QJsonObject{{QStringLiteral("rotation"), QStringLiteral("90")}} << QStringLiteral("rotation");
        QTest::newRow("mirrored") << QJsonObject{{QStringLiteral("mirrored"), 1}} << QStringLiteral("mirrored");
        QTest::newRow("all of it") << crop(0, 0, 40, 30) << QString();
    }

    void aBadCropShowsTheWholeImage()
    {
        QFETCH(QJsonObject, fields);
        QFETCH(QString, bad);
        QTemporaryDir dir;
        savedSession(dir, {pin(Qt::red)});
        QJsonObject root = QJsonDocument::fromJson(bytesOf(indexOf(dir))).object();
        QJsonObject record = root.value(QStringLiteral("pins")).toArray().at(0).toObject();
        for (auto it = fields.constBegin(); it != fields.constEnd(); ++it)
            record.insert(it.key(), it.value());
        root.insert(QStringLiteral("pins"), QJsonArray{record});
        overwrite(indexOf(dir), QJsonDocument(root).toJson());

        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QCOMPARE(loaded.snapshot.pins.size(), 1);
        QVERIFY(!loaded.snapshot.pins.first().isRearranged());
        QCOMPARE(loaded.warnings.size(), bad.isEmpty() ? 0 : 1);
        if (!bad.isEmpty())
            QVERIFY2(loaded.warnings.first().contains(bad), qPrintable(loaded.warnings.first()));
    }

    void aBadBoxIsLeftOutAndTheOthersStay_data()
    {
        QTest::addColumn<QJsonValue>("boxes");
        QTest::addColumn<int>("left");
        const QJsonArray good{1, 2, 20, 15, 3};
        QTest::newRow("too wide") << QJsonValue(QJsonArray{good, QJsonArray{30, 0, 11, 5, 1}}) << 1;
        QTest::newRow("negative") << QJsonValue(QJsonArray{QJsonArray{-1, 0, 5, 5, 1}, good}) << 1;
        QTest::newRow("empty") << QJsonValue(QJsonArray{good, QJsonArray{3, 3, 0, 5, 1}}) << 1;
        QTest::newRow("huge") << QJsonValue(QJsonArray{good, QJsonArray{5, 5, 2147483647, 2147483647, 1}}) << 1;
        QTest::newRow("a fraction") << QJsonValue(QJsonArray{good, QJsonArray{1.5, 0, 5, 5, 1}}) << 1;
        QTest::newRow("no line") << QJsonValue(QJsonArray{good, QJsonArray{1, 0, 5, 5, 0}}) << 1;
        QTest::newRow("a huge line") << QJsonValue(QJsonArray{good, QJsonArray{1, 0, 5, 5, 2147483647}}) << 1;
        QTest::newRow("incomplete") << QJsonValue(QJsonArray{good, QJsonArray{1, 0, 5, 5}}) << 1;
        QTest::newRow("too much") << QJsonValue(QJsonArray{good, QJsonArray{1, 0, 5, 5, 1, 1}}) << 1;
        QTest::newRow("not a box") << QJsonValue(QJsonArray{good, QStringLiteral("box")}) << 1;
        QTest::newRow("not a list") << QJsonValue(7) << 0;
    }

    void aBadBoxIsLeftOutAndTheOthersStay()
    {
        QFETCH(QJsonValue, boxes);
        QFETCH(int, left);
        QTemporaryDir dir;
        savedSession(dir, {pin(Qt::red)});
        QJsonObject root = QJsonDocument::fromJson(bytesOf(indexOf(dir))).object();
        QJsonObject record = root.value(QStringLiteral("pins")).toArray().at(0).toObject();
        record.insert(QStringLiteral("boxes"), boxes);
        root.insert(QStringLiteral("pins"), QJsonArray{record});
        overwrite(indexOf(dir), QJsonDocument(root).toJson());

        SessionStore store(dir.path());
        const SessionStore::LoadResult loaded = store.load();
        QCOMPARE(loaded.snapshot.pins.size(), 1);
        QCOMPARE(loaded.snapshot.pins.first().boxes, left ? (QList<Box>{{QRect(1, 2, 20, 15), 3}}) : QList<Box>());
        QCOMPARE(loaded.warnings.size(), 1);
        QVERIFY2(loaded.warnings.first().contains(QLatin1String("boxes")), qPrintable(loaded.warnings.first()));
    }

    void clearLeavesFilesWithSimilarNames()
    {
        QTemporaryDir dir;
        const PinState a = pin(Qt::red);
        savedSession(dir, {a});
        const QString stem = imageOf(dir, a).chopped(4);
        QStringList others;
        for (const char *ending : {"-copy.png", " (1).png", ".backup.png", ".jpg"})
            others.append(stem + QLatin1String(ending));
        if (!QFile::exists(stem + QStringLiteral(".PNG")))  // elsewhere this is the pin's own file
            others.append(stem + QStringLiteral(".PNG"));
        const QFileInfo own(imageOf(dir, a));
        others.append(own.path() + QLatin1Char('/') + own.completeBaseName().toUpper().prepend(QLatin1Char('X')) + QStringLiteral(".png"));
        others.append(own.path() + QStringLiteral("/{") + own.completeBaseName() + QStringLiteral("}.png"));
        for (const QString &other : std::as_const(others))
            QVERIFY(QFile::copy(imageOf(dir, a), other));
        SessionStore store(dir.path());
        QVERIFY(store.lock());
        QCOMPARE(store.clear(), SessionStore::Cleared::All);
        QVERIFY(!QFile::exists(imageOf(dir, a)));
        for (const QString &other : std::as_const(others))
            QVERIFY2(QFile::exists(other), qPrintable(other));
    }

    void savedPinsFollowsTheIndex()
    {
        QTemporaryDir dir;
        const PinState a = pin(Qt::red), b = pin(Qt::green);
        savedSession(dir, {a, b});
        SessionStore store(dir.path());
        store.load();
        QCOMPARE(store.savedPins(), 2);
        store.save({{a}, {}});
        store.flush();
        QCOMPARE(store.savedPins(), 1);
        store.save({});
        store.flush();
        QCOMPARE(store.savedPins(), 0);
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
        QCOMPARE(store.clear(), SessionStore::Cleared::All);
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
