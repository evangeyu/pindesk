// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Cropping, turning, flipping and drawing on a pin with the mouse and the keys, on a screen that does not exist.
#include "core/pin_manager.h"
#include "platform/window_backend.h"
#include "ui/pin_window.h"

#include <QContextMenuEvent>
#include <QSignalSpy>
#include <QTest>

#include <memory>
#include <tuple>

using namespace pd;

static QImage numbered(int w, int h)
{
    QImage image(w, h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x)
            image.setPixelColor(x, y, QColor(x % 256, y % 256, (x / 256) * 16 + y / 256));
    }
    return image;
}

// One pin and its window.
struct Desk {
    explicit Desk(const QSize &image, const QPoint &pos = QPoint(100, 100), double scale = 1.0, double zoom = 1.0)
    {
        PinState s;
        s.image = numbered(image.width(), image.height());
        s.baseSize = QSizeF(image) / scale;
        s.zoom = zoom;
        s.pos = pos;
        s.hasPos = true;
        s.screenSize = screen->geometry().size();
        s.screenName = screen->name();
        id = pins.add(s);
        window = std::make_unique<PinWindow>(&pins, id, &backend, screen);
        window->setWanted(true);
        if (!QTest::qWaitForWindowExposed(window.get()))
            qFatal("the window does not appear");
    }
    const PinState &pin() const { return *pins.find(id); }
    void key(Qt::Key k, Qt::KeyboardModifiers modifiers = Qt::NoModifier) { QTest::keyClick(window.get(), k, modifiers); }
    void drag(const QPoint &from, const QPoint &to)
    {
        QTest::mousePress(window.get(), Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(window.get(), (from + to) / 2);
        QTest::mouseMove(window.get(), to);
        QTest::mouseRelease(window.get(), Qt::LeftButton, Qt::NoModifier, to);
    }

    void doubleClick(const QPoint &pos)  // with the release that QTest leaves out
    {
        QTest::mouseDClick(window.get(), Qt::LeftButton, Qt::NoModifier, pos);
        QTest::mouseRelease(window.get(), Qt::LeftButton, Qt::NoModifier, pos);
    }

    QScreen *screen = QGuiApplication::primaryScreen();
    PinManager pins;
    PlainWindowBackend backend;
    std::unique_ptr<PinWindow> window;
    QUuid id;

    QList<QRect> boxes() const
    {
        QList<QRect> out;
        for (const Box &box : pin().boxes)
            out.append(box.rect);
        return out;
    }
    QColor seenAt(const QPoint &pos) const { return window->grab().toImage().pixelColor(pos); }
};

static const QColor kLine(0xff, 0x3b, 0x30);

class TestPinWindow : public QObject
{
    Q_OBJECT
private slots:
    void cropKeepsThePixelsAndThePlace_data()
    {
        QTest::addColumn<double>("scale");
        QTest::addColumn<double>("zoom");
        for (double scale : {1.0, 1.475}) {
            for (double zoom : {0.5, 1.0, 2.0})
                QTest::addRow("scale %g zoom %g", scale, zoom) << scale << zoom;
        }
    }

    void cropKeepsThePixelsAndThePlace()
    {
        QFETCH(double, scale);
        QFETCH(double, zoom);
        Desk d(QSize(240, 160), QPoint(60, 50), scale, zoom);
        const QImage image = d.pin().image;
        const QSize before = d.window->size();
        d.key(Qt::Key_T);
        QCOMPARE(d.window->cropFrame(), image.rect());

        // Draw a frame, move it, pull at a corner, then the arrow keys.
        const auto at = [&](double x, double y) { return QPoint(int(before.width() * x), int(before.height() * y)); };
        d.drag(at(0.25, 0.25), at(0.75, 0.75));
        d.drag(at(0.5, 0.5), at(0.4, 0.45));
        const QRect moved = d.window->cropFrame();
        QVERIFY(moved.width() > 100 && moved.width() < 140 && moved.height() > 65 && moved.height() < 95);
        d.key(Qt::Key_Right);
        d.key(Qt::Key_Down, Qt::ControlModifier);
        d.key(Qt::Key_Left, Qt::ShiftModifier);
        const QRect frame = d.window->cropFrame();
        QCOMPARE(frame, QRect(moved.x() + 1, moved.y() + 10, moved.width() - 1, moved.height()));
        QVERIFY(d.pin().crop.isEmpty());  // only a proposal so far

        d.key(Qt::Key_Return);
        QVERIFY(d.window->cropFrame().isEmpty());
        QCOMPARE(d.pin().crop, frame);
        QCOMPARE(d.pin().picture(), image.copy(frame));
        QCOMPARE(d.pin().image.cacheKey(), image.cacheKey());
        const double unit = zoom / scale;
        QVERIFY(std::abs(d.pin().pos.x() - (60 + frame.x() * unit)) <= 0.5);
        QVERIFY(std::abs(d.pin().pos.y() - (50 + frame.y() * unit)) <= 0.5);
        QCOMPARE(d.window->size(), QSize(int(std::ceil(frame.width() * unit - 1e-6)), int(std::ceil(frame.height() * unit - 1e-6))));
    }

