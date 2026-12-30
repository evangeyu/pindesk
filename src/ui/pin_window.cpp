// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "ui/pin_window.h"

#include "platform/window_backend.h"

#include <QActionGroup>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLineF>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QTimer>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace pd {

namespace {
constexpr double kDragThreshold = 4.0;
const QColor kAccent(0x39, 0x83, 0xff);

// Everything needed to draw a pin, detached from the window that shows it.
struct PinPicture {
    QImage image;  // shares its data with the pin
    QRectF source;
    QSizeF view;
    double opacity = 1.0;
    bool compact = false;
};

void drawPicture(QPainter &p, const PinPicture &picture, double dpr)
{
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.setOpacity(picture.opacity);
    const QRectF target(QPointF(0, 0), picture.view);
    // Crisp when one image pixel lands on one device pixel, smooth otherwise.
    const double ratio = picture.source.width() > 0 ? target.width() * dpr / picture.source.width() : 1.0;
    p.setRenderHint(QPainter::SmoothPixmapTransform, std::abs(ratio - 1.0) > 0.01);
    p.drawImage(target, picture.image, picture.source);
    p.setOpacity(1.0);
}

class PinGhost : public QWidget
{
public:
    PinGhost(PinPicture picture, const QSize &size) : m_picture(std::move(picture))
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
        drawPicture(p, m_picture, devicePixelRatioF());
        p.setPen(QPen(m_picture.compact ? kAccent : QColor(0, 0, 0, 150), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        if (firstPainted) {
            // After this paint has been handed to the compositor.
            QTimer::singleShot(0, this, std::exchange(firstPainted, {}));
        }
    }

private:
    PinPicture m_picture;
};

PinPicture pictureOf(const PinState &s, const CompactLayout &layout, const QSizeF &view, bool translucent)
{
    return {s.image, s.compact ? layout.sourcePx : QRectF(QPointF(0, 0), QSizeF(s.image.size())), view,
            translucent ? s.opacity : 1.0, s.compact};
}

// A smooth transform looks at four neighbouring pixels only. Below half size it skips the ones
// in between and small text falls apart, so there the picture is averaged down once and that
// copy is drawn. `cache` belongs to the pin; any change of size makes a new copy.
template<typename Reduced>
PinPicture reduced(PinPicture picture, double dpr, Reduced *cache)
{
    const double ratio = picture.source.width() > 0 ? picture.view.width() * dpr / picture.source.width() : 1.0;
    const QRect part = picture.source.toAlignedRect().intersected(picture.image.rect());
    if (ratio >= 0.5 || part.isEmpty()) {
        *cache = {};
        return picture;
    }
    const QSize size(std::max(1, int(std::lround(part.width() * ratio))), std::max(1, int(std::lround(part.height() * ratio))));
    if (cache->of != picture.image.cacheKey() || cache->part != part || cache->image.size() != size) {
        const QImage whole = part == picture.image.rect() ? picture.image : picture.image.copy(part);
        *cache = {whole.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), picture.image.cacheKey(), part};
    }
    const double sx = double(size.width()) / part.width();
    const double sy = double(size.height()) / part.height();
    picture.source = QRectF((picture.source.x() - part.x()) * sx, (picture.source.y() - part.y()) * sy,
                            picture.source.width() * sx, picture.source.height() * sy);
    picture.image = cache->image;
    return picture;
}
}  // namespace

PinWindow::PinWindow(PinManager *pins, const QUuid &id, WindowBackend *backend, QScreen *screen)
    : QWidget(nullptr), m_pins(pins), m_id(id), m_backend(backend), m_screen(screen)
{
    setAttribute(Qt::WA_TranslucentBackground);
    // The shipped KWin rule (ordinary-window mode) recognises pins by this title.
    setWindowTitle(QStringLiteral("PinDesk-Pin"));
    setAttribute(Qt::WA_ShowWithoutActivating);  // a new pin must not take focus from the editor
    setAttribute(Qt::WA_DeleteOnClose, false);
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);

    const PinState *s = state();
    m_backend->preparePin(this, screen, s ? s->pos : QPoint());
    applyGeometry();
    applyOpacity();
}

PinWindow::~PinWindow()
{
    delete m_ghost;
    for (const QPointer<QWidget> &ghost : m_oldGhosts + m_handover)
        delete ghost;
}

