// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/geometry.h"
#include "core/placement.h"

#include <QTest>

#include <stdexcept>

using namespace pd;

class TestGeometry : public QObject
{
    Q_OBJECT
private slots:
    void edgeExamplesFromThePlan()
    {
        // Secondary screen: left edge -1280, logical width 1280, captured width 1920 pixels.
        QCOMPARE(mapEdge(-1180, -1280, 1280, 1920), 150);
        QCOMPARE(mapEdge(-780, -1280, 1280, 1920), 750);
        // Preview starting at 80, 960 wide: the same pixels map back to [155, 455).
        QCOMPARE(mapEdge(155, 80, 960, 1920), 150);
        QCOMPARE(mapEdge(455, 80, 960, 1920), 750);
    }

    void edgeClampsAndRejects()
    {
        QCOMPARE(mapEdge(-50, 0, 100, 200), 0);
        QCOMPARE(mapEdge(500, 0, 100, 200), 200);
        // Called from event handlers: nonsense must not end the program.
        QCOMPARE(mapEdge(1, 0, 0, 100), 0);
        QCOMPARE(mapEdge(1, 0, 100, 0), 0);
        QCOMPARE(mapEdge(qQNaN(), 0, 100, 100), 0);
        QCOMPARE(mapEdge(50, 0, qInf(), 100), 0);
    }

    void adjacentIntervalsShareTheirEdge()
    {
        // Neighbouring selections never overlap and never leave a gap, for several origins and scales.
        const double origins[] = {0, -1280, 2560, 12.5, -0.25};
        const double scales[] = {1.0, 1.25, 1.475, 2.0};
        for (double origin : origins) {
            for (double scale : scales) {
                const double span = 1280;
                const int pixels = int(std::lround(span * scale));
                int previous = mapEdge(origin, origin, span, pixels);
                QCOMPARE(previous, 0);
                for (int i = 1; i <= 1280; ++i) {
                    const int edge = mapEdge(origin + i, origin, span, pixels);
                    QVERIFY(edge >= previous);
                    previous = edge;
                }
                QCOMPARE(previous, pixels);
            }
        }
    }

    void rectMappingIsNormalisedAndClipped()
    {
        const QRectF view(0, 0, 853.0 + 1.0 / 3, 533.0 + 1.0 / 3);  // a 1280x800 frame at scale 1.5
        const QSize image(1280, 800);
        QCOMPARE(mapRectToPixels(QRectF(100, 100, 300, 200), view, image), QRect(150, 150, 450, 300));
        // Dragged from bottom-right to top-left.
        QCOMPARE(mapRectToPixels(QRectF(QPointF(400, 300), QPointF(100, 100)), view, image), QRect(150, 150, 450, 300));
        // Beyond the frame: clipped.
        QCOMPARE(mapRectToPixels(QRectF(800, 500, 300, 200), view, image), QRect(1200, 750, 80, 50));
        // Nothing left: empty.
        QVERIFY(mapRectToPixels(QRectF(900, 600, 50, 50), view, image).isEmpty());
        QVERIFY(mapRectToPixels(QRectF(10, 10, 0, 40), view, image).isEmpty());
        const QRectF back = mapPixelsToView(QRect(150, 150, 450, 300), view, image);
        QVERIFY(qAbs(back.left() - 100) < 1e-9 && qAbs(back.width() - 300) < 1e-9);
    }

    void zoomKeepsThePointUnderThePointer()
    {
        const QPointF topLeft(500, 300);
        const QPointF anchor(120, 60);  // inside the window
        const QPointF moved = zoomTopLeft(topLeft, anchor, 1.0, 1.1);
        // The content point that was under the pointer is still there.
        const QPointF content = anchor / 1.0;
        QVERIFY(qAbs((moved + content * 1.1).x() - (topLeft + anchor).x()) < 1e-9);
        QVERIFY(qAbs((moved + content * 1.1).y() - (topLeft + anchor).y()) < 1e-9);
    }