    void escapeOnlyEndsTheCropping()
    {
        Desk d(QSize(200, 120));
        QSignalSpy closed(d.window.get(), &PinWindow::closeRequested);
        d.key(Qt::Key_T);
        d.drag(QPoint(20, 20), QPoint(120, 80));
        QCOMPARE(d.window->cropFrame(), QRect(20, 20, 100, 60));
        d.key(Qt::Key_Escape);
        QVERIFY(d.window->cropFrame().isEmpty());
        QCOMPARE(closed.size(), 0);
        QVERIFY(!d.pin().isRearranged());
        QCOMPARE(d.pin().pos, QPoint(100, 100));
        QCOMPARE(d.window->size(), QSize(200, 120));
        d.key(Qt::Key_Escape);  // now it is the key that closes a pin
        QCOMPARE(closed.size(), 1);
    }

    void theRightButtonCancelsWithoutAMenu()
    {
        Desk d(QSize(200, 120));
        d.key(Qt::Key_T);
        d.drag(QPoint(20, 20), QPoint(120, 80));
        QTest::mousePress(d.window.get(), Qt::RightButton, Qt::NoModifier, QPoint(50, 50));
        QVERIFY(d.window->cropFrame().isEmpty());
        QVERIFY(!d.pin().isRearranged());
        // The event that would open the menu; were it to open, this would not return.
        QContextMenuEvent menu(QContextMenuEvent::Mouse, QPoint(50, 50), QPoint(150, 150));
        QCoreApplication::sendEvent(d.window.get(), &menu);
        QVERIFY(!d.window->findChild<QWidget *>());
    }

    void aDoubleClickConfirms()
    {
        Desk d(QSize(200, 120));
        d.key(Qt::Key_T);
        d.drag(QPoint(20, 20), QPoint(120, 80));
        d.doubleClick(QPoint(60, 50));
        QCOMPARE(d.pin().crop, QRect(20, 20, 100, 60));
        QCOMPARE(d.pin().pos, QPoint(120, 120));
        QVERIFY(!d.pin().compact);
    }

    void edgesMoveAndTheFrameStaysInThePicture()
    {
        Desk d(QSize(200, 120));
        d.key(Qt::Key_T);
        d.drag(QPoint(2, 60), QPoint(40, 60));  // the left edge
        QCOMPARE(d.window->cropFrame(), QRect(40, 0, 160, 120));
        d.drag(QPoint(198, 118), QPoint(150, 90));  // the lower right corner
        QCOMPARE(d.window->cropFrame(), QRect(40, 0, 110, 90));
        d.drag(QPoint(90, 45), QPoint(500, 500));  // the whole frame
        QCOMPARE(d.window->cropFrame(), QRect(90, 30, 110, 90));
        d.drag(QPoint(20, 20), QPoint(-50, -50));  // beside it: a new one
        QCOMPARE(d.window->cropFrame(), QRect(0, 0, 20, 20));
        QTest::mouseClick(d.window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(150, 90));
        QCOMPARE(d.window->cropFrame(), QRect(0, 0, 20, 20));  // a click is not a drag
    }

