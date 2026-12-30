// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/orientation.h"

#include <QTransform>

namespace pd {

Orientation turnedClockwise(const Orientation &now)
{
    return {(now.rotation + 90) % 360, now.mirrored};
}

// A flip after a turn is the same as the flip first and the turn the other way round.
Orientation flippedHorizontally(const Orientation &now)
{
    return {(360 - now.rotation) % 360, !now.mirrored};
}

Orientation flippedVertically(const Orientation &now)
{
    return {(540 - now.rotation) % 360, !now.mirrored};
}

QSize pictureSize(const QRect &part, const Orientation &orientation)
{
    return orientation.swapsAxes() ? part.size().transposed() : part.size();
}

QPointF imageToPicture(const QPointF &point, const QRect &part, const Orientation &orientation)
{
    const double w = part.width();
    const double h = part.height();
    const double x = orientation.mirrored ? w - (point.x() - part.x()) : point.x() - part.x();
    const double y = point.y() - part.y();
    switch (orientation.rotation) {
    case 90:
        return {h - y, x};
    case 180:
        return {w - x, h - y};
    case 270:
        return {y, w - x};
    default:
        return {x, y};
    }
}

QPointF pictureToImage(const QPointF &point, const QRect &part, const Orientation &orientation)
{
    const double w = part.width();
    const double h = part.height();
    QPointF p = point;
    switch (orientation.rotation) {
    case 90:
        p = {point.y(), h - point.x()};
        break;
    case 180:
        p = {w - point.x(), h - point.y()};
        break;
    case 270:
        p = {w - point.y(), point.x()};
        break;
    default:
        break;
    }
    if (orientation.mirrored)
        p.setX(w - p.x());
    return p + QPointF(part.topLeft());
}

QRect imageToPicture(const QRect &rect, const QRect &part, const Orientation &orientation)
{
    const QPointF a = imageToPicture(QPointF(rect.topLeft()), part, orientation);
    const QPointF b = imageToPicture(QPointF(rect.x() + rect.width(), rect.y() + rect.height()), part, orientation);
    return QRectF(a, b).normalized().toRect();  // the corners are whole numbers
}

QRect pictureToImage(const QRect &rect, const QRect &part, const Orientation &orientation)
{
    const QPointF a = pictureToImage(QPointF(rect.topLeft()), part, orientation);
    const QPointF b = pictureToImage(QPointF(rect.x() + rect.width(), rect.y() + rect.height()), part, orientation);
    return QRectF(a, b).normalized().toRect();
}

QImage arranged(const QImage &image, const QRect &part, const Orientation &orientation)
{
    QImage out = part == image.rect() ? image : image.copy(part);
    if (orientation.mirrored)
        out = out.mirrored(true, false);
    // Quarter turns move whole pixels: Qt does them without a painter.
    if (orientation.rotation != 0)
        out = out.transformed(QTransform().rotate(orientation.rotation));
    return out;
}

}  // namespace pd
