// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Something done to a pin inside its own window, with the mouse and the keys, until Enter or Esc
// ends it: cropping it, or drawing boxes on it. The pin passes its events on and does the rest.
#pragma once

#include <QPointF>
#include <QRectF>
#include <Qt>

class QPainter;

namespace pd {

class PinEdit
{
public:
    virtual ~PinEdit() = default;

    // `view` is where the picture of the pin is drawn.
    virtual void press(const QPointF &pos, const QRectF &view) = 0;
    virtual void moveTo(const QPointF &pos, const QRectF &view) = 0;
    virtual bool release() = 0;  // whether something was dragged; if not, it was a click
    virtual void key(int key, Qt::KeyboardModifiers modifiers) = 0;
    virtual Qt::CursorShape cursorAt(const QPointF &pos, const QRectF &view) const = 0;
    virtual void paint(QPainter &p, const QRectF &view) const = 0;
};

}  // namespace pd