QScreen *PinWindow::pinScreen() const
{
    if (m_screen)
        return m_screen;
    return QGuiApplication::primaryScreen();
}

QRect PinWindow::screenBounds() const
{
    QScreen *s = pinScreen();
    return s ? QRect(QPoint(0, 0), s->geometry().size()) : QRect();
}

void PinWindow::applyGeometry()
{
    const PinState *s = state();
    if (!s)
        return;
    const QSizeF full = s->fullSize();
    if (s->compact) {
        m_layout = compactLayout(s->image.size(), full, s->compactAnchorPx, compactSize());
        m_viewSize = m_layout.windowSize;
    } else {
        m_layout = CompactLayout();
        m_viewSize = full;
    }
    const QSize window(std::max(1, int(std::ceil(m_viewSize.width() - 1e-6))),
                       std::max(1, int(std::ceil(m_viewSize.height() - 1e-6))));
    if (size() != window)
        setFixedSize(window);
    if (s->hasPos)
        m_backend->movePin(this, pinScreen(), s->pos);
    update();
}

void PinWindow::setWanted(bool visible)
{
    if (!visible) {
        finishDrag(true);
        endHandover();
        closeMenu();
    }
    m_wanted = visible;
    const bool show = m_wanted && (!m_concealed || m_backend->concealByTransparency());
    if (show != isVisible())
        setVisible(show);
}

void PinWindow::setConcealed(bool on)
{
    if (m_concealed == on)
        return;
    if (on) {
        finishDrag(true);  // a pin in the hand is put down first, so that nothing of it is captured
        endHandover();
        closeMenu();
    }
    m_concealed = on;
    if (m_backend->concealByTransparency()) {
        // Stay mapped and paint nothing: no close animation can end up in the frame. What
        // cannot be seen must not catch clicks either, e.g. those meant for a dialog below.
        if (QWindow *window = windowHandle())
            window->setFlag(Qt::WindowTransparentForInput, on);
        if (isVisible())
            repaint();
    } else {
        setWanted(m_wanted);
    }
}

void PinWindow::closeEvent(QCloseEvent *event)
{
    event->accept();  // refusing would also keep the whole program from ending
    finishDrag(true);
    endHandover();
    closeMenu();
    emit closedByDesktop(m_id);
}

void PinWindow::closeMenu()
{
    if (m_menu)
        m_menu->close();
}

void PinWindow::flash()
{
    m_flash = true;
    update();
    QTimer::singleShot(700, this, [this] {
        m_flash = false;
        update();
    });
}

void PinWindow::applyOpacity()
{
    const PinState *s = state();
    if (!s)
        return;
    // Wayland has no per-window opacity; there the image is painted translucent instead.
    if (!m_backend->concealByTransparency())
        setWindowOpacity(s->opacity);
    update();
}

bool PinWindow::buttonsVisible() const
{
    const PinState *s = state();
    return m_hover && s && !s->compact && !m_dragging && width() >= 64 && height() >= 28;
}

QRectF PinWindow::closeButtonRect() const
{
    return QRectF(width() - 22, 4, 18, 18);
}

QRectF PinWindow::menuButtonRect() const
{
    return QRectF(width() - 44, 4, 18, 18);
}

void PinWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(rect(), Qt::transparent);
    const PinState *s = state();
    if (m_concealed || m_ghostPainted || !s || s->image.isNull())
        return;
    if (!m_handover.isEmpty() && s->opacity < 1.0)
        return;  // two translucent copies on top of each other would look darker
    drawPicture(p, reduced(pictureOf(*s, m_layout, m_viewSize, m_backend->concealByTransparency()), devicePixelRatioF(), &m_reduced),
                devicePixelRatioF());

    p.setBrush(Qt::NoBrush);
    const QRectF border = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    if (m_flash) {
        p.setPen(QPen(kAccent, 2));
        p.drawRect(QRectF(rect()).adjusted(1, 1, -1, -1));
    } else if (s->compact) {
        p.setPen(QPen(kAccent, 1));
        p.drawRect(border);
    } else {
        p.setPen(QPen(QColor(0, 0, 0, m_hover ? 150 : 90), 1));
        p.drawRect(border);
    }

    if (buttonsVisible()) {
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF buttons[] = {menuButtonRect(), closeButtonRect()};
        for (const QRectF &b : buttons) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(20, 28, 46, 215));
            p.drawEllipse(b);
        }
        p.setPen(QPen(Qt::white, 1.4));
        const QRectF c = closeButtonRect().adjusted(5.5, 5.5, -5.5, -5.5);
        p.drawLine(c.topLeft(), c.bottomRight());
        p.drawLine(c.topRight(), c.bottomLeft());
        const QRectF m = menuButtonRect();
        for (int i = 0; i < 3; ++i) {
            const double y = m.top() + 5.5 + i * 3.5;
            p.drawLine(QPointF(m.left() + 5, y), QPointF(m.right() - 5, y));
        }
    }
}

