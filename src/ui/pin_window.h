// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// One pin = one small borderless window. The window only views a PinState;
// moving, zooming, collapsing, cropping, turning, boxes and transparency never change the image itself.
#pragma once

#include "core/geometry.h"
#include "core/pin_manager.h"
#include "ui/ghost_drag.h"
#include "ui/pin_boxes.h"
#include "ui/pin_crop.h"

#include <QList>
#include <QPointer>
#include <QScreen>
#include <QWidget>

#include <memory>

class QScreen;

class QMenu;

namespace pd {

class WindowBackend;

class PinWindow : public QWidget
{
    Q_OBJECT
public:
    static constexpr int kMinVisible = 24;     // part of a pin that must stay reachable
    // How large a pin is drawn, folded or not, and the window that takes.
    struct View {
        QSizeF size;
        CompactLayout layout;  // folded only
        QSize window() const;
    };
    static View viewOf(const PinState &state);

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
    QRect cropFrame() const { return m_crop ? m_crop->frame() : QRect(); }  // empty: not being cropped
    bool isDrawingBoxes() const { return m_boxes != nullptr; }
    void closeMenu();
    // A pin dropped on another screen gets a new view there. The ghost of the drag passes from
    // the old view to the new one, which removes it when it is on screen itself.
    GhostList takeGhosts();
    void takeOverFrom(const GhostList &ghosts);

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
    GhostDrag::Paint ghostPicture();
    void finishDrag(bool atOnce);
    void endHandover();
    void toggleCompact(const QPointF &local);
    void setZoom(double zoom, const QPointF &anchorLocal);
    QPointF pointerPos(const QPointF &reported) const;
    void surfaceMovedFrom(const QPoint &oldTopLeft);
    void setOpacityValue(double opacity);
    void applyOpacity();
    QRectF viewRect() const { return QRectF(QPointF(0, 0), m_viewSize); }
    enum class Edit { Crop, Boxes };
    PinEdit *edit() const;           // the one that is going on, or null
    void startEdit(Edit what);
    bool releaseEdit();              // of the mouse button; whether it was a drag
    void endEdit(bool apply);
    void endCrop(bool apply);
    void endBoxes(bool keep);
    void editKey(QKeyEvent *event);
    void storeBoxes(const QList<Box> &boxes);
    void turn(Orientation (*step)(const Orientation &));
    void restorePicture();
    void rearrange(const PinState &next);
    void reshape(const PinState &next);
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
    bool m_confirms = false;         // the second press of a double click during an edit
    bool m_suppressMenu = false;     // the right click that ended an edit
    QPointF m_grab;                  // press position inside the window

    // At most one of them, while the pin is being cropped or drawn on.
    std::unique_ptr<PinCrop> m_crop;
    std::unique_ptr<PinBoxes> m_boxes;

    GhostDrag m_drag;                // of a layer surface
    GhostList m_forNextView;
    GhostList m_handover;            // of the view this one replaces

    bool m_posCorrection = false;
    QPointF m_lastReported;          // pointer position of the latest pointer event, as Qt gave it
    QPointF m_reportedPos;           // the reported position the correction applies to
    QPointF m_actualPos;             // ... and where the pointer really is
};

}  // namespace pd
