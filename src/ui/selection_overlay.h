// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Selection on ONE screen. It shows the frozen frame of that screen only, at that
// screen's own size, and reports the selection in image pixels of that frame.
#pragma once

#include "core/capture_types.h"

#include <QPointer>
#include <QScreen>
#include <QWidget>

class QScreen;

namespace pd {

class WindowBackend;

class SelectionOverlay : public QWidget
{
    Q_OBJECT
public:
    enum class State { Idle, Pressed, Dragging, Adjust, Moving, Resizing };

    SelectionOverlay(const ScreenFrame &frame, QScreen *screen, WindowBackend *backend, QWidget *parent = nullptr);

    void open();
    void clearSelection();  // another screen took over the selection
    void handleKey(int key, Qt::KeyboardModifiers modifiers);

    const ScreenFrame &frame() const { return m_frame; }
    QScreen *overlayScreen() const { return m_screen; }
    State state() const { return m_state; }
    QRect selectionPx() const { return m_sel; }
    QRectF viewRect() const;  // where the frame is drawn, in widget coordinates

signals:
    void selectionStarted();
    void committed(const QRect &px, bool copyOnly);
    void cancelRequested();
    void keyPressed(int key, Qt::KeyboardModifiers modifiers);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    enum Edge { None = 0, Left = 1, Right = 2, Top = 4, Bottom = 8, Inside = 16 };
    struct Chip {
        QRectF rect;
        QString text;
        int action = 0;  // 1 pin, 2 copy, 3 cancel
    };

    QPoint toPixel(const QPointF &pos) const;
    QRectF selectionView() const;
    int hitTest(const QPointF &pos) const;
    QList<Chip> toolbar() const;
    QRectF loupeRect() const;
    QRectF labelRect(const QRectF &sel) const;
    QRect decorRect() const;
    void refresh();
    void setState(State state);
    void updateCursor(const QPointF &pos);
    void nudge(int dx, int dy, bool resize);
    void clampSelection();
    void drawLoupe(QPainter &p);

    ScreenFrame m_frame;
    QPointer<QScreen> m_screen;
    WindowBackend *m_backend;
    State m_state = State::Idle;
    QRect m_sel;             // image pixels, left-closed right-open
    QRect m_selAtPress;
    QPointF m_anchor;        // press position
    QPointF m_cursor;
    bool m_hasCursor = false;
    int m_edges = None;
    QRect m_lastDecor;
};

}  // namespace pd
