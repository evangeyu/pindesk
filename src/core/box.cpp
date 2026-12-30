// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/box.h"

#include <QColor>
#include <QPainter>
#include <QPainterPath>

namespace pd {

void paintBox(QPainter &p, const QRectF &outer, double line)
{
    QPainterPath path;
    path.addRect(outer);
    if (outer.width() > 2 * line && outer.height() > 2 * line)
        path.addRect(outer.adjusted(line, line, -line, -line));  // odd-even fill leaves the inside clear
    p.fillPath(path, QColor(0xff, 0x3b, 0x30));
}

void paintBoxes(QImage *picture, const QList<Box> &boxes, const QRect &part, const Orientation &orientation)
{
    if (boxes.isEmpty())
        return;
    QPainter p(picture);
    for (const Box &box : boxes)
        paintBox(p, imageToPicture(box.rect, part, orientation), box.line);
}

}  // namespace pd
