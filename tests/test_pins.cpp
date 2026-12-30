// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/pin_manager.h"

#include <QSignalSpy>
#include <QTest>

using namespace pd;

static PinState pin(int w = 40, int h = 30)
{
    PinState s;
    s.image = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
    s.image.fill(Qt::red);
    s.baseSize = QSizeF(w, h);
    return s;
}

class TestPins : public QObject
{
    Q_OBJECT
private slots:
    void addCloseAndOrder()
    {
        PinManager pins;
        QSignalSpy added(&pins, &PinManager::added);
        QSignalSpy removed(&pins, &PinManager::removed);
        const QUuid a = pins.add(pin());
        const QUuid b = pins.add(pin());
        const QUuid c = pins.add(pin());
        QCOMPARE(pins.ids(), (QList<QUuid>{a, b, c}));
        QCOMPARE(added.size(), 3);
        QVERIFY(pins.close(b));
        QVERIFY(!pins.close(b));
        QCOMPARE(pins.ids(), (QList<QUuid>{a, c}));
        QCOMPARE(removed.size(), 1);
        QVERIFY(pins.find(b) == nullptr);
    }

    void modifyKeepsTheImageAndTheId()
    {
        PinManager pins;
        const QUuid a = pins.add(pin());
        QSignalSpy changed(&pins, &PinManager::changed);
        QVERIFY(pins.modify(a, [](PinState &s) {
            s.zoom = 2.0;
            s.id = QUuid::createUuid();
        }));
        QCOMPARE(changed.size(), 1);
        QCOMPARE(pins.find(a)->zoom, 2.0);
        QCOMPARE(pins.find(a)->id, a);
        QCOMPARE(pins.find(a)->image.size(), QSize(40, 30));  // zooming is a view property
        QVERIFY(!pins.modify(QUuid::createUuid(), [](PinState &) {}));
    }

    void thePictureIsWhatIsLeftAndTurned()
    {
        PinManager pins;
        PinState s = pin(80, 60);
        s.baseSize = QSizeF(40, 30);
        s.zoom = 2.0;
        s.image.setPixelColor(10, 20, Qt::blue);
        const QUuid a = pins.add(s);
        QCOMPARE(pins.find(a)->picture().cacheKey(), pins.find(a)->image.cacheKey());
        QVERIFY(!pins.find(a)->isRearranged());

        QSignalSpy changed(&pins, &PinManager::changed);
        QSignalSpy picture(&pins, &PinManager::pictureChanged);
        pins.modify(a, [](PinState &st) {
            st.crop = QRect(10, 20, 40, 10);
            st.orientation = {90, false};
        });
        QCOMPARE(changed.size(), 1);
        QCOMPARE(picture.size(), 1);
        const PinState *now = pins.find(a);
        QCOMPARE(now->image.size(), QSize(80, 60));
        QCOMPARE(now->pictureSize(), QSize(10, 40));
        QCOMPARE(now->picture().size(), QSize(10, 40));
        QCOMPARE(now->picture().pixelColor(9, 0), QColor(Qt::blue));  // the first pixel is on the right now
        QCOMPARE(now->fullSize(), QSizeF(10, 40));                    // 20 x 5 units, turned, at zoom 2
        QCOMPARE(now->sizeAt(1.0), QSizeF(5, 20));

        // Made once, not for every view of it.
        const qint64 key = now->picture().cacheKey();
        pins.modify(a, [](PinState &st) { st.zoom = 1.0; });
        QCOMPARE(pins.find(a)->picture().cacheKey(), key);
        QCOMPARE(picture.size(), 1);
        pins.modify(a, [](PinState &st) { st.crop = {}; st.orientation = {}; });
        QCOMPARE(picture.size(), 2);
        QCOMPARE(pins.find(a)->picture().cacheKey(), pins.find(a)->image.cacheKey());
    }

    void boxesAreDrawnOnThePictureAndNotOnTheImage()
    {
        const QColor line(0xff, 0x3b, 0x30);
        PinState s = pin(80, 60);
        const QImage image = s.image;
        const Box box{QRect(20, 10, 30, 25), 3};
        const QRect inside = box.rect.adjusted(3, 3, -3, -3);
        for (const QRect &crop : {QRect(), QRect(30, 5, 40, 40)}) {  // the second one cuts through the box
            for (int rotation : {0, 90, 180, 270}) {
                for (bool mirrored : {false, true}) {
                    s.crop = crop;
                    s.orientation = {rotation, mirrored};
                    s.boxes = {};
                    const QImage without = s.picture();
                    s.boxes = {box};
                    const QImage with = s.picture();
                    QCOMPARE(with.size(), without.size());
                    int drawn = 0;
                    for (int y = 0; y < with.height(); ++y) {
                        for (int x = 0; x < with.width(); ++x) {
                            const QPointF at = pictureToImage(QPointF(x + 0.5, y + 0.5), s.part(), s.orientation);
                            const QPoint px(int(at.x()), int(at.y()));
                            const bool on = box.rect.contains(px) && !inside.contains(px);
                            drawn += on;
                            QCOMPARE(with.pixelColor(x, y), on ? line : without.pixelColor(x, y));
                        }
                    }
                    QVERIFY(drawn > 100);
                }
            }
        }
        QCOMPARE(s.image, image);
    }