    void compactExampleFromThePlan()
    {
        // Double click at (200, 90) of a 600x400 image shown 1:1; the small window is 160x80.
        const QSize image(600, 400);
        const QSizeF full(600, 400);
        const QPointF anchor(200, 90);
        const CompactLayout layout = compactLayout(image, full, anchor, QSizeF(160, 80));
        QCOMPARE(layout.windowSize, QSizeF(160, 80));
        QCOMPARE(layout.anchorInWindow, QPointF(80, 40));  // the number sits in the middle
        QCOMPARE(layout.sourcePx, QRectF(120, 50, 160, 80));
        // Collapsing does not move the point on screen.
        const QPointF collapsed = collapseTopLeft(QPointF(1000, 500), image, full, layout, anchor);
        QCOMPARE(collapsed + layout.anchorInWindow, QPointF(1000, 500) + anchor);
        // Centre of the small window dragged to (700, 400): the image expands at (500, 310).
        QCOMPARE(expandTopLeft(QPointF(620, 360), image, full, layout, anchor), QPointF(500, 310));
    }

    void compactNearAnEdgeStaysInsideTheImage()
    {
        const CompactLayout layout = compactLayout(QSize(600, 400), QSizeF(600, 400), QPointF(10, 395), QSizeF(160, 80));
        QCOMPARE(layout.sourcePx, QRectF(0, 320, 160, 80));
        QCOMPARE(layout.anchorInWindow, QPointF(10, 75));
        // An image smaller than the compact size is shown whole.
        const CompactLayout small = compactLayout(QSize(100, 40), QSizeF(100, 40), QPointF(50, 20), QSizeF(160, 80));
        QCOMPARE(small.windowSize, QSizeF(100, 40));
    }

    void clampKeepsAPinReachable()
    {
        const QRect bounds(0, 0, 1000, 800);
        QCOMPARE(clampTopLeft(QPoint(-500, 10), QSize(200, 100), bounds, 24), QPoint(-176, 10));
        QCOMPARE(clampTopLeft(QPoint(990, 790), QSize(200, 100), bounds, 24), QPoint(976, 776));
        QCOMPARE(clampTopLeft(QPoint(300, 300), QSize(200, 100), bounds, 24), QPoint(300, 300));
    }

    void placementAvoidsCoveringAnExistingPin()
    {
        const QRect area(0, 0, 1920, 1080);
        const QRect desired(500, 400, 300, 200);
        // No pins: in place.
        QCOMPARE(choosePlacement(desired, area, {}, false), desired.topLeft());
        // A small overlap is fine.
        QCOMPARE(choosePlacement(desired, area, {QRect(780, 580, 300, 200)}, false), desired.topLeft());
        // A large overlap: the nearest free side. For a 300x200 pin that is below (208 away), not right (308).
        QCOMPARE(choosePlacement(desired, area, {desired}, false), QPoint(500, 608));
        // Below is taken: above is just as near.
        const QRect below(500, 608, 300, 200), above(500, 192, 300, 200);
        QCOMPARE(choosePlacement(desired, area, {desired, below}, false), QPoint(500, 192));
        // Both taken: right and left are equally far, right is tried first.
        QCOMPARE(choosePlacement(desired, area, {desired, below, above}, false), QPoint(808, 400));
        // A candidate that would leave the work area is not used.
        QCOMPARE(choosePlacement(desired, QRect(0, 0, 1000, 1080), {desired, below, above}, false), QPoint(192, 400));
        // "Always in place" wins.
        QCOMPARE(choosePlacement(desired, area, {desired}, true), desired.topLeft());
        // Nowhere to go inside a tiny area: keep the size, shift by a corner.
        const QRect tight(480, 380, 340, 240);
        QCOMPARE(choosePlacement(desired, tight, {desired}, false), QPoint(520, 420));
    }

    void theManageWindowMakesRoom_data()
    {
        QTest::addColumn<QRect>("window");
        QTest::addColumn<QRect>("pin");
        QTest::addColumn<QPoint>("expected");
        const QRect window(700, 300, 560, 450);
        QTest::newRow("apart") << window << QRect(100, 100, 300, 200) << window.topLeft();
        QTest::newRow("hides less than half") << window << QRect(500, 400, 300, 200) << window.topLeft();
        QTest::newRow("the pin is much larger") << window << QRect(0, 0, 1920, 1080) << window.topLeft();
        QTest::newRow("hides it, right is nearest") << window << QRect(750, 400, 300, 200) << QPoint(1058, 300);
        QTest::newRow("hides it, left is nearest") << window << QRect(950, 400, 300, 200) << QPoint(382, 300);
        QTest::newRow("hides it, above is nearest") << QRect(700, 500, 560, 450) << QRect(720, 780, 520, 150) << QPoint(700, 322);
        QTest::newRow("in a corner, below is nearest") << QRect(0, 0, 560, 450) << QRect(0, 0, 300, 200) << QPoint(0, 208);
    }

