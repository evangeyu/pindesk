// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "ui/frame_edit.h"

#include "core/geometry.h"
#include "core/i18n.h"

#include <QPainter>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pd::frame {

namespace {
constexpr double kEdgeZone = 6.0;
const QColor kAccent(0x39, 0x83, 0xff);
const QColor kLabel(0x15, 0x24, 0x41, 235);
}  // namespace

QPoint pixelAt(const QPointF &pos, const QRectF &view, const QSize &picture)
{
    if (view.isEmpty() || picture.isEmpty())
        return {};
    return QPoint(mapEdge(pos.x(), view.left(), view.width(), picture.width()),
                  mapEdge(pos.y(), view.top(), view.height(), picture.height()));
}

int edgesAt(const QPointF &pos, const QRectF &shown)
{
    if (shown.isEmpty() || !shown.adjusted(-kEdgeZone, -kEdgeZone, kEdgeZone, kEdgeZone).contains(pos))
        return None;
    // In a very small frame both edges are near: the nearer one counts.
    const auto side = [](double at, double low, double high, int lowEdge, int highEdge) -> int {
        const double toLow = std::abs(at - low);
        const double toHigh = std::abs(at - high);
        if (std::min(toLow, toHigh) > kEdgeZone)
            return None;
        return toLow <= toHigh ? lowEdge : highEdge;
    };
    const int edges = side(pos.x(), shown.left(), shown.right(), Left, Right) | side(pos.y(), shown.top(), shown.bottom(), Top, Bottom);
    return edges == None ? Inside : edges;
}

Qt::CursorShape cursorFor(int edges)
{
    if (edges == Inside)
        return Qt::SizeAllCursor;
    if (edges == (Left | Top) || edges == (Right | Bottom))
        return Qt::SizeFDiagCursor;
    if (edges == (Right | Top) || edges == (Left | Bottom))
        return Qt::SizeBDiagCursor;
    if (edges & (Left | Right))
        return Qt::SizeHorCursor;
    if (edges & (Top | Bottom))
        return Qt::SizeVerCursor;
    return Qt::CrossCursor;
}

QRect clamped(QRect frame, const QSize &picture)
{
    frame.setSize(frame.size().boundedTo(picture));
    frame.moveTo(std::clamp(frame.x(), 0, picture.width() - frame.width()), std::clamp(frame.y(), 0, picture.height() - frame.height()));
    return frame;
}

QRect resized(const QRect &frame, int edges, const QPoint &to, const QSize &picture)
{
    int left = frame.x();
    int right = frame.x() + frame.width();
    int top = frame.y();
    int bottom = frame.y() + frame.height();
    if (edges & Left)
        left = to.x();
    if (edges & Right)
        right = to.x();
    if (edges & Top)
        top = to.y();
    if (edges & Bottom)
        bottom = to.y();
    if (left > right)
        std::swap(left, right);
    if (top > bottom)
        std::swap(top, bottom);
    return clamped(QRect(left, top, std::max(1, right - left), std::max(1, bottom - top)), picture);
}

bool nudge(QRect *frame, int key, Qt::KeyboardModifiers modifiers, const QSize &picture)
{
    const int step = (modifiers & Qt::ControlModifier) ? 10 : 1;
    QPoint by;
    switch (key) {
    case Qt::Key_Left: by = {-step, 0}; break;
    case Qt::Key_Right: by = {step, 0}; break;
    case Qt::Key_Up: by = {0, -step}; break;
    case Qt::Key_Down: by = {0, step}; break;
    default: return false;
    }
    if (frame->isEmpty())
        return true;
    if (modifiers & Qt::ShiftModifier) {
        frame->setWidth(std::clamp(frame->width() + by.x(), 1, picture.width() - frame->x()));
        frame->setHeight(std::clamp(frame->height() + by.y(), 1, picture.height() - frame->y()));
    } else {
        *frame = clamped(frame->translated(by), picture);
    }
    return true;
}

void paint(QPainter &p, const QRectF &shown, bool handles)
{
    p.setPen(QPen(kAccent, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(shown);
    if (!handles)
        return;
    p.setBrush(Qt::white);
    constexpr double size = 3;
    const double xs[] = {shown.left(), shown.center().x(), shown.right()};
    const double ys[] = {shown.top(), shown.center().y(), shown.bottom()};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            if (i != 1 || j != 1)
                p.drawRect(QRectF(xs[i] - size, ys[j] - size, size * 2, size * 2));
        }
    }
}

void paintLabel(QPainter &p, const QRectF &label, const QString &text)
{
    p.setPen(Qt::NoPen);
    p.setBrush(kLabel);
    p.drawRoundedRect(label, 4, 4);
    p.setPen(Qt::white);
    p.drawText(label, Qt::AlignCenter, text);
}

void paintSize(QPainter &p, const QRectF &label, const QSize &pixels)
{
    paintLabel(p, label, i18n("%1 × %2 pixels").arg(pixels.width()).arg(pixels.height()));
}

}  // namespace pd::frame