void PinWindow::enterEvent(QEnterEvent *event)
{
    m_lastReported = event->position();  // fresh from the compositor
    m_posCorrection = false;
    m_hover = true;
    update();
}

void PinWindow::leaveEvent(QEvent *)
{
    m_hover = false;
    update();
}

void PinWindow::mousePressEvent(QMouseEvent *event)
{
    endHandover();
    if (event->button() != Qt::LeftButton)
        return;
    m_pressed = true;
    m_dragging = false;
    m_lastReported = event->position();
    m_grab = pointerPos(event->position());
}

void PinWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (event->position() != m_reportedPos)
        m_posCorrection = false;  // the pointer moved: this position is fresh
    m_lastReported = event->position();
    if (!m_pressed || !(event->buttons() & Qt::LeftButton))
        return;
    if (!m_dragging) {
        if (QLineF(m_grab, event->position()).length() < kDragThreshold)
            return;
        m_dragging = true;
        if (!m_backend->canPosition()) {
            // The desktop owns the position; let it move the window.
            m_pressed = false;
            m_dragging = false;
            if (QWindow *w = windowHandle())
                w->startSystemMove();
            return;
        }
        update();
    }
    dragTo(event);
}

void PinWindow::dragTo(QMouseEvent *event)
{
    const PinState *s = state();
    QScreen *screen = pinScreen();
    if (!s || !screen)
        return;
    const QPoint grab = m_grab.toPoint();

    if (m_backend->layerShell()) {
        if (!m_ghostDrag) {
            m_ghostDrag = true;
            m_dragOrigin = QPointF(screen->geometry().topLeft() + s->pos);
        }
        m_dragPointer = m_dragOrigin + event->position();
        // Only the latest position counts. When events come in faster than the ghost can be
        // drawn, all that are waiting are taken in first and the ghost moves once.
        if (!m_ghostScheduled) {
            m_ghostScheduled = true;
            QMetaObject::invokeMethod(this, [this] {
                m_ghostScheduled = false;
                if (m_ghostDrag)
                    updateGhost();
            }, Qt::QueuedConnection);
        }
        return;
    }

    // Ordinary positioned window: follow the pointer in desktop coordinates.
    const QPoint pointer = event->globalPosition().toPoint();
    QScreen *under = QGuiApplication::screenAt(pointer);
    if (!under)
        under = screen;
    const QPoint topLeft = pointer - grab;
    m_screen = under;
    m_pins->modify(m_id, [&](PinState &st) {
        st.screenName = under->name();
        st.pos = topLeft - under->geometry().topLeft();
        st.hasPos = true;
        st.screenSize = under->geometry().size();
    });
    m_backend->movePin(this, under, topLeft - under->geometry().topLeft());
}

void PinWindow::updateDropPlace()
{
    QScreen *under = QGuiApplication::screenAt(m_dragPointer.toPoint());
    if (!under)
        under = m_dropScreen ? m_dropScreen.data() : pinScreen();
    m_dropScreen = under;
    const QRect geometry = under ? under->geometry() : QRect();
    m_dropPos = clampTopLeft((m_dragPointer - m_grab).toPoint() - geometry.topLeft(), size(), QRect(QPoint(0, 0), geometry.size()),
                             kMinVisible);
}

