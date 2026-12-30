// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "ui/pin_crop.h"

#include "core/geometry.h"
#include "core/i18n.h"
#include "ui/frame_edit.h"

#include <QFontMetricsF>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <utility>

namespace pd {

PinCrop::PinCrop(const QSize &picture) : m_picture(picture), m_frame(QPoint(0, 0), picture) {}

// Beside the frame a new one is drawn. The same goes for the inside as long as the frame is around
// everything, because then there is no room to move it.
PinCrop::Held PinCrop::heldAt(const QPointF &pos, const QRectF &view, int *edges) const
{
    const int at = frame::edgesAt(pos, mapPixelsToView(m_frame, view, m_picture));
    if (edges)
        *edges = at;
    if (at == frame::None || (at == frame::Inside && isWhole()))
        return Held::New;
    return at == frame::Inside ? Held::Frame : Held::Edges;
}

void PinCrop::press(const QPointF &pos, const QRectF &view)
{
    m_held = heldAt(pos, view, &m_edges);
    m_moved = false;
    m_atPress = m_frame;
    m_anchor = pos;
}

void PinCrop::moveTo(const QPointF &pos, const QRectF &view)
{
    if (m_held == Held::Nothing)
        return;
    // A click, also each one of a double click, changes nothing.
    if (!m_moved && QLineF(m_anchor, pos).length() < frame::kDragThreshold)
        return;
    m_moved = true;
    const QPoint from = frame::pixelAt(m_anchor, view, m_picture);
    const QPoint to = frame::pixelAt(pos, view, m_picture);
    if (m_held == Held::Edges)
        m_frame = frame::resized(m_atPress, m_edges, to, m_picture);
    else if (m_held == Held::Frame)
        m_frame = frame::clamped(m_atPress.translated(to - from), m_picture);
    else
        m_frame = frame::resized(QRect(from, QSize(0, 0)), frame::Right | frame::Bottom, to, m_picture);
}

bool PinCrop::release()
{
    return std::exchange(m_held, Held::Nothing) != Held::Nothing && m_moved;
}

void PinCrop::key(int key, Qt::KeyboardModifiers modifiers)
{
    if (m_held == Held::Nothing)
        frame::nudge(&m_frame, key, modifiers, m_picture);
}

Qt::CursorShape PinCrop::cursorAt(const QPointF &pos, const QRectF &view) const
{
    int edges = 0;
    const Held held = heldAt(pos, view, &edges);
    return held == Held::New ? Qt::CrossCursor : frame::cursorFor(edges);
}

void PinCrop::paint(QPainter &p, const QRectF &view) const
{
    p.save();
    const QRectF shown = mapPixelsToView(m_frame, view, m_picture);
    QPainterPath outside;
    outside.addRect(view);
    outside.addRect(shown);
    p.fillPath(outside, QColor(4, 12, 25, 160));  // odd-even fill leaves the frame clear
    // The line stays visible where the frame touches the edge of the window.
    frame::paint(p, shown.intersected(view.adjusted(0.5, 0.5, -0.5, -0.5)), true);

    QFont font = p.font();
    font.setPixelSize(12);
    p.setFont(font);
    const QFontMetricsF metrics(font);
    const QSizeF label(metrics.horizontalAdvance(i18n("%1 × %2 pixels").arg(m_frame.width()).arg(m_frame.height())) + 16, 20);
    // Above the frame, else below it, else inside. A window too small for it goes without.
    if (label.width() <= view.width() && label.height() * 2 <= view.height()) {
        double y = shown.top() - 6 - label.height();
        if (y < view.top())
            y = shown.bottom() + 6;
        if (y + label.height() > view.bottom())
            y = std::max(shown.top(), view.top()) + 6;
        const double x = std::clamp(shown.left(), view.left(), view.right() - label.width());
        frame::paintSize(p, QRectF(QPointF(x, y), label), m_frame.size());
    }
    p.restore();
}

}  // namespace pd