    void noWheelWhileCropping()
    {
        Desk d(QSize(200, 120));
        d.key(Qt::Key_T);
        QWheelEvent wheel(QPointF(50, 50), QPointF(150, 150), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(d.window.get(), &wheel);
        QCOMPARE(d.pin().zoom, 1.0);
        d.key(Qt::Key_Escape);
        QCoreApplication::sendEvent(d.window.get(), &wheel);
        QVERIFY(d.pin().zoom > 1.0);
    }

    void theWholeFrameChangesNothing()
    {
        Desk d(QSize(200, 120));
        QSignalSpy changed(&d.pins, &PinManager::pictureChanged);
        d.key(Qt::Key_T);
        d.key(Qt::Key_Return);
        QCOMPARE(changed.size(), 0);
        QVERIFY(!d.pin().isRearranged());
    }

    void croppingWhatWasCroppedAndTurned()
    {
        Desk d(QSize(240, 160));
        const QImage image = d.pin().image;
        d.key(Qt::Key_T);
        d.drag(QPoint(40, 20), QPoint(200, 120));
        d.key(Qt::Key_Return);
        d.key(Qt::Key_R);
        d.key(Qt::Key_H, Qt::AltModifier);
        const QImage seen = d.pin().picture();
        QCOMPARE(seen.size(), QSize(100, 160));
        const QPoint pos = d.pin().pos;
        d.key(Qt::Key_T);
        d.drag(QPoint(10, 30), QPoint(70, 130));
        d.key(Qt::Key_Return);
        QCOMPARE(d.pin().picture(), seen.copy(10, 30, 60, 100));
        QCOMPARE(d.pin().pos, pos + QPoint(10, 30));
        QVERIFY(QRect(40, 20, 160, 100).contains(d.pin().crop));
        QCOMPARE(d.pin().image, image);
    }

    void stepsBringThePictureAndThePlaceBack()
    {
        // An odd difference between the sides: half a unit of rounding must not add up.
        Desk d(QSize(201, 120), QPoint(300, 300));
        const QImage image = d.pin().image;
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(d.pin().orientation.rotation, i * 90);
            d.key(Qt::Key_R);
            QCOMPARE(d.window->size(), i % 2 ? QSize(201, 120) : QSize(120, 201));
        }
        QCOMPARE(d.pin().picture(), image);
        QCOMPARE(d.pin().pos, QPoint(300, 300));
        for (Qt::Key key : {Qt::Key_H, Qt::Key_V}) {
            d.key(key, Qt::AltModifier);
            QVERIFY(d.pin().picture() != image);
            d.key(key, Qt::AltModifier);
            QCOMPARE(d.pin().picture(), image);
            QCOMPARE(d.pin().pos, QPoint(300, 300));
        }
    }

    void aLongStripInTheCornerStaysOnTheScreen()
    {
        const QSize screen = QGuiApplication::primaryScreen()->geometry().size();
        const QSize strip(screen.height() - 100, 40);
        const QRect all(QPoint(0, 0), screen);
        for (const QPoint &corner : {QPoint(0, 0), QPoint(screen.width() - strip.width(), 0), QPoint(0, screen.height() - strip.height()),
                                     QPoint(screen.width() - strip.width(), screen.height() - strip.height())}) {
            Desk d(strip, corner);
            d.key(Qt::Key_R);
            QCOMPARE(d.window->size(), strip.transposed());
            QVERIFY(all.contains(QRect(d.pin().pos, d.window->size())));
            QCOMPARE(d.window->pos(), d.pin().pos + QGuiApplication::primaryScreen()->geometry().topLeft());
        }
    }

    void foldedPinsKeepShowingTheSamePoint()
    {
        Desk d(QSize(600, 400), QPoint(50, 50));
        QTest::mouseDClick(d.window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(420, 130));
        QVERIFY(d.pin().compact);
        QCOMPARE(d.pin().compactAnchorPx, QPointF(420, 130));
        const auto shown = [&] {  // the image pixel in the middle of the small window
            const PinWindow::View view = PinWindow::viewOf(d.pin());
            return pictureToImage(view.layout.sourcePx.center(), d.pin().part(), d.pin().orientation);
        };
        QCOMPARE(shown(), QPointF(420, 130));
        for (const auto &[key, modifiers] : {std::pair{Qt::Key_R, Qt::NoModifier}, {Qt::Key_H, Qt::AltModifier}, {Qt::Key_V, Qt::AltModifier}}) {
            d.key(key, modifiers);
            QVERIFY(d.pin().compact);
            QCOMPARE(d.window->size(), QSize(160, 80));
            QCOMPARE(shown(), QPointF(420, 130));
        }
        // T unfolds it first.
        d.key(Qt::Key_T);
        QVERIFY(!d.pin().compact);
        QCOMPARE(d.window->cropFrame(), QRect(0, 0, 400, 600));
    }