void PinWindow::updateGhost()
{
    const PinState *s = state();
    updateDropPlace();
    if (!s || !m_dropScreen)
        return;
    if (m_ghost && m_ghostScreen == m_dropScreen) {
        if (m_ghostPos != m_dropPos) {
            m_ghostPos = m_dropPos;
            m_backend->movePin(m_ghost, m_ghostScreen, m_ghostPos);
            m_ghost->repaint();  // the new place takes effect with the next commit of the surface
        }
        return;
    }
    // A layer surface belongs to one screen, so each screen the pointer enters gets its own
    // ghost. The previous picture stays until the new one is on screen.
    if (m_ghost)
        m_oldGhosts.append(m_ghost);
    auto *ghost = new PinGhost(reduced(pictureOf(*s, m_layout, m_viewSize, true), devicePixelRatioF(), &m_reduced), size());
    ghost->firstPainted = [this, self = QPointer<PinWindow>(this), ghost] {
        // The ghost may linger for a moment after this window has gone.
        if (!self || m_ghost != ghost)
            return;
        m_ghostPainted = true;
        repaint();
        for (const QPointer<QWidget> &old : std::exchange(m_oldGhosts, {}))
            delete old;
    };
    m_ghost = ghost;
    m_ghostScreen = m_dropScreen;
    m_ghostPos = m_dropPos;
    m_backend->prepareGhost(ghost, m_ghostScreen, m_ghostPos);
    ghost->show();
}

// Puts the pin down where the pointer is. atOnce: nothing of the ghost may stay on screen.
void PinWindow::finishDrag(bool atOnce)
{
    if (!m_ghostDrag)
        return;
    updateDropPlace();
    m_ghostDrag = false;
    m_pressed = false;
    m_dragging = false;
    m_ghostPainted = false;
    QList<QPointer<QWidget>> ghosts = std::exchange(m_oldGhosts, {});
    ghosts.append(std::exchange(m_ghost, {}));
    for (const QPointer<QWidget> &ghost : std::as_const(ghosts)) {
        if (ghost)
            static_cast<PinGhost *>(ghost.data())->firstPainted = {};
    }

    const PinState *s = state();
    QScreen *screen = pinScreen();
    if (s && screen && m_dropScreen && m_dropScreen != screen) {
        // This view cannot change screens; a new one is made there and takes the ghost over.
        if (!atOnce)
            m_oldGhosts = std::exchange(ghosts, {});
        emit moveToScreenRequested(m_id, m_dropScreen->name(), m_dropPos, true);
    } else if (s && screen && m_dropScreen) {
        const QPoint before = s->pos;
        const QPoint pos = m_dropPos;
        m_pins->modify(m_id, [&](PinState &st) {
            st.pos = pos;
            st.hasPos = true;
            st.screenSize = screen->geometry().size();
        });
        surfaceMovedFrom(before);
        m_backend->movePin(this, screen, pos);
        repaint();
        m_backend->sync();  // the pin is in place before its ghost goes
    }
    for (const QPointer<QWidget> &ghost : std::as_const(ghosts))
        delete ghost;
}

QList<QPointer<QWidget>> PinWindow::takeGhosts()
{
    return std::exchange(m_oldGhosts, {});
}

void PinWindow::takeOverFrom(const QList<QPointer<QWidget>> &ghosts)
{
    if (ghosts.isEmpty())
        return;
    m_handover = ghosts;
    update();
    // KWin fades new windows in for 200 ms. Until that is over the ghost is what the user sees.
    QTimer::singleShot(200, this, &PinWindow::endHandover);
}

void PinWindow::endHandover()
{
    const QList<QPointer<QWidget>> ghosts = std::exchange(m_handover, {});
    if (ghosts.isEmpty())
        return;
    if (isVisible())
        repaint();
    m_backend->sync();  // the pin is painted before its ghost goes
    for (const QPointer<QWidget> &ghost : ghosts)
        delete ghost;
}

void PinWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const bool wasDragging = m_dragging;
    const bool wasPressed = m_pressed;
    if (wasDragging && m_backend->layerShell())
        finishDrag(false);
    else if (wasDragging && m_backend->canPosition())
        dragTo(event);
    m_pressed = false;
    m_dragging = false;
    if (m_suppressRelease) {
        m_suppressRelease = false;
        return;
    }
    if (wasDragging) {
        update();
        return;
    }
    if (wasPressed && buttonsVisible()) {
        const QPointF at = pointerPos(event->position());
        if (closeButtonRect().contains(at)) {
            emit closeRequested(m_id);
            return;
        }
        if (menuButtonRect().contains(at))
            showMenu(event->globalPosition().toPoint(), at);
    }
}

