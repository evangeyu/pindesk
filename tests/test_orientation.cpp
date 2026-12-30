// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Cropping, mirroring and turning: every pixel ends up where it belongs, and no other.
#include "core/orientation.h"

#include <QTest>

#include <functional>

using namespace pd;

// Every pixel has a colour of its own.
static QImage numbered(int w, int h)
{
    QImage image(w, h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x)
            image.setPixelColor(x, y, QColor(10 + x, 20 + y, 200));
    }
    return image;
}

using Source = std::function<QPoint(int x, int y)>;  // where a pixel of the result comes from

static bool matches(const QImage &result, const QImage &from, const QSize &size, const Source &source)
{
    if (result.size() != size)
        return false;
    for (int y = 0; y < size.height(); ++y) {
        for (int x = 0; x < size.width(); ++x) {
            if (result.pixel(x, y) != from.pixel(source(x, y)))
                return false;
        }
    }
    return true;
}

static QList<Orientation> allOrientations()
{
    QList<Orientation> all;
    for (int rotation : {0, 90, 180, 270}) {
        for (bool mirrored : {false, true})
            all.append({rotation, mirrored});
    }
    return all;
}

class TestOrientation : public QObject
{
    Q_OBJECT
private slots:
    void eachStepDoesWhatItSaysToWhatIsSeen()
    {
        const QImage image = numbered(7, 4);
        for (const Orientation &now : allOrientations()) {
            const QImage seen = arranged(image, image.rect(), now);
            const int w = seen.width();
            const int h = seen.height();
            QVERIFY(matches(arranged(image, image.rect(), turnedClockwise(now)), seen, QSize(h, w),
                            [h](int x, int y) { return QPoint(y, h - 1 - x); }));
            QVERIFY(matches(arranged(image, image.rect(), flippedHorizontally(now)), seen, QSize(w, h),
                            [w](int x, int y) { return QPoint(w - 1 - x, y); }));
            QVERIFY(matches(arranged(image, image.rect(), flippedVertically(now)), seen, QSize(w, h),
                            [h](int x, int y) { return QPoint(x, h - 1 - y); }));
        }
    }

    void theEightOrientationsAreAllDifferent()
    {
        const QImage image = numbered(5, 5);
        const QList<Orientation> all = allOrientations();
        for (int i = 0; i < all.size(); ++i) {
            for (int j = 0; j < i; ++j)
                QVERIFY(arranged(image, image.rect(), all.at(i)) != arranged(image, image.rect(), all.at(j)));
        }
    }

    void stepsLeadBack()
    {
        for (const Orientation &start : allOrientations()) {
            Orientation o = start;
            for (int i = 0; i < 4; ++i) {
                o = turnedClockwise(o);
                QVERIFY(o.rotation >= 0 && o.rotation < 360 && o.rotation % 90 == 0);
                QCOMPARE(o == start, i == 3);
            }
            QVERIFY(flippedHorizontally(flippedHorizontally(start)) == start);
            QVERIFY(flippedVertically(flippedVertically(start)) == start);
            // Both flips together are half a turn.
            QVERIFY(flippedVertically(flippedHorizontally(start)) == turnedClockwise(turnedClockwise(start)));
        }
    }

    void pointsFollowThePixels()
    {
        const QImage image = numbered(9, 6);
        for (const QRect &part : {image.rect(), QRect(2, 1, 5, 3)}) {
            for (const Orientation &o : allOrientations()) {
                const QImage picture = arranged(image, part, o);
                QCOMPARE(picture.size(), pictureSize(part, o));
                for (int y = 0; y < picture.height(); ++y) {
                    for (int x = 0; x < picture.width(); ++x) {
                        const QPointF centre(x + 0.5, y + 0.5);
                        const QPointF at = pictureToImage(centre, part, o);
                        QCOMPARE(picture.pixel(x, y), image.pixel(int(at.x()), int(at.y())));
                        QCOMPARE(imageToPicture(at, part, o), centre);
                    }
                }
            }
        }
    }

    void aPartOfThePictureIsTheSamePartOfTheImage()
    {
        // Cropping what is seen, in any orientation, and also a second time.
        const QImage image = numbered(12, 9);
        for (const QRect &part : {image.rect(), QRect(3, 2, 8, 6)}) {
            for (const Orientation &o : allOrientations()) {
                const QImage picture = arranged(image, part, o);
                const QRect wanted(1, 2, 4, 3);
                const QRect kept = pictureToImage(wanted, part, o);
                QVERIFY(part.contains(kept));
                QCOMPARE(arranged(image, kept, o), picture.copy(wanted));
                QCOMPARE(imageToPicture(kept, part, o), wanted);
            }
        }
    }

    void nothingToDoCostsNothing()
    {
        const QImage image = numbered(6, 5);
        QCOMPARE(arranged(image, image.rect(), {}).cacheKey(), image.cacheKey());
    }
};

QTEST_APPLESS_MAIN(TestOrientation)
#include "test_orientation.moc"