    void boxesAreDrawnMovedResizedAndRemoved()
    {
        Desk d(QSize(300, 200));
        const QImage image = d.pin().image;
        d.key(Qt::Key_B);
        QVERIFY(d.window->isDrawingBoxes());
        d.drag(QPoint(40, 30), QPoint(140, 90));
        QCOMPARE(d.boxes(), (QList<QRect>{QRect(40, 30, 100, 60)}));
        d.drag(QPoint(280, 180), QPoint(200, 120));  // in any direction, and as many as you like
        QCOMPARE(d.boxes(), (QList<QRect>{QRect(40, 30, 100, 60), QRect(200, 120, 80, 60)}));

        d.drag(QPoint(240, 150), QPoint(230, 145));  // inside the one drawn last: it moves
        QCOMPARE(d.boxes().last(), QRect(190, 115, 80, 60));
        d.drag(QPoint(270, 175), QPoint(290, 195));  // its corner
        QCOMPARE(d.boxes().last(), QRect(190, 115, 100, 80));
        d.key(Qt::Key_Right);
        d.key(Qt::Key_Up, Qt::ControlModifier);
        d.key(Qt::Key_Left, Qt::ShiftModifier);
        QCOMPARE(d.boxes().last(), QRect(191, 105, 99, 80));

        d.drag(QPoint(40, 60), QPoint(20, 60));  // the line of the other one
        QCOMPARE(d.boxes().first(), QRect(20, 30, 120, 60));
        d.key(Qt::Key_Delete);  // which is the selected one now
        QCOMPARE(d.boxes(), (QList<QRect>{QRect(191, 105, 99, 80)}));
        d.key(Qt::Key_Delete);  // nothing is selected
        QCOMPARE(d.boxes().size(), 1);

        d.key(Qt::Key_Return);
        QVERIFY(!d.window->isDrawingBoxes());
        QCOMPARE(d.boxes(), (QList<QRect>{QRect(191, 105, 99, 80)}));
        QCOMPARE(d.pin().boxes.first().line, 3);
        QCOMPARE(d.pin().picture().pixelColor(191, 105), kLine);
        QCOMPARE(d.pin().picture().pixelColor(240, 140), image.pixelColor(240, 140));
        QCOMPARE(d.pin().image, image);
        QCOMPARE(d.pin().pos, QPoint(100, 100));
        d.drag(QPoint(100, 100), QPoint(130, 110));  // the mouse moves the pin again
        QVERIFY(d.pin().pos != QPoint(100, 100));
        QCOMPARE(d.boxes().size(), 1);
    }

    void aBoxInsideABox()
    {
        Desk d(QSize(300, 200));
        d.key(Qt::Key_B);
        d.drag(QPoint(20, 20), QPoint(280, 180));
        const auto click = [&](int x, int y) { QTest::mouseClick(d.window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(x, y)); };
        click(150, 100);  // lets go of it
        d.drag(QPoint(100, 60), QPoint(200, 140));
        QCOMPARE(d.boxes(), (QList<QRect>{QRect(20, 20, 260, 160), QRect(100, 60, 100, 80)}));
        click(50, 50);  // selects the outer one
        d.drag(QPoint(100, 100), QPoint(90, 100));  // the line of the inner one is still within reach
        QCOMPARE(d.boxes().last(), QRect(90, 60, 110, 80));
        click(50, 50);
        d.key(Qt::Key_Delete);
        QCOMPARE(d.boxes(), (QList<QRect>{QRect(90, 60, 110, 80)}));
    }

    void whatIsNoBoxIsNotDrawn()
    {
        Desk d(QSize(300, 200));
        QSignalSpy changed(&d.pins, &PinManager::pictureChanged);
        d.key(Qt::Key_B);
        d.drag(QPoint(50, 50), QPoint(150, 50));  // flat
        d.drag(QPoint(50, 50), QPoint(55, 54));   // nothing but line
        QTest::mouseClick(d.window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(200, 100));
        QVERIFY(d.boxes().isEmpty());
        QCOMPARE(changed.size(), 0);
        d.drag(QPoint(50, 50), QPoint(100, 100));
        d.drag(QPoint(100, 100), QPoint(51, 51));  // a box does not collapse either
        QVERIFY(d.pin().boxes.first().hasInside());
        d.drag(QPoint(200, 100), QPoint(900, 900));  // beyond the window
        QCOMPARE(d.boxes().last(), QRect(200, 100, 100, 100));
    }

