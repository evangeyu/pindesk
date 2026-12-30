// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Cuts one whole-desktop image into per-screen pieces.
// Used when the system can only return a single image (xdg-desktop-portal Screenshot).
#pragma once

#include <QList>
#include <QRect>
#include <QSize>
#include <QString>

namespace pd {

struct ScreenInfo {
    QString name;
    QRect geometry;  // logical
    double dpr = 1.0;
    // Qt on Wayland reports a fractional scale rounded up (1.5 -> 2): the real value is then
    // somewhere in (dpr - 1, dpr].
    bool dprRoundedUp = false;
};

struct FrameSlice {
    int screenIndex = -1;
    QRect sourcePx;  // part of the whole image that belongs to this screen
};

struct SplitResult {
    enum class Kind {
        PerScreen,     // every screen got its own piece
        SingleScreen,  // the image is one screen only; the others have no frame
        Unknown,       // the image cannot be related to the screens
    };
    Kind kind = Kind::Unknown;
    QList<FrameSlice> slices;
    QString reason;
};

// Never guesses: when the image does not match the layout the result is Unknown,
// and the caller must not show the image as if it were one screen.
SplitResult splitDesktopImage(const QSize &image, const QList<ScreenInfo> &screens);

}  // namespace pd
