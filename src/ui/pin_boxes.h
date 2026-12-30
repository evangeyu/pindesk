// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Drawing boxes on a pin inside its own window. One of them can be selected; it has handles,
// and the keys act on it.
//
// Everything here is measured in the whole image, turned like the pin but not cropped. A box
// that reaches into the part that was cropped away therefore keeps its size.
#pragma once

#include "core/box.h"
#include "core/pin_manager.h"
#include "ui/pin_edit.h"

#include <QList>
#include <QSize>

namespace pd {

class PinBoxes : public PinEdit
{
public:
    explicit PinBoxes(const PinState &pin);

    const PinState &bare() const { return m_bare; }  // the pin without any box: what is drawn below them
    QList<Box> boxes() const;                        // as they are now, for PinState
    const QList<Box> &before() const { return m_before; }  // as they were at the start

    void press(const QPointF &pos, const QRectF &view) override;
    void moveTo(const QPointF &pos, const QRectF &view) override;
    bool release() override;
    void key(int key, Qt::KeyboardModifiers modifiers) override;  // arrows, Delete, Ctrl+Z
    Qt::CursorShape cursorAt(const QPointF &pos, const QRectF &view) const override;
    void paint(QPainter &p, const QRectF &view) const override;

private:
    struct Grip {
        int box = -1;   // none: a new one is drawn
        int edges = 0;  // frame::Edge
    };
    QRectF wholeView(const QRectF &view) const;
    QRectF shown(const Box &box, const QRectF &view) const;
    QPoint pixelAt(const QPointF &pos, const QRectF &view) const;
    Grip gripAt(const QPointF &pos, const QRectF &view) const;
    int innermostAt(const QPointF &pos, const QRectF &view) const;

    PinState m_bare;
    QList<Box> m_before;
    QSize m_whole;  // the whole image, turned
    QRect m_part;   // what the pin shows of it
    int m_line;     // of new boxes

    QList<Box> m_boxes;
    QList<QList<Box>> m_undo;  // oldest first
    int m_selected = -1;

    bool m_held = false;
    bool m_moved = false;
    Grip m_grip;
    int m_clicked = -1;  // what a click selects
    QRect m_atPress;
    QPointF m_anchor;
};

}  // namespace pd
