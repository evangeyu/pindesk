// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "ui/pin_boxes.h"

#include "core/geometry.h"
#include "core/i18n.h"
#include "ui/frame_edit.h"

#include <QFontMetricsF>
#include <QLineF>
#include <QPainter>

#include <algorithm>
#include <cmath>

namespace pd {

namespace {
constexpr double kLine = 3.0;  // logical units, at the zoom a box is drawn at
constexpr int kThinnest = 2;   // pixels: still visible after zooming far in to draw it

int lineFor(const PinState &pin)
{
    const double units = pin.fullSize().width();
    return units > 0 ? std::max(kThinnest, int(std::lround(kLine * pin.pictureSize().width() / units))) : kThinnest;
}
}  // namespace

PinBoxes::PinBoxes(const PinState &pin)
    : m_bare(pin), m_before(pin.boxes), m_whole(pd::pictureSize(pin.image.rect(), pin.orientation)),
      m_part(imageToPicture(pin.part(), pin.image.rect(), pin.orientation)), m_line(lineFor(pin)), m_boxes(pin.boxes)
{
    m_bare.boxes.clear();
    for (Box &box : m_boxes)
        box.rect = imageToPicture(box.rect, pin.image.rect(), pin.orientation);
}

QList<Box> PinBoxes::boxes() const
{
    QList<Box> out = m_boxes;
    for (Box &box : out)
        box.rect = pictureToImage(box.rect, m_bare.image.rect(), m_bare.orientation);
    return out;
}

// Where the whole image would be drawn: larger than the window when the pin is cropped.
QRectF PinBoxes::wholeView(const QRectF &view) const
{
    const double x = view.width() / m_part.width();
    const double y = view.height() / m_part.height();
    return QRectF(view.left() - m_part.x() * x, view.top() - m_part.y() * y, m_whole.width() * x, m_whole.height() * y);
}

QRectF PinBoxes::shown(const Box &box, const QRectF &view) const
{
    return mapPixelsToView(box.rect, wholeView(view), m_whole);
}

// The pointer may leave the window during a drag, but a box is only drawn on what can be seen.
QPoint PinBoxes::pixelAt(const QPointF &pos, const QRectF &view) const
{
    const QPointF inside(std::clamp(pos.x(), view.left(), view.right()), std::clamp(pos.y(), view.top(), view.bottom()));
    return frame::pixelAt(inside, wholeView(view), m_whole);
}

// The line of any box can be pulled, the selected one first. Inside the selected box the pointer
// moves it. Everywhere else, also inside other boxes, it draws a new one.
PinBoxes::Grip PinBoxes::gripAt(const QPointF &pos, const QRectF &view) const
{
    const int ofSelected = m_selected >= 0 ? frame::edgesAt(pos, shown(m_boxes.at(m_selected), view)) : frame::None;
    if (ofSelected != frame::None && ofSelected != frame::Inside)
        return {m_selected, ofSelected};
    for (int i = int(m_boxes.size()) - 1; i >= 0; --i) {
        if (!m_boxes.at(i).rect.intersects(m_part))
            continue;  // cropped away
        const int edges = frame::edgesAt(pos, shown(m_boxes.at(i), view));
        if (edges != frame::None && edges != frame::Inside)
            return {i, edges};
    }
    return ofSelected == frame::Inside ? Grip{m_selected, frame::Inside} : Grip{};
}

int PinBoxes::innermostAt(const QPointF &pos, const QRectF &view) const
{
    const auto area = [this](int i) { return qint64(m_boxes.at(i).rect.width()) * m_boxes.at(i).rect.height(); };
    int found = -1;
    for (int i = 0; i < m_boxes.size(); ++i) {
        if (shown(m_boxes.at(i), view).contains(pos) && (found < 0 || area(i) <= area(found)))
            found = i;
    }
    return found;
}

void PinBoxes::press(const QPointF &pos, const QRectF &view)
{
    m_held = true;
    m_moved = false;
    m_anchor = pos;
    m_grip = gripAt(pos, view);
    if (m_grip.box >= 0) {
        m_atPress = m_boxes.at(m_grip.box).rect;
        // A click inside the selected box lets go of it, so that another one can be drawn there.
        m_clicked = m_grip.edges != frame::Inside ? m_grip.box : innermostAt(pos, view);
        if (m_grip.edges == frame::Inside && m_clicked == m_selected)
            m_clicked = -1;
    } else {
        m_atPress = QRect(pixelAt(pos, view), QSize(0, 0));
        m_clicked = innermostAt(pos, view);
    }
}

void PinBoxes::moveTo(const QPointF &pos, const QRectF &view)
{
    if (!m_held || (!m_moved && QLineF(m_anchor, pos).length() < frame::kDragThreshold))
        return;
    if (!m_moved) {
        m_moved = true;
        m_undo.append(m_boxes);
        if (m_grip.box < 0)
            m_boxes.append({m_atPress, m_line});
        m_selected = m_grip.box < 0 ? int(m_boxes.size()) - 1 : m_grip.box;
    }
    Box next = m_boxes.at(m_selected);
    const QPoint to = pixelAt(pos, view);
    if (m_grip.box < 0) {
        next.rect = frame::resized(m_atPress, frame::Right | frame::Bottom, to, m_whole);
    } else if (m_grip.edges == frame::Inside) {
        next.rect = frame::clamped(m_atPress.translated(to - pixelAt(m_anchor, view)), m_whole);
    } else {
        next.rect = frame::resized(m_atPress, m_grip.edges, to, m_whole);
        if (!next.hasInside())
            return;  // as small as it gets
    }
    m_boxes[m_selected] = next;
}

bool PinBoxes::release()
{
    if (!m_held)
        return false;
    m_held = false;
    if (!m_moved) {
        m_selected = m_clicked;
        return false;
    }
    // A new one that is nothing but line was not meant as a box.
    if (m_grip.box < 0 && !m_boxes.last().hasInside()) {
        m_boxes.removeLast();
        m_selected = -1;
    }
    if (m_boxes == m_undo.last())
        m_undo.removeLast();
    return true;
}

void PinBoxes::key(int key, Qt::KeyboardModifiers modifiers)
{
    if (m_held)
        return;
    if (key == Qt::Key_Z && (modifiers & Qt::ControlModifier)) {
        if (m_undo.isEmpty())
            return;
        m_boxes = m_undo.takeLast();
        if (m_selected >= m_boxes.size())
            m_selected = -1;
        return;
    }
    if (m_selected < 0)
        return;
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
        m_undo.append(m_boxes);
        m_boxes.removeAt(m_selected);
        m_selected = -1;
        return;
    }
    Box next = m_boxes.at(m_selected);
    if (!frame::nudge(&next.rect, key, modifiers, m_whole) || !next.hasInside() || next == m_boxes.at(m_selected))
        return;
    m_undo.append(m_boxes);
    m_boxes[m_selected] = next;
}

