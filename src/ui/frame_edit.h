// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// A frame around a part of a picture that can be moved and resized: the selection of a capture
// and the crop of a pin. The frame is in pixels of the picture (left-closed, right-open) and
// never leaves it; `view` is where the whole picture is drawn.
#pragma once

#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QString>
#include <Qt>

class QPainter;

namespace pd::frame {

constexpr double kDragThreshold = 3.0;  // logical units: below this a press is a click

enum Edge { None = 0, Left = 1, Right = 2, Top = 4, Bottom = 8, Inside = 16 };

QPoint pixelAt(const QPointF &pos, const QRectF &view, const QSize &picture);
// What a press at `pos` takes hold of; `shown` is the frame as it is drawn.
int edgesAt(const QPointF &pos, const QRectF &shown);
Qt::CursorShape cursorFor(int edges);

QRect clamped(QRect frame, const QSize &picture);
QRect resized(const QRect &frame, int edges, const QPoint &to, const QSize &picture);
// Arrow keys: 1 pixel, with Ctrl 10; with Shift they change the size. False for any other key.
bool nudge(QRect *frame, int key, Qt::KeyboardModifiers modifiers, const QSize &picture);

// The line around it; with the eight handles when it can be changed.
void paint(QPainter &p, const QRectF &shown, bool handles);
void paintLabel(QPainter &p, const QRectF &label, const QString &text);
void paintSize(QPainter &p, const QRectF &label, const QSize &pixels);

}  // namespace pd::frame
