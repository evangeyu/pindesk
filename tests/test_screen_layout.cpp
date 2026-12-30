// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/screen_layout.h"

#include <QTest>

using namespace pd;

class TestScreenLayout : public QObject
{
    Q_OBJECT
private slots:
    void singleScreenIsTheWholeImage()
    {
        const SplitResult r = splitDesktopImage(QSize(3840, 2160), {{QStringLiteral("DP-1"), QRect(0, 0, 2604, 1465), 1.475}});
        QCOMPARE(r.kind, SplitResult::Kind::PerScreen);
        QCOMPARE(r.slices.size(), 1);
        QCOMPARE(r.slices.first().sourcePx, QRect(0, 0, 3840, 2160));
    }

    void mixedScaleDeskAsKWinRendersIt()
    {
        // The development machine: 2560x1440 at 1.0 placed at (0,12), 3840x2160 at 1.475 at (2560,0).
        // KWin renders the workspace 5164x1465 at the larger scale: 7617x2161 pixels.
        const QList<ScreenInfo> screens{
            {QStringLiteral("DP-2"), QRect(0, 12, 2560, 1440), 1.0},
            {QStringLiteral("DP-1"), QRect(2560, 0, 2604, 1465), 1.475},
        };
        const SplitResult r = splitDesktopImage(QSize(7617, 2161), screens);
        QCOMPARE(r.kind, SplitResult::Kind::PerScreen);
        QCOMPARE(r.slices.size(), 2);
        QCOMPARE(r.slices.at(0).screenIndex, 0);
        QCOMPARE(r.slices.at(0).sourcePx, QRect(0, 18, 3776, 2124));     // 2560x1440 scaled by 1.475
        QCOMPARE(r.slices.at(1).screenIndex, 1);
        QCOMPARE(r.slices.at(1).sourcePx, QRect(3776, 0, 3841, 2161));
        // Every screen has its own piece and the pieces do not overlap.
        QVERIFY(!r.slices.at(0).sourcePx.intersects(r.slices.at(1).sourcePx));
    }

    void twoEqualScreensSideBySide()
    {
        const QList<ScreenInfo> screens{
            {QStringLiteral("A"), QRect(0, 0, 1920, 1080), 1.0},
            {QStringLiteral("B"), QRect(1920, 0, 1920, 1080), 1.0},
        };
        const SplitResult r = splitDesktopImage(QSize(3840, 1080), screens);
        QCOMPARE(r.kind, SplitResult::Kind::PerScreen);
        QCOMPARE(r.slices.at(0).sourcePx, QRect(0, 0, 1920, 1080));
        QCOMPARE(r.slices.at(1).sourcePx, QRect(1920, 0, 1920, 1080));
    }

    void secondaryScreenOnTheLeftWithNegativeCoordinates()
    {
        const QList<ScreenInfo> screens{
            {QStringLiteral("main"), QRect(0, 0, 1920, 1080), 1.0},
            {QStringLiteral("left"), QRect(-1280, 56, 1280, 1024), 1.0},
        };
        const SplitResult r = splitDesktopImage(QSize(3200, 1080), screens);
        QCOMPARE(r.kind, SplitResult::Kind::PerScreen);
        QCOMPARE(r.slices.at(0).sourcePx, QRect(1280, 0, 1920, 1080));
        QCOMPARE(r.slices.at(1).sourcePx, QRect(0, 56, 1280, 1024));
    }

    void stackedScreensWithAGap()
    {
        const QList<ScreenInfo> screens{
            {QStringLiteral("top"), QRect(0, 0, 1920, 1080), 1.0},
            {QStringLiteral("bottom"), QRect(320, 1180, 1280, 720), 1.0},  // 100 units of nothing in between
        };
        const SplitResult r = splitDesktopImage(QSize(1920, 1900), screens);
        QCOMPARE(r.kind, SplitResult::Kind::PerScreen);
        QCOMPARE(r.slices.at(1).sourcePx, QRect(320, 1180, 1280, 720));
    }

    void imageOfOnlyOneScreen()
    {
        const QList<ScreenInfo> screens{
            {QStringLiteral("A"), QRect(0, 0, 1920, 1080), 1.0},
            {QStringLiteral("B"), QRect(1920, 0, 1707, 960), 1.5},  // 2560x1440 pixels
        };
        const SplitResult r = splitDesktopImage(QSize(2560, 1440), screens);
        QCOMPARE(r.kind, SplitResult::Kind::SingleScreen);
        QCOMPARE(r.slices.size(), 1);
        QCOMPARE(r.slices.first().screenIndex, 1);
        QCOMPARE(r.slices.first().sourcePx, QRect(0, 0, 2560, 1440));
    }

    void singleScreenWhenQtRoundsTheScaleUp()
    {
        // Qt on Wayland says 2 for a screen that is really at 1.5 (logical 854x534, 1280x800 pixels).
        const QList<ScreenInfo> screens{
            {QStringLiteral("A"), QRect(0, 0, 1280, 800), 1.0, true},
            {QStringLiteral("B"), QRect(1280, 0, 854, 534), 2.0, true},
        };
        // 1280x800 is screen A at 1.0; for B it would mean 1.499, also possible: two candidates, no guess.
        QCOMPARE(splitDesktopImage(QSize(1280, 800), screens).kind, SplitResult::Kind::Unknown);
        // With different shapes there is one answer.
        const QList<ScreenInfo> distinct{
            {QStringLiteral("A"), QRect(0, 0, 1920, 1080), 1.0, true},
            {QStringLiteral("B"), QRect(1920, 0, 854, 534), 2.0, true},
        };
        const SplitResult r = splitDesktopImage(QSize(1280, 800), distinct);
        QCOMPARE(r.kind, SplitResult::Kind::SingleScreen);
        QCOMPARE(r.slices.first().screenIndex, 1);
        // A scale that the rounded value rules out is not accepted (0.75 for a "2" screen).
        QCOMPARE(splitDesktopImage(QSize(640, 400), distinct).kind, SplitResult::Kind::Unknown);
    }

    void neverGuesses()
    {
        // Two identical screens and an image the size of one: it could be either.
        const QList<ScreenInfo> twins{
            {QStringLiteral("A"), QRect(0, 0, 1920, 1080), 1.0},
            {QStringLiteral("B"), QRect(1920, 0, 1920, 1080), 1.0},
        };
        const SplitResult ambiguous = splitDesktopImage(QSize(1920, 1080), twins);
        QCOMPARE(ambiguous.kind, SplitResult::Kind::Unknown);
        QVERIFY(ambiguous.slices.isEmpty());
        QVERIFY(!ambiguous.reason.isEmpty());

        // An image that fits nothing.
        const SplitResult odd = splitDesktopImage(QSize(1000, 1000), twins);
        QCOMPARE(odd.kind, SplitResult::Kind::Unknown);

        QCOMPARE(splitDesktopImage(QSize(), twins).kind, SplitResult::Kind::Unknown);
        QCOMPARE(splitDesktopImage(QSize(100, 100), {}).kind, SplitResult::Kind::Unknown);
    }
};

QTEST_APPLESS_MAIN(TestScreenLayout)
#include "test_screen_layout.moc"
