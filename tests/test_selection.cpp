// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// The selection overlay driven by synthetic input: what a drag on one screen
// turns into, in pixels of that screen's own frame.
#include "core/capture_types.h"
#include "ui/selection_overlay.h"
#include "ui/selection_session.h"

#include <QSignalSpy>
#include <QTest>

using namespace pd;

static ScreenFrame frame(const QString &name, int w, int h, double scale, const QColor &colour)
{
    ScreenFrame f;
    f.screenName = name;
    f.image = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
    f.image.fill(colour);
    f.logicalSize = QSizeF(w / scale, h / scale);
    f.screenGeometry = QRect(0, 0, int(std::ceil(w / scale)), int(std::ceil(h / scale)));
    return f;
}

static void drag(QWidget *w, QPoint from, QPoint to, Qt::KeyboardModifiers atRelease = Qt::NoModifier)
{
    QTest::mousePress(w, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(w, (from + to) / 2);
    QTest::mouseMove(w, to);
    QTest::mouseRelease(w, Qt::LeftButton, atRelease, to);
}

class TestSelection : public QObject
{
    Q_OBJECT
private slots:
    void dragOnAScaledScreenGivesFramePixels()
    {
        // 1280x800 pixels shown at scale 1.5: logical 853.33 x 533.33.
        SelectionOverlay overlay(frame(QStringLiteral("S"), 1280, 800, 1.5, Qt::darkGreen), nullptr, nullptr);
        overlay.resize(854, 534);
        overlay.show();
        QVERIFY(QTest::qWaitForWindowExposed(&overlay));
        QSignalSpy committed(&overlay, &SelectionOverlay::committed);
        drag(&overlay, QPoint(100, 100), QPoint(400, 300));
        QCOMPARE(committed.size(), 1);
        QCOMPARE(committed.first().at(0).toRect(), QRect(150, 150, 450, 300));
        QCOMPARE(committed.first().at(1).toBool(), false);
    }

    void dragInAnyDirectionGivesTheSameRect()
    {
        SelectionOverlay overlay(frame(QStringLiteral("S"), 800, 600, 1.0, Qt::darkBlue), nullptr, nullptr);
        overlay.resize(800, 600);
        overlay.show();
        QVERIFY(QTest::qWaitForWindowExposed(&overlay));
        QSignalSpy committed(&overlay, &SelectionOverlay::committed);
        drag(&overlay, QPoint(500, 400), QPoint(200, 100));
        QCOMPARE(committed.size(), 1);
        QCOMPARE(committed.first().at(0).toRect(), QRect(200, 100, 300, 300));
    }

    void aClickDoesNotCreateAPin()
    {
        SelectionOverlay overlay(frame(QStringLiteral("S"), 800, 600, 1.0, Qt::darkBlue), nullptr, nullptr);
        overlay.resize(800, 600);
        overlay.show();
        QVERIFY(QTest::qWaitForWindowExposed(&overlay));
        QSignalSpy committed(&overlay, &SelectionOverlay::committed);
        QSignalSpy cancelled(&overlay, &SelectionOverlay::cancelRequested);
        QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(300, 300));
        // A press with a movement below the threshold is still a click.
        QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(300, 300));
        QTest::mouseMove(&overlay, QPoint(301, 301));
        QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(301, 301));
        QCOMPARE(committed.size(), 0);
        QCOMPARE(cancelled.size(), 0);
        QCOMPARE(overlay.state(), SelectionOverlay::State::Idle);
    }

    void shiftOnReleaseEntersAdjustAndKeysWorkInFramePixels()
    {
        SelectionOverlay overlay(frame(QStringLiteral("S"), 1600, 1200, 2.0, Qt::darkRed), nullptr, nullptr);
        overlay.resize(800, 600);
        overlay.show();
        QVERIFY(QTest::qWaitForWindowExposed(&overlay));
        QSignalSpy committed(&overlay, &SelectionOverlay::committed);
        drag(&overlay, QPoint(100, 100), QPoint(300, 200), Qt::ShiftModifier);
        QCOMPARE(committed.size(), 0);
        QCOMPARE(overlay.state(), SelectionOverlay::State::Adjust);
        QCOMPARE(overlay.selectionPx(), QRect(200, 200, 400, 200));

        // Arrow keys move by one pixel of the source image, not by one logical unit.
        overlay.handleKey(Qt::Key_Right, Qt::NoModifier);
        overlay.handleKey(Qt::Key_Down, Qt::NoModifier);
        QCOMPARE(overlay.selectionPx(), QRect(201, 201, 400, 200));
        overlay.handleKey(Qt::Key_Left, Qt::ControlModifier);
        QCOMPARE(overlay.selectionPx(), QRect(191, 201, 400, 200));
        // Shift + arrow changes the size.
        overlay.handleKey(Qt::Key_Right, Qt::ShiftModifier);
        overlay.handleKey(Qt::Key_Up, Qt::ShiftModifier);
        QCOMPARE(overlay.selectionPx(), QRect(191, 201, 401, 199));
        // The selection cannot leave the frame.
        for (int i = 0; i < 400; ++i)
            overlay.handleKey(Qt::Key_Left, Qt::ControlModifier);
        QCOMPARE(overlay.selectionPx().left(), 0);

        overlay.handleKey(Qt::Key_C, Qt::ControlModifier);  // copy only
        QCOMPARE(committed.size(), 1);
        QCOMPARE(committed.first().at(1).toBool(), true);
        overlay.handleKey(Qt::Key_Return, Qt::NoModifier);  // pin
        QCOMPARE(committed.size(), 2);
        QCOMPARE(committed.last().at(0).toRect(), QRect(0, 201, 401, 199));
        QCOMPARE(committed.last().at(1).toBool(), false);
    }

    void adjustModeMovesAndResizesWithTheMouse()
    {
        SelectionOverlay overlay(frame(QStringLiteral("S"), 800, 600, 1.0, Qt::darkCyan), nullptr, nullptr);
        overlay.resize(800, 600);
        overlay.show();
        QVERIFY(QTest::qWaitForWindowExposed(&overlay));
        drag(&overlay, QPoint(100, 100), QPoint(300, 200), Qt::ShiftModifier);
        QCOMPARE(overlay.selectionPx(), QRect(100, 100, 200, 100));
        // Drag inside: the selection moves and keeps its size.
        drag(&overlay, QPoint(200, 150), QPoint(260, 190));
        QCOMPARE(overlay.selectionPx(), QRect(160, 140, 200, 100));
        // Drag the right edge.
        drag(&overlay, QPoint(360, 190), QPoint(420, 190));
        QCOMPARE(overlay.selectionPx(), QRect(160, 140, 260, 100));
        // Dragging towards the screen edge keeps width and height.
        drag(&overlay, QPoint(300, 190), QPoint(900, 700));
        QCOMPARE(overlay.selectionPx().size(), QSize(260, 100));
        QCOMPARE(overlay.selectionPx().bottomRight(), QPoint(799, 599));
        QCOMPARE(overlay.state(), SelectionOverlay::State::Adjust);
    }

    void escapeAndRightClickCancel()
    {
        SelectionOverlay overlay(frame(QStringLiteral("S"), 800, 600, 1.0, Qt::black), nullptr, nullptr);
        overlay.resize(800, 600);
        overlay.show();
        QVERIFY(QTest::qWaitForWindowExposed(&overlay));
        QSignalSpy cancelled(&overlay, &SelectionOverlay::cancelRequested);
        overlay.handleKey(Qt::Key_Escape, Qt::NoModifier);
        QCOMPARE(cancelled.size(), 1);
        QTest::mouseClick(&overlay, Qt::RightButton, Qt::NoModifier, QPoint(10, 10));
        QCOMPARE(cancelled.size(), 2);
        // In adjust mode the right button only drops the selection.
        drag(&overlay, QPoint(100, 100), QPoint(300, 200), Qt::ShiftModifier);
        QTest::mouseClick(&overlay, Qt::RightButton, Qt::NoModifier, QPoint(10, 10));
        QCOMPARE(cancelled.size(), 2);
        QCOMPARE(overlay.state(), SelectionOverlay::State::Idle);
        QVERIFY(overlay.selectionPx().isEmpty());
    }

    void sessionSkipsFramesWhoseScreenIsGone()
    {
        // The offscreen platform has one screen. A frame for a screen that does not exist
        // must not be shown on some other screen.
        const QString real = QGuiApplication::primaryScreen()->name();
        QList<ScreenFrame> frames{
            frame(real, 800, 600, 1.0, Qt::darkGreen),
            frame(QStringLiteral("no-such-screen"), 1280, 800, 1.5, Qt::darkRed),
        };
        SelectionSession session(frames, nullptr);
        QCOMPARE(session.start(), 1);
        QCOMPARE(session.overlays().size(), 1);
        QCOMPARE(session.overlays().first()->frame().screenName, real);
        QCOMPARE(session.overlays().first()->frame().image.size(), QSize(800, 600));
        QVERIFY(!session.notes().isEmpty());

        QSignalSpy picked(&session, &SelectionSession::picked);
        SelectionOverlay *overlay = session.overlays().first();
        overlay->resize(800, 600);
        QVERIFY(QTest::qWaitForWindowExposed(overlay));
        drag(overlay, QPoint(10, 10), QPoint(110, 60));
        QCOMPARE(picked.size(), 1);
        QCOMPARE(picked.first().at(1).toRect(), QRect(10, 10, 100, 50));
        session.close();
    }
};

QTEST_MAIN(TestSelection)
#include "test_selection.moc"
