// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// How a pin shows its image: a part of it, mirrored and turned. All of this only rearranges
// pixels, so nothing gets blurred and the original can always be brought back.
//
// "Picture" is what the user sees, "image" the original. Both are measured in image pixels.
#pragma once

#include <QImage>
#include <QPointF>
#include <QRect>
#include <QSize>

namespace pd {

// Two values cover all eight orientations: first left and right are swapped, then it is turned.
struct Orientation {
    int rotation = 0;  // clockwise: 0, 90, 180 or 270
    bool mirrored = false;

    bool operator==(const Orientation &) const = default;
    bool isPlain() const { return rotation == 0 && !mirrored; }
    bool swapsAxes() const { return rotation == 90 || rotation == 270; }
};

// One more step, applied to what is seen now.
Orientation turnedClockwise(const Orientation &now);
Orientation flippedHorizontally(const Orientation &now);  // left and right
Orientation flippedVertically(const Orientation &now);    // top and bottom

// `part` is the part of the image that is shown, never empty.
QSize pictureSize(const QRect &part, const Orientation &orientation);
QPointF imageToPicture(const QPointF &point, const QRect &part, const Orientation &orientation);
QPointF pictureToImage(const QPointF &point, const QRect &part, const Orientation &orientation);
QRect imageToPicture(const QRect &rect, const QRect &part, const Orientation &orientation);
QRect pictureToImage(const QRect &rect, const QRect &part, const Orientation &orientation);

// Makes the picture out of the image.
QImage arranged(const QImage &image, const QRect &part, const Orientation &orientation);

}  // namespace pd