    void stepsAreTakenBackOneByOneAndEscapeTakesAll()
    {
        Desk d(QSize(300, 200));
        QSignalSpy closed(d.window.get(), &PinWindow::closeRequested);
        d.key(Qt::Key_B);
        d.drag(QPoint(20, 20), QPoint(80, 80));
        d.key(Qt::Key_Return);
        const QList<QRect> before = d.boxes();

        d.key(Qt::Key_B);
        d.drag(QPoint(120, 20), QPoint(180, 80));
        const QList<QRect> two = d.boxes();
        d.key(Qt::Key_Down);
        d.key(Qt::Key_Backspace);
        QCOMPARE(d.boxes(), before);
        d.key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(d.boxes().last(), two.last().translated(0, 1));
        d.key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(d.boxes(), two);
        d.key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(d.boxes(), before);
        d.key(Qt::Key_Z, Qt::ControlModifier);  // not beyond the start
        QCOMPARE(d.boxes(), before);

        d.drag(QPoint(20, 50), QPoint(5, 50));  // the old one is changed, and one is added
        d.drag(QPoint(120, 120), QPoint(180, 180));
        QCOMPARE(d.boxes().size(), 2);
        d.key(Qt::Key_Escape);
        QVERIFY(!d.window->isDrawingBoxes());
        QCOMPARE(d.boxes(), before);
        QCOMPARE(closed.size(), 0);

        d.key(Qt::Key_B);
        d.drag(QPoint(120, 120), QPoint(180, 180));
        QTest::mousePress(d.window.get(), Qt::RightButton, Qt::NoModifier, QPoint(50, 50));
        QVERIFY(!d.window->isDrawingBoxes());
        QCOMPARE(d.boxes(), before);
        QContextMenuEvent menu(QContextMenuEvent::Mouse, QPoint(50, 50), QPoint(150, 150));
        QCoreApplication::sendEvent(d.window.get(), &menu);
        QVERIFY(!d.window->findChild<QWidget *>());
    }

    void boxesStayOnTheirContent()
    {
        // On a pin that is cropped, turned and flipped already. A box from before reaches beyond the crop.
        Desk d(QSize(240, 160));
        d.key(Qt::Key_B);
        d.drag(QPoint(10, 40), QPoint(120, 100));
        d.key(Qt::Key_Return);
        d.key(Qt::Key_T);
        d.drag(QPoint(40, 20), QPoint(200, 120));
        d.key(Qt::Key_Return);
        d.key(Qt::Key_R);
        d.key(Qt::Key_H, Qt::AltModifier);
        QCOMPARE(d.boxes(), (QList<QRect>{QRect(10, 40, 110, 60)}));
        QCOMPARE(d.window->size(), QSize(100, 160));

        // Pull at the side that can be seen: the hidden one stays where it is.
        const QRect old = imageToPicture(d.boxes().first(), d.pin().part(), d.pin().orientation);
        QVERIFY(old.top() < 0 || old.bottom() >= 160);
        const bool below = old.top() < 0;  // the visible side is the lower one
        const int side = below ? old.y() + old.height() : old.y();
        d.key(Qt::Key_B);
        d.drag(QPoint(50, side), QPoint(50, side + (below ? 10 : -10)));
        QCOMPARE(d.boxes().first(), QRect(10, 40, 120, 60));

        // A new one is where it was drawn, in the picture as it is seen.
        const QRect drawn(10, below ? 100 : 10, 60, 40);
        d.drag(drawn.topLeft(), QPoint(drawn.x() + drawn.width(), drawn.y() + drawn.height()));
        d.key(Qt::Key_Return);
        QCOMPARE(d.boxes().last(), pictureToImage(drawn, d.pin().part(), d.pin().orientation));
        const QImage picture = d.pin().picture();
        QCOMPARE(picture.pixelColor(drawn.topLeft()), kLine);
        QCOMPARE(picture.pixelColor(drawn.bottomRight()), kLine);
        QVERIFY(picture.pixelColor(drawn.center()) != kLine);
        const QList<QRect> all = d.boxes();
        d.key(Qt::Key_R);
        QCOMPARE(d.boxes(), all);
    }

    void theLineLooksTheSameAtAnyZoom()
    {
        for (const auto &[scale, zoom, line] : {std::tuple{1.0, 1.0, 3}, {1.475, 1.0, 4}, {1.0, 0.25, 12}, {2.0, 0.5, 12}, {1.0, 6.0, 2}}) {
            Desk d(QSize(600, 400), QPoint(10, 10), scale, zoom);
            d.key(Qt::Key_B);
            d.drag(QPoint(20, 20), QPoint(100, 80));
            QCOMPARE(d.pin().boxes.size(), 1);
            QCOMPARE(d.pin().boxes.first().line, line);
        }
    }

