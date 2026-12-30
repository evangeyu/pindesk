// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// One pin = one small borderless window. The window only views a PinState;
// moving, zooming, collapsing and transparency never change the image itself.
#pragma once

#include "core/geometry.h"
#include "core/pin_manager.h"

#include <QList>
#include <QPointer>
#include <QScreen>
#include <QWidget>

class QScreen;

class QMenu;

namespace pd {

class WindowBackend;

class PinWindow : public QWidget
{
    Q_OBJECT
public:
    static constexpr int kMinVisible = 24;     // part of a pin that must stay reachable
    static QSizeF compactSize() { return QSizeF(160, 80); }

    PinWindow(PinManager *pins, const QUuid &id, WindowBackend *backend, QScreen *screen);
    ~PinWindow() override;

    QUuid id() const { return m_id; }
    QScreen *pinScreen() const;
    void applyGeometry();            // size and position from the state
    void setWanted(bool visible);    // user-level show / hide
    void setConcealed(bool on);      // temporary, while a capture reads the screen
    bool isConcealed() const { return m_concealed; }
    bool isWanted() const { return m_wanted; }
    bool isShownToUser() const { return m_wanted && !m_concealed && isVisible(); }
    void flash();
    void closeMenu();
    // A pin dropped on another screen gets a new view there. The ghosts of the drag pass from
    // the old view to the new one, which removes them when it is on screen itself.
    QList<QPointer<QWidget>> takeGhosts();
    void takeOverFrom(const QList<QPointer<QWidget>> &ghosts);

signals:
    void closeRequested(const QUuid &id);
    void closedByDesktop(const QUuid &id);  // Alt+F4, a task bar, its screen went away; the window is gone already
    void copyRequested(const QUuid &id, bool closeAfter);
    void saveRequested(const QUuid &id);
    // dropped: the user carried the pin there, so its new view needs no attention mark.
    void moveToScreenRequested(const QUuid &id, const QString &screenName, const QPoint &posInScreen, bool dropped);
    void moveBesideRequested(const QUuid &id);
    void hideAllRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    const PinState *state() const { return m_pins ? m_pins->find(m_id) : nullptr; }
    QRect screenBounds() const;      // the pin's screen, in pin coordinates (origin 0,0)
    void dragTo(QMouseEvent *event);
    void updateDropPlace();          // m_dropScreen / m_dropPos from the latest pointer position
    void updateGhost();
    void finishDrag(bool atOnce);
    void endHandover();
    void toggleCompact(const QPointF &local);
    void setZoom(double zoom, const QPointF &anchorLocal);
    QPointF pointerPos(const QPointF &reported) const;
    void surfaceMovedFrom(const QPoint &oldTopLeft);
    void setOpacityValue(double opacity);
    void applyOpacity();
    void showMenu(const QPoint &globalPos, const QPointF &local);
    QRectF closeButtonRect() const;
    QRectF menuButtonRect() const;
    bool buttonsVisible() const;

    QPointer<PinManager> m_pins;
    QUuid m_id;
    WindowBackend *m_backend;
    QPointer<QScreen> m_screen;
    QPointer<QMenu> m_menu;
    QSizeF m_viewSize;               // exact logical size of the drawn image
    CompactLayout m_layout;
    struct Reduced {
        QImage image;
        qint64 of = 0;  // QImage::cacheKey() of the picture it was made from
        QRect part;     // ... and the part of it
    };
    Reduced m_reduced;               // what is drawn far below the picture's own size
    bool m_wanted = true;
    bool m_concealed = false;
    bool m_hover = false;
    bool m_flash = false;
    bool m_pressed = false;
    bool m_dragging = false;
    bool m_suppressRelease = false;  // the release that ends a double click
    QPointF m_grab;                  // press position inside the window

    // Dragging a layer surface. This window stays where it was pressed and goes on receiving the
    // pointer, so every position is relative to a place that does not change; a ghost window
    // that takes no input shows the picture under the pointer until the button is released.
    bool m_ghostDrag = false;
    bool m_ghostScheduled = false;
    bool m_ghostPainted = false;     // the ghost is on screen: this window paints nothing meanwhile
    QPointF m_dragOrigin;            // desktop position of this window while it is dragged
    QPointF m_dragPointer;           // latest pointer position on the desktop
    QPointer<QScreen> m_dropScreen;
    QPoint m_dropPos;
    QPointer<QWidget> m_ghost;
    QPointer<QScreen> m_ghostScreen;
    QPoint m_ghostPos;
    QList<QPointer<QWidget>> m_oldGhosts;  // on screens the pointer has left; go once the new one shows
    QList<QPointer<QWidget>> m_handover;   // of the view this one replaces

    bool m_posCorrection = false;
    QPointF m_lastReported;          // pointer position of the latest pointer event, as Qt gave it
    QPointF m_reportedPos;           // the reported position the correction applies to
    QPointF m_actualPos;             // ... and where the pointer really is
};

}  // namespace pd
