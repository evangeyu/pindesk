// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "ui/ghost_drag.h"

#include "platform/window_backend.h"

#include <QGuiApplication>
#include <QPainter>
#include <QTimer>

#include <utility>

namespace pd {

namespace {
class Ghost : public QWidget
{
public:
    Ghost(GhostDrag::Paint picture, const QSize &size) : m_picture(std::move(picture))
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setFixedSize(size);
    }
    std::function<void()> firstPainted;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(rect(), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        m_picture(p, devicePixelRatioF());
        if (firstPainted) {
            // After this paint has been handed to the compositor.
            QTimer::singleShot(0, this, std::exchange(firstPainted, {}));
        }
    }

private:
    GhostDrag::Paint m_picture;
};
}  // namespace

void removeGhosts(GhostList ghosts)
{
    for (const QPointer<QWidget> &ghost : std::as_const(ghosts))
        delete ghost;
}

GhostDrag::GhostDrag(QWidget *window, WindowBackend *backend, Traits traits)
    : m_window(window), m_backend(backend), m_traits(std::move(traits))
{
}

GhostDrag::~GhostDrag()
{
    removeAll();
}

void GhostDrag::start(QScreen *screen, const QPoint &posInScreen, const QPointF &grab)
{
    removeAll();
    m_active = true;
    m_origin = QPointF(screen->geometry().topLeft() + posInScreen);
    m_grab = grab;
    m_pointer = m_origin + grab;
    m_screen = screen;
    m_pos = posInScreen;
}

void GhostDrag::moveTo(const QPointF &posInWindow)
{
    m_pointer = m_origin + posInWindow;
    // Only the latest position counts. When events come in faster than the ghost can be drawn,
    // all that are waiting are taken in first and the ghost moves once.
    if (m_scheduled)
        return;
    m_scheduled = true;
    QMetaObject::invokeMethod(this, [this] {
        m_scheduled = false;
        if (m_active)
            updateGhost();
    }, Qt::QueuedConnection);
}

void GhostDrag::updatePlace()
{
    if (QScreen *under = QGuiApplication::screenAt(m_pointer.toPoint()))
        m_screen = under;
    if (!m_screen)
        return;
    const QRect geometry = m_screen->geometry();
    m_pos = m_traits.clamp((m_pointer - m_grab).toPoint() - geometry.topLeft(), geometry.size());
}

void GhostDrag::updateGhost()
{
    updatePlace();
    if (!m_screen)
        return;
    if (m_ghost && m_ghostScreen == m_screen) {
        if (m_ghostPos != m_pos) {
            m_ghostPos = m_pos;
            m_backend->movePin(m_ghost, m_ghostScreen, m_ghostPos);
            m_ghost->repaint();  // the new place takes effect with the next commit of the surface
        }
        return;
    }
    // A layer surface belongs to one screen, so each screen the pointer enters gets its own
    // ghost. The previous picture stays until the new one is on screen.
    auto *ghost = new Ghost(m_traits.picture(), m_window->size());
    if (!m_backend->prepareGhost(ghost, m_screen, m_pos, m_traits.ofPanel)) {
        delete ghost;  // without a ghost the window simply jumps to its new place at the end
        return;
    }
    if (m_ghost)
        m_old.append(m_ghost);
    ghost->firstPainted = [this, self = QPointer<GhostDrag>(this), ghost] {
        // The ghost may outlive this drag.
        if (!self || m_ghost != ghost)
            return;
        m_painted = true;
        m_traits.hidden();
        removeGhosts(std::exchange(m_old, {}));
    };
    m_ghost = ghost;
    m_ghostScreen = m_screen;
    m_ghostPos = m_pos;
    ghost->show();
}

GhostDrag::Place GhostDrag::finish()
{
    updatePlace();
    m_active = false;
    m_painted = false;
    if (m_ghost)
        static_cast<Ghost *>(m_ghost.data())->firstPainted = {};
    return {m_screen, m_pos};
}

void GhostDrag::removeAll()
{
    removeGhosts(std::exchange(m_old, {}));
    delete m_ghost;
}

GhostList GhostDrag::take()
{
    GhostList taken;
    // After a very quick throw the ghost may still be on the previous screen, or not exist yet.
    if (m_ghost && m_ghostScreen == m_screen) {
        if (m_ghostPos != m_pos) {
            m_backend->movePin(m_ghost, m_ghostScreen, m_pos);
            m_ghost->repaint();
        }
        taken.append(std::exchange(m_ghost, {}));
    }
    removeAll();
    return taken;
}

}  // namespace pd