    void itLooksTheSameWhileDrawingAndAfterwards()
    {
        Desk d(QSize(300, 200));
        d.key(Qt::Key_B);
        d.drag(QPoint(40, 30), QPoint(140, 90));
        QTest::mouseClick(d.window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(200, 150));  // no handles
        const QImage during = d.window->grab().toImage();
        d.key(Qt::Key_Return);
        const QImage after = d.window->grab().toImage();
        const QRect around(35, 25, 110, 70);
        QCOMPARE(during.copy(around), after.copy(around));
        QCOMPARE(d.seenAt(QPoint(41, 50)), kLine);
        QVERIFY(d.seenAt(QPoint(44, 50)) != kLine);
    }

    void thePictureCanBeTakenWithoutEnter()
    {
        Desk d(QSize(300, 200));
        QSignalSpy copied(d.window.get(), &PinWindow::copyRequested);
        QSignalSpy saved(d.window.get(), &PinWindow::saveRequested);
        d.key(Qt::Key_B);
        d.drag(QPoint(40, 30), QPoint(140, 90));
        d.key(Qt::Key_C, Qt::ControlModifier);
        d.key(Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(copied.size(), 1);
        QCOMPARE(saved.size(), 1);
        QCOMPARE(d.pin().picture().pixelColor(40, 30), kLine);
        QVERIFY(d.window->isDrawingBoxes());
        d.key(Qt::Key_R);  // everything else waits
        d.key(Qt::Key_T);
        QVERIFY(d.pin().orientation.isPlain());
        QVERIFY(d.window->cropFrame().isEmpty());
    }

    void hidingKeepsTheBoxes()
    {
        Desk d(QSize(300, 200));
        d.key(Qt::Key_B);
        QTest::mousePress(d.window.get(), Qt::LeftButton, Qt::NoModifier, QPoint(40, 30));
        QTest::mouseMove(d.window.get(), QPoint(140, 90));
        d.window->setConcealed(true);  // a capture takes the pin away for a moment
        d.window->setConcealed(false);
        QVERIFY(d.window->isDrawingBoxes());
        QCOMPARE(d.boxes().size(), 1);
        d.window->setWanted(false);
        QVERIFY(!d.window->isDrawingBoxes());
        QCOMPARE(d.boxes().size(), 1);
    }

    void aDoubleClickEndsTheDrawing()
    {
        Desk d(QSize(300, 200));
        d.key(Qt::Key_B);
        d.drag(QPoint(40, 30), QPoint(140, 90));
        d.doubleClick(QPoint(200, 150));
        QVERIFY(!d.window->isDrawingBoxes());
        QCOMPARE(d.boxes().size(), 1);
        QVERIFY(!d.pin().compact);
    }

    void aClickAndAtOnceADragIsNoDoubleClick()
    {
        // The desktop reports the second press as a double click.
        Desk d(QSize(300, 200));
        const auto send = [&](QEvent::Type type, const QPoint &pos, Qt::MouseButton button, Qt::MouseButtons buttons) {
            QMouseEvent event(type, QPointF(pos), QPointF(d.window->mapToGlobal(pos)), button, buttons, Qt::NoModifier);
            QCoreApplication::sendEvent(d.window.get(), &event);
        };
        const auto clickAndDrag = [&](const QPoint &from, const QPoint &to) {
            send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, from, Qt::LeftButton, Qt::NoButton);
            send(QEvent::MouseButtonDblClick, from, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
        };
        d.key(Qt::Key_B);
        clickAndDrag(QPoint(40, 30), QPoint(140, 90));
        QVERIFY(d.window->isDrawingBoxes());
        QCOMPARE(d.boxes(), (QList<QRect>{QRect(40, 30, 100, 60)}));
        d.key(Qt::Key_Return);

        d.key(Qt::Key_T);
        clickAndDrag(QPoint(20, 20), QPoint(200, 150));
        QCOMPARE(d.window->cropFrame(), QRect(20, 20, 180, 130));
        QVERIFY(d.pin().crop.isEmpty());
        d.doubleClick(QPoint(100, 100));
        QCOMPARE(d.pin().crop, QRect(20, 20, 180, 130));
    }

    void hidingEndsTheCropping()
    {
        Desk d(QSize(200, 120));
        d.key(Qt::Key_T);
        d.window->setConcealed(true);  // a capture takes the pin away for a moment
        d.window->setConcealed(false);
        QVERIFY(!d.window->cropFrame().isEmpty());
        d.window->setWanted(false);
        QVERIFY(d.window->cropFrame().isEmpty());
    }
};

QTEST_MAIN(TestPinWindow)
#include "test_pin_window.moc"