void PinWindow::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_pressed = false;
    m_dragging = false;
    m_suppressRelease = true;
    m_lastReported = event->position();
    const QPointF at = pointerPos(event->position());
    if (buttonsVisible() && (closeButtonRect().contains(at) || menuButtonRect().contains(at)))
        return;
    toggleCompact(at);
}

void PinWindow::toggleCompact(const QPointF &local)
{
    const PinState *s = state();
    if (!s || s->image.isNull())
        return;
    const QSize image = s->image.size();
    const QSizeF full = s->fullSize();
    const QRect bounds = screenBounds();
    const QPoint before = s->pos;

    if (!s->compact) {
        const QPointF anchorPx(local.x() / full.width() * image.width(), local.y() / full.height() * image.height());
        const CompactLayout layout = compactLayout(image, full, anchorPx, compactSize());
        if (layout.windowSize.width() >= full.width() && layout.windowSize.height() >= full.height())
            return;  // already as small as the compact view
        const QPoint pos = collapseTopLeft(s->pos, image, full, layout, anchorPx).toPoint();
        m_pins->modify(m_id, [&](PinState &st) {
            st.compact = true;
            st.compactAnchorPx = anchorPx;
            if (st.hasPos)
                st.pos = clampTopLeft(pos, layout.windowSize.toSize(), bounds, kMinVisible);
        });
    } else {
        // Expand around the same content point, wherever the small window has been dragged.
        const QPoint pos = expandTopLeft(s->pos, image, full, m_layout, s->compactAnchorPx).toPoint();
        m_pins->modify(m_id, [&](PinState &st) {
            st.compact = false;
            if (st.hasPos)
                st.pos = clampTopLeft(pos, full.toSize(), bounds, kMinVisible);
        });
    }
    surfaceMovedFrom(before);
    applyGeometry();
}

// A layer surface can move or resize under a pointer that rests. The compositor sends no new
// pointer position for that, and Qt keeps reporting the old one with every wheel and button event.
// These two keep track of where the pointer really is inside the pin until it moves again.
QPointF PinWindow::pointerPos(const QPointF &reported) const
{
    return (m_posCorrection && reported == m_reportedPos) ? m_actualPos : reported;
}

void PinWindow::surfaceMovedFrom(const QPoint &oldTopLeft)
{
    const PinState *s = state();
    if (!s || !m_backend->layerShell() || s->pos == oldTopLeft)
        return;
    m_actualPos = pointerPos(m_lastReported) + QPointF(oldTopLeft - s->pos);
    m_reportedPos = m_lastReported;
    m_posCorrection = true;
}

void PinWindow::setZoom(double zoom, const QPointF &anchorLocal)
{
    const PinState *s = state();
    if (!s || s->compact)
        return;
    zoom = std::clamp(zoom, PinState::kMinZoom, PinState::kMaxZoom);
    if (std::abs(zoom - s->zoom) < 1e-9)
        return;
    const QPoint before = s->pos;
    const QPointF topLeft = zoomTopLeft(s->pos, anchorLocal, s->zoom, zoom);
    const QSize newSize = (s->baseSize * zoom).toSize();
    const QRect bounds = screenBounds();
    m_pins->modify(m_id, [&](PinState &st) {
        st.zoom = zoom;
        if (st.hasPos)
            st.pos = clampTopLeft(topLeft.toPoint(), newSize, bounds, kMinVisible);
    });
    surfaceMovedFrom(before);
    applyGeometry();
}

void PinWindow::setOpacityValue(double opacity)
{
    opacity = std::clamp(opacity, PinState::kMinOpacity, 1.0);
    m_pins->modify(m_id, [&](PinState &st) { st.opacity = opacity; });
    applyOpacity();
}

void PinWindow::wheelEvent(QWheelEvent *event)
{
    const PinState *s = state();
    if (!s || m_ghostDrag)
        return;
    endHandover();
    // Some platforms turn Shift+wheel into a horizontal wheel.
    const QPoint delta = event->angleDelta();
    const int amount = delta.y() != 0 ? delta.y() : delta.x();
    if (amount == 0)
        return;
    const double steps = amount / 120.0;
    m_lastReported = event->position();
    if (event->modifiers() & Qt::ShiftModifier)
        setOpacityValue(s->opacity + 0.05 * steps);
    else
        setZoom(s->zoom * std::pow(1.1, steps), pointerPos(event->position()));  // about 10% per notch
    event->accept();
}

