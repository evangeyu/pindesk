// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Cropping a pin inside its own window: a frame over the picture with everything outside it dark.
// This holds the frame and what the mouse and the keys do to it; the pin does the rest.
#pragma once

#include "ui/pin_edit.h"

#include <QRect>
#include <QSize>

namespace pd {

class PinCrop : public PinEdit
{
public:
    explicit PinCrop(const QSize &picture);  // starts with a frame around all of it

    QRect frame() const { return m_frame; }  // pixels of the picture
    bool isWhole() const { return m_frame == QRect(QPoint(0, 0), m_picture); }

    void press(const QPointF &pos, const QRectF &view) override;
    void moveTo(const QPointF &pos, const QRectF &view) override;
    bool release() override;
    void key(int key, Qt::KeyboardModifiers modifiers) override;  // the arrows
    Qt::CursorShape cursorAt(const QPointF &pos, const QRectF &view) const override;
    void paint(QPainter &p, const QRectF &view) const override;

private:
    enum class Held { Nothing, Edges, Frame, New };
    Held heldAt(const QPointF &pos, const QRectF &view, int *edges = nullptr) const;

    QSize m_picture;
    QRect m_frame;
    Held m_held = Held::Nothing;
    int m_edges = 0;  // frame::Edge
    bool m_moved = false;
    QRect m_atPress;
    QPointF m_anchor;
};

}  // namespace pd
