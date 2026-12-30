// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// Pixel mapping shared by selection, zoom and compact view.
// Image pixels are the reference for cropping, copying and export.
#pragma once

#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QSizeF>

namespace pd {

// Maps one edge of a selection to an image pixel boundary.
// Intervals are left-closed and right-open: map both edges, then subtract.
// Throws std::invalid_argument when the geometry cannot be mapped.
int mapEdge(double edge, double origin, double span, int pixels);

// `view` is where the whole image is drawn, in the same coordinates as `rect`.
// Returns an empty rect when the selection has no pixels.
QRect mapRectToPixels(const QRectF &rect, const QRectF &view, const QSize &image);
QRectF mapPixelsToView(const QRect &px, const QRectF &view, const QSize &image);

// Zoom around a point under the pointer. `anchorLocal` is relative to the image top-left.
QPointF zoomTopLeft(const QPointF &topLeft, const QPointF &anchorLocal, double oldScale, double newScale);

// Compact view: a small window showing the part of the image around `anchorPx`
// at the current text size.
struct CompactLayout {
    QRectF sourcePx;         // visible part of the image
    QSizeF windowSize;       // logical size of the small window
    QPointF anchorInWindow;  // where the anchor point sits inside it
};
CompactLayout compactLayout(const QSize &imagePx, const QSizeF &fullLogical, const QPointF &anchorPx,
                            const QSizeF &maxCompact);
// Window top-left when collapsing so that the anchor point does not move on screen.
QPointF collapseTopLeft(const QPointF &fullTopLeft, const QSize &imagePx, const QSizeF &fullLogical,
                        const CompactLayout &layout, const QPointF &anchorPx);
// Image top-left when expanding again.
QPointF expandTopLeft(const QPointF &compactTopLeft, const QSize &imagePx, const QSizeF &fullLogical,
                      const CompactLayout &layout, const QPointF &anchorPx);

// Keeps at least `minVisible` units of the window inside `bounds` on each axis.
QPoint clampTopLeft(const QPoint &topLeft, const QSize &size, const QRect &bounds, int minVisible);

}  // namespace pd
