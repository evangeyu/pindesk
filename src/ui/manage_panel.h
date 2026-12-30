// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// The management window: the entry point where there is no tray, the list of pins,
// and the place where "paste" works on desktops that only give the clipboard to a focused window.
//
// Pins stay above ordinary windows, so this one has to be above the pins. Where pins are layer
// surfaces it is one too, a layer higher. The desktop gives such a window no title bar and does
// not move or resize it; then it has its own (hasOwnFrame()).
#pragma once

#include "core/pin_manager.h"
#include "ui/ghost_drag.h"

#include <QHash>
#include <QPixmap>
#include <QPointer>
#include <QScreen>
#include <QUuid>
#include <QWidget>

class QLabel;
class QListWidget;
class QPushButton;

namespace pd {

class ManagePanel : public QWidget
{
    Q_OBJECT
public:
    // `size` empty: the usual one. A panel with its own frame starts in the middle of `screen`
    // and belongs to it for good: on another screen it takes a new panel.
    ManagePanel(PinManager *pins, WindowBackend *backend, QScreen *screen, const QSize &size = QSize());

    bool hasOwnFrame() const { return m_ownFrame; }
    QScreen *panelScreen() const { return m_ownFrame ? m_screen.data() : screen(); }
    QRect placeInScreen() const;  // meaningless where windows do not learn their position
    void moveInScreen(const QPoint &topLeft);
    void placeOnScreen(QScreen *screen);

    void setStatusText(const QString &text);
    void requestPasteWhenActive();  // read the clipboard once this window has focus
    void refresh();  // merges the calls of one round; a hidden window waits until it is shown

signals:
    void captureRequested();
    void pasteRequested();
    void openFileRequested();
    void toggleAllRequested();
    void undoCloseRequested();
    void closePinRequested(const QUuid &id);
    void copyPinRequested(const QUuid &id);
    void savePinRequested(const QUuid &id);
    void revealPinRequested(const QUuid &id);
    void clearSessionRequested();
    // Carried to another screen. The ghosts cover the new panel until it is there.
    void droppedOnScreen(QScreen *screen, const QPoint &posInScreen, const pd::GhostList &ghosts);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QUuid selectedId() const;
    QPoint reachable(const QPoint &pos, const QSize &area) const;
    void onTitleMouse(QEvent *event);
    void onGripMouse(QEvent *event);
    void dropTitle();
    void cancelDrag();
    void fitScreen();
    void rebuild();
    QPixmap thumbnail(const QUuid &id, const QImage &image);
    void updateButtons();

    QPointer<PinManager> m_pins;
    WindowBackend *m_backend;
    QPointer<QScreen> m_screen;   // with its own frame: where it is
    QPoint m_pos;
    bool m_ownFrame = false;
    QWidget *m_title = nullptr;
    QWidget *m_grip = nullptr;    // the corner that changes the size
    QWidget *m_curtain = nullptr; // makes the window invisible while its ghost is carried
    QPixmap m_carried;            // what the ghost shows
    QPointF m_grab;
    QSize m_grabSize;
    bool m_pressed = false;
    GhostDrag m_drag;
    QListWidget *m_list = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_hint = nullptr;
    QPushButton *m_toggle = nullptr;
    QPushButton *m_undo = nullptr;
    QPushButton *m_copy = nullptr;
    QPushButton *m_save = nullptr;
    QPushButton *m_close = nullptr;
    bool m_pastePending = false;
    bool m_refreshPending = false;
    struct Thumbnail {
        qint64 of = 0;  // QImage::cacheKey() of the picture
        QPixmap pixmap;
    };
    QHash<QUuid, Thumbnail> m_thumbnails;
};

}  // namespace pd
