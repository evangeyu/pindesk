// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/geometry.h"

#include <algorithm>
#include <cmath>

namespace pd {

int mapEdge(double edge, double origin, double span, int pixels)
{
    if (!(span > 0) || pixels <= 0 || !std::isfinite(span) || !std::isfinite(edge) || !std::isfinite(origin))
        return 0;  // called from event handlers, where an exception would end the program
    const auto fraction = std::clamp((edge - origin) / span, 0.0, 1.0);
    return static_cast<int>(std::lround(fraction * pixels));
}

QRect mapRectToPixels(const QRectF &rect, const QRectF &view, const QSize &image)
{
    if (!(view.width() > 0) || !(view.height() > 0) || image.isEmpty())
        return {};
    const QRectF r = rect.normalized();
    const int left = mapEdge(r.left(), view.left(), view.width(), image.width());
    const int right = mapEdge(r.left() + r.width(), view.left(), view.width(), image.width());
    const int top = mapEdge(r.top(), view.top(), view.height(), image.height());
    const int bottom = mapEdge(r.top() + r.height(), view.top(), view.height(), image.height());
    if (right <= left || bottom <= top)
        return {};
    return QRect(left, top, right - left, bottom - top);
}

QRectF mapPixelsToView(const QRect &px, const QRectF &view, const QSize &image)
{
    if (image.isEmpty())
        return {};
    const double sx = view.width() / image.width();
    const double sy = view.height() / image.height();
    return QRectF(view.left() + px.x() * sx, view.top() + px.y() * sy, px.width() * sx, px.height() * sy);
}

QPointF zoomTopLeft(const QPointF &topLeft, const QPointF &anchorLocal, double oldScale, double newScale)
{
    if (!(oldScale > 0) || !(newScale > 0))
        return topLeft;
    // A = O + P*S stays fixed, so O' = A - P*S'.
    const QPointF content = anchorLocal / oldScale;
    return topLeft + anchorLocal - content * newScale;
}

CompactLayout compactLayout(const QSize &imagePx, const QSizeF &fullLogical, const QPointF &anchorPx,
                            const QSizeF &maxCompact)
{
    CompactLayout out;
    if (imagePx.isEmpty() || !(fullLogical.width() > 0) || !(fullLogical.height() > 0))
        return out;
    const double sx = fullLogical.width() / imagePx.width();   // logical units per image pixel
    const double sy = fullLogical.height() / imagePx.height();
    out.windowSize = QSizeF(std::min(maxCompact.width(), fullLogical.width()),
                            std::min(maxCompact.height(), fullLogical.height()));
    const QSizeF srcSize(out.windowSize.width() / sx, out.windowSize.height() / sy);
    double left = anchorPx.x() - srcSize.width() / 2;
    double top = anchorPx.y() - srcSize.height() / 2;
    left = std::clamp(left, 0.0, std::max(0.0, imagePx.width() - srcSize.width()));
    top = std::clamp(top, 0.0, std::max(0.0, imagePx.height() - srcSize.height()));
    out.sourcePx = QRectF(QPointF(left, top), srcSize);
    out.anchorInWindow = QPointF((anchorPx.x() - left) * sx, (anchorPx.y() - top) * sy);
    return out;
}

static QPointF anchorInFull(const QSize &imagePx, const QSizeF &fullLogical, const QPointF &anchorPx)
{
    if (imagePx.isEmpty())
        return {};
    return QPointF(anchorPx.x() * fullLogical.width() / imagePx.width(),
                   anchorPx.y() * fullLogical.height() / imagePx.height());
}

QPointF collapseTopLeft(const QPointF &fullTopLeft, const QSize &imagePx, const QSizeF &fullLogical,
                        const CompactLayout &layout, const QPointF &anchorPx)
{
    return fullTopLeft + anchorInFull(imagePx, fullLogical, anchorPx) - layout.anchorInWindow;
}

QPointF expandTopLeft(const QPointF &compactTopLeft, const QSize &imagePx, const QSizeF &fullLogical,
                      const CompactLayout &layout, const QPointF &anchorPx)
{
    return compactTopLeft + layout.anchorInWindow - anchorInFull(imagePx, fullLogical, anchorPx);
}

QPoint clampTopLeft(const QPoint &topLeft, const QSize &size, const QRect &bounds, int minVisible)
{
    if (bounds.isEmpty() || size.isEmpty())
        return topLeft;
    const int visX = std::min(minVisible, size.width());
    const int visY = std::min(minVisible, size.height());
    const int minX = bounds.left() - size.width() + visX;
    const int maxX = bounds.left() + bounds.width() - visX;
    const int minY = bounds.top() - size.height() + visY;
    const int maxY = bounds.top() + bounds.height() - visY;
    return QPoint(std::clamp(topLeft.x(), minX, std::max(minX, maxX)),
                  std::clamp(topLeft.y(), minY, std::max(minY, maxY)));
}

QPoint keepOnScreen(const QPoint &topLeft, const QSize &size, const QSize &screen)
{
    if (screen.isEmpty())
        return topLeft;
    const auto along = [](int at, int length, int room) { return std::clamp(at, std::min(0, room - length), std::max(0, room - length)); };
    return QPoint(along(topLeft.x(), size.width(), screen.width()), along(topLeft.y(), size.height(), screen.height()));
}

QPoint carryOver(const QPoint &topLeft, const QSize &size, const QSize &from, const QSize &to, int minVisible)
{
    if (from.isEmpty() || to.isEmpty() || from == to)
        return topLeft;
    const QPoint moved(int(std::lround(double(topLeft.x()) * to.width() / from.width())),
                       int(std::lround(double(topLeft.y()) * to.height() / from.height())));
    const bool wasWhole = QRect(QPoint(0, 0), from).contains(QRect(topLeft, size));
    if (wasWhole && size.width() <= to.width() && size.height() <= to.height())
        return keepOnScreen(moved, size, to);
    return clampTopLeft(moved, size, QRect(QPoint(0, 0), to), minVisible);
}

}  // namespace pd