    void aChangeOfTheBoxesIsAChangeOfThePicture()
    {
        PinManager pins;
        const QUuid a = pins.add(pin(80, 60));
        QSignalSpy picture(&pins, &PinManager::pictureChanged);
        pins.modify(a, [](PinState &st) { st.boxes = {{QRect(5, 5, 20, 20), 2}}; });
        QCOMPARE(picture.size(), 1);
        const qint64 key = pins.find(a)->picture().cacheKey();
        QVERIFY(key != pins.find(a)->image.cacheKey());
        pins.modify(a, [](PinState &st) { st.zoom = 2.0; });
        QCOMPARE(picture.size(), 1);
        QCOMPARE(pins.find(a)->picture().cacheKey(), key);  // made once
        pins.close(a);
        QVERIFY(pins.restoreLastClosed());
        QCOMPARE(pins.find(a)->boxes, (QList<Box>{{QRect(5, 5, 20, 20), 2}}));
        pins.modify(a, [](PinState &st) { st.boxes = {}; });
        QCOMPARE(pins.find(a)->picture().cacheKey(), pins.find(a)->image.cacheKey());
    }

    void closedPinsKeepTheirCropAndNoSecondCopy()
    {
        PinManager pins;
        const QUuid a = pins.add(pin(80, 60));
        pins.modify(a, [](PinState &st) { st.crop = QRect(0, 0, 70, 60); st.orientation = {180, true}; });
        QCOMPARE(pins.find(a)->picture().size(), QSize(70, 60));
        pins.close(a);
        QCOMPARE(pins.closedBytes(), qint64(80 * 60 * 4));
        QVERIFY(pins.restoreLastClosed());
        QCOMPARE(pins.find(a)->crop, QRect(0, 0, 70, 60));
        QVERIFY(pins.find(a)->orientation == (Orientation{180, true}));
        QCOMPARE(pins.find(a)->image.size(), QSize(80, 60));
    }

    void hideAllRemembersWhatItHid()
    {
        PinManager pins;
        const QUuid a = pins.add(pin());
        const QUuid b = pins.add(pin());
        QVERIFY(pins.toggleAllHidden());
        QVERIFY(pins.isUserHidden(a) && pins.isUserHidden(b));
        // A pin created while the others are hidden is visible at once and not part of that group.
        const QUuid c = pins.add(pin());
        QVERIFY(!pins.isUserHidden(c));
        // One of the hidden pins goes away meanwhile.
        pins.close(a);
        // The next toggle restores what is left of the group; nothing new gets hidden.
        QVERIFY(!pins.toggleAllHidden());
        QVERIFY(!pins.isUserHidden(b) && !pins.isUserHidden(c));
        QVERIFY(!pins.anyUserHidden());
    }

    void toggleWithoutPinsDoesNothing()
    {
        PinManager pins;
        QVERIFY(!pins.toggleAllHidden());
        QVERIFY(!pins.anyUserHidden());
    }

    void undoCloseBringsBackImageAndView()
    {
        PinManager pins;
        PinState s = pin(64, 48);
        s.zoom = 1.5;
        s.pos = QPoint(300, 200);
        s.hasPos = true;
        s.screenName = QStringLiteral("DP-1");
        const QUuid a = pins.add(s);
        pins.close(a);
        QCOMPARE(pins.closedCount(), 1);
        QUuid restored;
        QVERIFY(pins.restoreLastClosed(&restored));
        QCOMPARE(restored, a);
        const PinState *back = pins.find(restored);
        QVERIFY(back);
        QCOMPARE(back->zoom, 1.5);
        QCOMPARE(back->pos, QPoint(300, 200));
        QCOMPARE(back->image.size(), QSize(64, 48));
        QCOMPARE(pins.closedCount(), 0);
        QVERIFY(!pins.restoreLastClosed());
    }

    void recentlyClosedIsLimitedByCountAndMemory()
    {
        PinManager pins;
        QList<QUuid> ids;
        for (int i = 0; i < 7; ++i)
            ids.append(pins.add(pin()));
        for (const QUuid &id : std::as_const(ids))
            pins.close(id);
        QCOMPARE(pins.closedCount(), PinManager::kMaxClosed);
        // The newest closed pin comes back first.
        QUuid restored;
        QVERIFY(pins.restoreLastClosed(&restored));
        QCOMPARE(restored, ids.last());

        // 3 x 24 MiB exceeds the 64 MiB limit: only the newest two are kept.
        PinManager big;
        QList<QUuid> bigIds;
        for (int i = 0; i < 3; ++i)
            bigIds.append(big.add(pin(3072, 2048)));  // 3072*2048*4 = 24 MiB
        for (const QUuid &id : std::as_const(bigIds))
            big.close(id);
        QCOMPARE(big.closedCount(), 2);
        QVERIFY(big.closedBytes() <= PinManager::kMaxClosedBytes);

        // Closing without the recycle step leaves nothing behind.
        PinManager quiet;
        quiet.close(quiet.add(pin()), false);
        QCOMPARE(quiet.closedCount(), 0);
    }
};

QTEST_APPLESS_MAIN(TestPins)
#include "test_pins.moc"