void PinWindow::keyPressEvent(QKeyEvent *event)
{
    if (m_ghostDrag) {
        if (event->key() != Qt::Key_Escape)
            return;  // e.g. a modifier pressed while carrying the pin
        finishDrag(true);
    }
    const PinState *s = state();
    if (!s)
        return;
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    if (event->key() == Qt::Key_Escape) {
        if (s->compact)
            toggleCompact(QPointF());
        else
            emit closeRequested(m_id);
    } else if (ctrl && event->key() == Qt::Key_C) {
        emit copyRequested(m_id, false);
    } else if (ctrl && event->key() == Qt::Key_S) {
        emit saveRequested(m_id);
    } else if (ctrl && event->key() == Qt::Key_0) {
        setZoom(1.0, QPointF(width() / 2.0, height() / 2.0));
    } else {
        QWidget::keyPressEvent(event);
    }
}

void PinWindow::contextMenuEvent(QContextMenuEvent *event)
{
    if (m_ghostDrag)
        return;
    showMenu(event->globalPos(), event->pos());
}

void PinWindow::showMenu(const QPoint &globalPos, const QPointF &local)
{
    const PinState *s = state();
    if (!s)
        return;
    // On the heap and watched: while the menu is open, a shortcut or a command may close this pin.
    auto *menu = new QMenu(this);
    m_menu = menu;
    QAction *copy = menu->addAction(QStringLiteral("复制\tCtrl+C"));
    QAction *copyClose = menu->addAction(QStringLiteral("复制并关闭"));
    QAction *save = menu->addAction(QStringLiteral("另存为…\tCtrl+S"));
    menu->addSeparator();
    QAction *compact = menu->addAction(s->compact ? QStringLiteral("展开\t双击") : QStringLiteral("收起到这一处\t双击"));
    QAction *reset = menu->addAction(QStringLiteral("还原大小\tCtrl+0"));
    reset->setEnabled(!s->compact && std::abs(s->zoom - 1.0) > 1e-9);
    QMenu *opacity = menu->addMenu(QStringLiteral("透明度"));
    const int levels[] = {100, 85, 70, 50, 30};
    QList<QAction *> opacityActions;
    for (int level : levels) {
        QAction *a = opacity->addAction(QStringLiteral("%1%").arg(level));
        a->setCheckable(true);
        a->setChecked(std::abs(s->opacity * 100 - level) < 2.5);
        a->setData(level);
        opacityActions.append(a);
    }
    QAction *beside = nullptr;
    QList<QAction *> screenActions;
    if (m_backend->canPosition()) {
        beside = menu->addAction(QStringLiteral("移到旁边"));
        const QList<QScreen *> screens = QGuiApplication::screens();
        if (screens.size() > 1) {
            QMenu *move = menu->addMenu(QStringLiteral("移到显示器"));
            for (QScreen *screen : screens) {
                QAction *a = move->addAction(screen->name());
                a->setData(screen->name());
                a->setEnabled(screen != pinScreen());
                screenActions.append(a);
            }
        }
    }
    menu->addSeparator();
    QAction *hideAll = menu->addAction(QStringLiteral("隐藏全部贴图"));
    QAction *close = menu->addAction(QStringLiteral("关闭\tEsc"));

    const QUuid id = m_id;
    const QPointer<PinWindow> self(this);
    QAction *chosen = menu->exec(globalPos);
    if (!self)
        return;  // the menu went with it
    menu->deleteLater();
    if (!chosen || !state())
        return;
    if (chosen == copy) {
        emit copyRequested(id, false);
    } else if (chosen == copyClose) {
        emit copyRequested(id, true);
    } else if (chosen == save) {
        emit saveRequested(id);
    } else if (chosen == compact) {
        toggleCompact(local);
    } else if (chosen == reset) {
        setZoom(1.0, local);
    } else if (opacityActions.contains(chosen)) {
        setOpacityValue(chosen->data().toInt() / 100.0);
    } else if (chosen == beside) {
        emit moveBesideRequested(id);
    } else if (screenActions.contains(chosen)) {
        emit moveToScreenRequested(id, chosen->data().toString(), QPoint(40, 40), false);
    } else if (chosen == hideAll) {
        emit hideAllRequested();
    } else if (chosen == close) {
        emit closeRequested(id);
    }
}

}  // namespace pd