Qt::CursorShape PinBoxes::cursorAt(const QPointF &pos, const QRectF &view) const
{
    return frame::cursorFor(gripAt(pos, view).edges);
}

void PinBoxes::paint(QPainter &p, const QRectF &view) const
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const double unit = view.width() / m_part.width();
    for (const Box &box : m_boxes)
        paintBox(p, shown(box, view), box.line * unit);
    p.setRenderHint(QPainter::Antialiasing, false);
    if (m_selected >= 0)
        frame::paint(p, shown(m_boxes.at(m_selected), view), true);
    // Around all of it: the sign that the mouse draws now and does not move the pin.
    frame::paint(p, view.adjusted(0.5, 0.5, -0.5, -0.5), false);

    // Until something was drawn. A window too small for it goes without.
    if (m_undo.isEmpty()) {
        const QString hint = i18n("Drag to draw a box  ·  Enter keeps  ·  Esc discards");
        QFont font = p.font();
        font.setPixelSize(12);
        p.setFont(font);
        const QSizeF label(QFontMetricsF(font).horizontalAdvance(hint) + 20, 24);
        if (label.width() + 8 <= view.width() && label.height() * 3 <= view.height())
            frame::paintLabel(p, QRectF(QPointF(view.center().x() - label.width() / 2, view.bottom() - 8 - label.height()), label), hint);
    }
    p.restore();
}

}  // namespace pd
