// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Carries a layer surface with the pointer. The window itself stays where it was pressed and goes
// on receiving the pointer, so every position is relative to a place that does not change; a ghost
// window that takes no input shows its picture under the pointer until the button is released.
#pragma once

#include <QList>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QPointer>
#include <QScreen>
#include <QWidget>

#include <functional>

class QPainter;

namespace pd {

class WindowBackend;

using GhostList = QList<QPointer<QWidget>>;
void removeGhosts(GhostList ghosts);

class GhostDrag : public QObject
{
public:
    using Paint = std::function<void(QPainter &painter, double dpr)>;
    struct Traits {
        bool ofPanel = false;  // stays above the pins
        // Keeps a top-left position reachable on a screen of the given size.
        std::function<QPoint(const QPoint &pos, const QSize &screen)> clamp;
        std::function<Paint()> picture;  // asked for each new ghost
        std::function<void()> hidden;    // hidesWindow() has become true
    };
    struct Place {
        QScreen *screen = nullptr;
        QPoint pos;  // relative to the screen
    };

    GhostDrag(QWidget *window, WindowBackend *backend, Traits traits);
    ~GhostDrag() override;

    // The window is at posInScreen and is held at `grab`, a position inside it.
    void start(QScreen *screen, const QPoint &posInScreen, const QPointF &grab);
    void moveTo(const QPointF &posInWindow);
    bool active() const { return m_active; }
    // The ghost is on screen: the window paints nothing meanwhile.
    bool hidesWindow() const { return m_painted; }

    // Ends the drag and says where. The ghosts stay until one of these two is called:
    Place finish();
    void removeAll();
    // Hands over the one that stands at the final place, for the window that is about to appear there.
    GhostList take();

private:
    void updatePlace();
    void updateGhost();

    QWidget *m_window;
    WindowBackend *m_backend;
    Traits m_traits;
    bool m_active = false;
    bool m_scheduled = false;
    bool m_painted = false;
    QPointF m_origin;   // desktop position of the window
    QPointF m_grab;
    QPointF m_pointer;  // latest pointer position on the desktop
    QPointer<QScreen> m_screen;
    QPoint m_pos;
    QPointer<QWidget> m_ghost;
    QPointer<QScreen> m_ghostScreen;
    QPoint m_ghostPos;
    GhostList m_old;  // on screens the pointer has left; they go once the new one shows
};

}  // namespace pd