    void theManageWindowMakesRoom()
    {
        QFETCH(QRect, window);
        QFETCH(QRect, pin);
        QFETCH(QPoint, expected);
        const QRect area(0, 0, 1920, 1040);
        const QPoint to = makeRoom(window, area, pin);
        QCOMPARE(to, expected);
        QVERIFY(area.contains(QRect(to, window.size())));
        QCOMPARE(makeRoom(QRect(to, window.size()), area, pin), to);  // once is enough
    }

    void theManageWindowWithoutRoom()
    {
        // No free place beside the pin: the one that hides least, never outside the area.
        const QRect area(0, 0, 1000, 700), window(200, 100, 560, 450), pin(200, 100, 600, 500);
        const QRect to(makeRoom(window, area, pin), window.size());
        QVERIFY(area.contains(to));
        const auto hidden = [&pin](const QRect &w) { const QRect r = w.intersected(pin); return r.width() * r.height(); };
        QVERIFY(hidden(to) < hidden(window));
        QCOMPARE(makeRoom(window, QRect(), pin), window.topLeft());
    }

    void keepOnScreenShowsAllOfIt()
    {
        const QSize screen(1280, 800);
        QCOMPARE(keepOnScreen(QPoint(100, 100), QSize(200, 300), screen), QPoint(100, 100));
        QCOMPARE(keepOnScreen(QPoint(-50, 700), QSize(200, 300), screen), QPoint(0, 500));
        QCOMPARE(keepOnScreen(QPoint(1200, -10), QSize(200, 300), screen), QPoint(1080, 0));
        // Higher than the screen: no part of the screen is wasted, and it can be anywhere between.
        QCOMPARE(keepOnScreen(QPoint(10, 50), QSize(200, 1000), screen), QPoint(10, 0));
        QCOMPARE(keepOnScreen(QPoint(10, -120), QSize(200, 1000), screen), QPoint(10, -120));
        QCOMPARE(keepOnScreen(QPoint(10, -900), QSize(200, 1000), screen), QPoint(10, -200));
        QCOMPARE(keepOnScreen(QPoint(-5, -6), QSize(200, 300), QSize()), QPoint(-5, -6));
    }

    void carryOverKeepsAPinReachable()
    {
        const QSize pin(240, 160);
        // Same size: untouched, wherever it is.
        QCOMPARE(carryOver(QPoint(-200, 790), pin, QSize(1280, 800), QSize(1280, 800), 24), QPoint(-200, 790));
        // The screen halves: same relative place, and what was whole stays whole.
        QCOMPARE(carryOver(QPoint(100, 100), pin, QSize(1280, 800), QSize(640, 400), 24), QPoint(50, 50));
        QCOMPARE(carryOver(QPoint(1000, 620), pin, QSize(1280, 800), QSize(640, 400), 24), QPoint(400, 240));
        // It was mostly off the screen before: 24 units stay visible.
        QCOMPARE(carryOver(QPoint(1250, 100), pin, QSize(1280, 800), QSize(640, 400), 24), QPoint(616, 50));
        // Too large for the new screen: the corner stays on it.
        QCOMPARE(carryOver(QPoint(0, 0), QSize(1000, 700), QSize(1280, 800), QSize(640, 400), 24), QPoint(0, 0));
        // Nothing known about the old or the new screen.
        QCOMPARE(carryOver(QPoint(10, 20), pin, QSize(), QSize(640, 400), 24), QPoint(10, 20));
        QCOMPARE(carryOver(QPoint(10, 20), pin, QSize(640, 400), QSize(), 24), QPoint(10, 20));
    }
};

QTEST_APPLESS_MAIN(TestGeometry)
#include "test_geometry.moc"
