// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// A box drawn on a pin to point something out. It belongs to the image and is measured in its
// pixels, so it stays on the same content when the pin is cropped, turned or zoomed.
#pragma once

#include "core/orientation.h"

#include <QImage>
#include <QList>
#include <QRect>
#include <QRectF>

class QPainter;

namespace pd {

struct Box {
    QRect rect;    // the outer edge; the line is inside, so that it is never cut off at the edge of the image
    int line = 3;  // how thick that line is

    bool operator==(const Box &) const = default;
    bool hasInside() const { return rect.width() > 2 * line && rect.height() > 2 * line; }
};

void paintBox(QPainter &p, const QRectF &outer, double line);

// Draws them on the picture that was made of this part of the image.
void paintBoxes(QImage *picture, const QList<Box> &boxes, const QRect &part, const Orientation &orientation);

}  // namespace pd
