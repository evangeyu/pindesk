// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "ui/pin_window.h"

#include "core/i18n.h"
#include "core/shortcut_spec.h"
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
constexpr QSizeF kCompactSize(160, 80);
const QColor kAccent(0x39, 0x83, 0xff);

// The same distance in both directions, so that a step and its reverse lead back to the same place.
QPoint rounded(const QPointF &by)
{
    return QPoint(int(std::lround(by.x())), int(std::lround(by.y())));
}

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

PinPicture pictureOf(const PinState &s, const CompactLayout &layout, const QSizeF &view, bool translucent)
{
    return {s.picture(), s.compact ? layout.sourcePx : QRectF(QPointF(0, 0), QSizeF(s.pictureSize())), view,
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
    : QWidget(nullptr), m_pins(pins), m_id(id), m_backend(backend), m_screen(screen),
      m_drag(this, backend,
             {false, [this](const QPoint &pos, const QSize &area) { return clampTopLeft(pos, size(), QRect(QPoint(0, 0), area), kMinVisible); },
              [this] { return ghostPicture(); }, [this] { repaint(); }})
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
    removeGhosts(m_forNextView);
    removeGhosts(m_handover);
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

QSize PinWindow::View::window() const
{
    return QSize(std::max(1, int(std::ceil(size.width() - 1e-6))), std::max(1, int(std::ceil(size.height() - 1e-6))));
}

PinWindow::View PinWindow::viewOf(const PinState &state)
{
    const QSizeF full = state.fullSize();
    if (!state.compact)
        return {full, {}};
    const CompactLayout layout = compactLayout(state.pictureSize(), full, state.compactAnchor(), kCompactSize);
    return {layout.windowSize, layout};
}

void PinWindow::applyGeometry()
{
    const PinState *s = state();
    if (!s)
        return;
    const View view = viewOf(*s);
    m_layout = view.layout;
    m_viewSize = view.size;
    const QSize window = view.window();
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
        endCrop(false);
        endBoxes(true);  // nobody said that they should go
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
        releaseEdit();  // the frame and the boxes are still there afterwards
        m_confirms = false;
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
    return m_hover && s && !s->compact && !m_dragging && !edit() && width() >= 64 && height() >= 28;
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
    if (m_concealed || m_drag.hidesWindow() || !s || s->image.isNull())
        return;
    if (!m_handover.isEmpty()) {
        // Two copies of a see-through picture on top of each other would look darker. So this
        // window comes up empty, and as soon as it is there it takes the ghost's place in one go.
        QTimer::singleShot(0, this, &PinWindow::endHandover);
        return;
    }
    const PinState &shown = m_boxes ? m_boxes->bare() : *s;
    drawPicture(p, reduced(pictureOf(shown, m_layout, m_viewSize, m_backend->concealByTransparency()), devicePixelRatioF(), &m_reduced),
                devicePixelRatioF());
    if (const PinEdit *now = edit()) {
        now->paint(p, viewRect());
        return;
    }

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
    m_suppressMenu = false;
    m_confirms = false;
    if (PinEdit *now = edit()) {
        m_lastReported = event->position();
        if (event->button() == Qt::RightButton) {
            endEdit(false);
            m_suppressMenu = true;
        } else if (event->button() == Qt::LeftButton) {
            now->press(pointerPos(event->position()), viewRect());
        }
        return;
    }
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
    if (PinEdit *now = edit()) {
        const QPointF at = pointerPos(event->position());
        if (event->buttons() & Qt::LeftButton) {
            now->moveTo(at, viewRect());
            update();
        } else {
            setCursor(now->cursorAt(at, viewRect()));
        }
        return;
    }
    if (!m_pressed || !(event->buttons() & Qt::LeftButton))
        return;
    if (!m_dragging) {
        if (QLineF(m_grab, event->position()).length() < kDragThreshold)
            return;
        m_dragging = true;
        if (!m_backend->canPosition(this)) {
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

    if (m_backend->layerShell(this)) {
        if (!m_drag.active())
            m_drag.start(screen, s->pos, m_grab);
        m_drag.moveTo(event->position());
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

GhostDrag::Paint PinWindow::ghostPicture()
{
    const PinState *s = state();
    if (!s)
        return [](QPainter &, double) {};
    const PinPicture picture = reduced(pictureOf(*s, m_layout, m_viewSize, true), devicePixelRatioF(), &m_reduced);
    return [picture, frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5)](QPainter &p, double dpr) {
        drawPicture(p, picture, dpr);
        p.setPen(QPen(picture.compact ? kAccent : QColor(0, 0, 0, 150), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(frame);
    };
}

// Puts the pin down where the pointer is. atOnce: nothing of the ghost may stay on screen.
void PinWindow::finishDrag(bool atOnce)
{
    if (!m_drag.active())
        return;
    const GhostDrag::Place place = m_drag.finish();
    m_pressed = false;
    m_dragging = false;

    const PinState *s = state();
    QScreen *screen = pinScreen();
    if (s && screen && place.screen && place.screen != screen) {
        // This view cannot change screens; a new one is made there and takes the ghost over.
        if (!atOnce)
            m_forNextView = m_drag.take();
        emit moveToScreenRequested(m_id, place.screen->name(), place.pos, true);
    } else if (s && screen && place.screen) {
        const QPoint before = s->pos;
        m_pins->modify(m_id, [&](PinState &st) {
            st.pos = place.pos;
            st.hasPos = true;
            st.screenSize = screen->geometry().size();
        });
        surfaceMovedFrom(before);
        m_backend->movePin(this, screen, place.pos);
        repaint();
        m_backend->sync();  // the pin is in place before its ghost goes
    }
    m_drag.removeAll();
}

GhostList PinWindow::takeGhosts()
{
    return std::exchange(m_forNextView, {});
}

void PinWindow::takeOverFrom(const GhostList &ghosts)
{
    if (ghosts.isEmpty())
        return;
    m_handover = ghosts;
    update();
    QTimer::singleShot(500, this, &PinWindow::endHandover);  // in case it is never painted
}

void PinWindow::endHandover()
{
    const GhostList ghosts = std::exchange(m_handover, {});
    if (ghosts.isEmpty())
        return;
    if (isVisible())
        repaint();
    removeGhosts(ghosts);  // sent together with the picture, so that no frame shows both or neither
}

void PinWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (edit()) {
        const bool dragged = releaseEdit();
        m_suppressRelease = false;
        if (std::exchange(m_confirms, false) && !dragged)
            endEdit(true);
        return;
    }
    const bool wasDragging = m_dragging;
    const bool wasPressed = m_pressed;
    if (wasDragging && m_backend->layerShell(this))
        finishDrag(false);
    else if (wasDragging && m_backend->canPosition(this))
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
    if (PinEdit *now = edit()) {
        // Not yet: a click and at once a drag from there also begin like this.
        now->press(pointerPos(event->position()), viewRect());
        m_confirms = true;
        return;
    }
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
    const QSize picture = s->pictureSize();
    const QSizeF full = s->fullSize();
    const QRect bounds = screenBounds();
    const QPoint before = s->pos;

    if (!s->compact) {
        const QPointF anchorPx(local.x() / full.width() * picture.width(), local.y() / full.height() * picture.height());
        const CompactLayout layout = compactLayout(picture, full, anchorPx, kCompactSize);
        if (layout.windowSize.width() >= full.width() && layout.windowSize.height() >= full.height())
            return;  // already as small as the compact view
        const QPoint pos = collapseTopLeft(s->pos, picture, full, layout, anchorPx).toPoint();
        m_pins->modify(m_id, [&](PinState &st) {
            st.compact = true;
            st.compactAnchorPx = pictureToImage(anchorPx, st.part(), st.orientation);
            if (st.hasPos)
                st.pos = clampTopLeft(pos, layout.windowSize.toSize(), bounds, kMinVisible);
        });
    } else {
        // Expand around the same content point, wherever the small window has been dragged.
        const QPoint pos = expandTopLeft(s->pos, picture, full, m_layout, s->compactAnchor()).toPoint();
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
    if (!s || !m_backend->layerShell(this) || s->pos == oldTopLeft)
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
    const QSize newSize = s->sizeAt(zoom).toSize();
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

PinEdit *PinWindow::edit() const
{
    if (m_crop)
        return m_crop.get();
    return m_boxes.get();
}

void PinWindow::startEdit(Edit what)
{
    const PinState *s = state();
    if (edit() || !s || s->image.isNull())
        return;
    endHandover();
    if (s->compact)
        toggleCompact(QPointF());
    m_pressed = false;
    if (what == Edit::Crop)
        m_crop = std::make_unique<PinCrop>(s->pictureSize());
    else
        m_boxes = std::make_unique<PinBoxes>(*s);
    if (!isActiveWindow())
        activateWindow();  // for Enter and Esc, when it was started from the menu
    setCursor(edit()->cursorAt(pointerPos(m_lastReported), viewRect()));
    update();
}

bool PinWindow::releaseEdit()
{
    if (!edit())
        return false;
    const bool dragged = edit()->release();
    if (m_boxes)
        storeBoxes(m_boxes->boxes());
    update();
    return dragged;
}

void PinWindow::endEdit(bool apply)
{
    endCrop(apply);
    endBoxes(apply);
}

void PinWindow::endCrop(bool apply)
{
    if (!m_crop)
        return;
    const std::unique_ptr<PinCrop> crop = std::move(m_crop);
    unsetCursor();
    update();
    const PinState *s = state();
    if (!apply || !s || crop->isWhole())
        return;
    PinState next = *s;
    next.crop = pictureToImage(crop->frame(), s->part(), s->orientation);
    // What is left does not move on the screen.
    const QPointF corner = mapPixelsToView(crop->frame(), viewRect(), s->pictureSize()).topLeft();
    next.pos = clampTopLeft(s->pos + rounded(corner), viewOf(next).window(), screenBounds(), kMinVisible);
    reshape(next);
}

void PinWindow::endBoxes(bool keep)
{
    if (!m_boxes)
        return;
    const std::unique_ptr<PinBoxes> drawn = std::move(m_boxes);
    unsetCursor();
    update();
    drawn->release();
    storeBoxes(keep ? drawn->boxes() : drawn->before());
}

// The pin gets every box as soon as it is drawn. So they are there whatever happens next: the
// picture is copied, all pins are hidden, a monitor goes away. Only Esc takes them back.
void PinWindow::storeBoxes(const QList<Box> &boxes)
{
    if (const PinState *s = state(); s && s->boxes != boxes)
        m_pins->modify(m_id, [&](PinState &st) { st.boxes = boxes; });
}

void PinWindow::editKey(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        endEdit(false);
    } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        endEdit(true);
    } else {
        edit()->key(event->key(), event->modifiers());
        if (m_boxes)
            storeBoxes(m_boxes->boxes());
        update();
    }
}

void PinWindow::turn(Orientation (*step)(const Orientation &))
{
    if (const PinState *s = state()) {
        PinState next = *s;
        next.orientation = step(s->orientation);
        rearrange(next);
    }
}

void PinWindow::restorePicture()
{
    if (const PinState *s = state()) {
        PinState next = *s;
        next.crop = {};
        next.orientation = {};
        next.boxes = {};
        rearrange(next);
    }
}

// What is in the middle of the window stays there. If that takes the pin beyond the edge of the
// screen, it moves back until all of it can be seen.
void PinWindow::rearrange(const PinState &next)
{
    const PinState *s = state();
    if (!s || s->image.isNull())
        return;
    const View view = viewOf(next);
    QPointF middle(view.size.width() / 2, view.size.height() / 2);  // where it is in the new window
    if (!s->compact) {
        const QSize now = s->pictureSize();
        const QSize then = next.pictureSize();
        const QPointF px = imageToPicture(pictureToImage(QPointF(now.width() / 2.0, now.height() / 2.0), s->part(), s->orientation),
                                          next.part(), next.orientation);
        middle = QPointF(px.x() * view.size.width() / then.width(), px.y() * view.size.height() / then.height());
    }
    PinState placed = next;
    placed.pos = s->pos + rounded(QPointF(m_viewSize.width() / 2, m_viewSize.height() / 2) - middle);
    if (view.window() != size())
        placed.pos = keepOnScreen(placed.pos, view.window(), screenBounds().size());
    reshape(placed);
}

// Takes over the crop, the orientation, the boxes and the place.
void PinWindow::reshape(const PinState &next)
{
    const QPoint before = state()->pos;
    m_pins->modify(m_id, [&](PinState &st) {
        st.crop = next.crop;
        st.orientation = next.orientation;
        st.boxes = next.boxes;
        if (st.hasPos)
            st.pos = next.pos;
    });
    surfaceMovedFrom(before);
    applyGeometry();
}

void PinWindow::wheelEvent(QWheelEvent *event)
{
    const PinState *s = state();
    if (!s || m_drag.active() || edit())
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
    if (m_drag.active()) {
        if (event->key() != Qt::Key_Escape)
            return;  // e.g. a modifier pressed while carrying the pin
        finishDrag(true);
    }
    const PinState *s = state();
    if (!s)
        return;
    const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
    const bool ctrl = modifiers & Qt::ControlModifier;
    // Boxes are part of the picture at once, so it can be copied and saved without Enter first.
    const bool takesPicture = ctrl && (event->key() == Qt::Key_C || event->key() == Qt::Key_S);
    if (edit() && !(m_boxes && takesPicture)) {
        editKey(event);
        return;
    }
    const bool once = !event->isAutoRepeat();  // a key held down does not spin the pin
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
    } else if (modifiers == Qt::NoModifier && event->key() == Qt::Key_B && once) {
        startEdit(Edit::Boxes);
    } else if (modifiers == Qt::NoModifier && event->key() == Qt::Key_T && once) {
        startEdit(Edit::Crop);
    } else if (modifiers == Qt::NoModifier && event->key() == Qt::Key_R && once) {
        turn(turnedClockwise);
    } else if (modifiers == Qt::AltModifier && event->key() == Qt::Key_H && once) {
        turn(flippedHorizontally);
    } else if (modifiers == Qt::AltModifier && event->key() == Qt::Key_V && once) {
        turn(flippedVertically);
    } else {
        QWidget::keyPressEvent(event);
    }
}

void PinWindow::contextMenuEvent(QContextMenuEvent *event)
{
    if (m_drag.active() || edit() || (std::exchange(m_suppressMenu, false) && event->reason() == QContextMenuEvent::Mouse))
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
    QAction *copy = menu->addAction(keyNames(i18n("Copy\tCtrl+C")));
    QAction *copyClose = menu->addAction(i18n("Copy and close"));
    QAction *save = menu->addAction(keyNames(i18n("Save as…\tCtrl+S")));
    menu->addSeparator();
    QAction *compact = menu->addAction(s->compact ? i18n("Unfold\tDouble click") : i18n("Fold around this point\tDouble click"));
    QAction *reset = menu->addAction(keyNames(i18n("Original size\tCtrl+0")));
    reset->setEnabled(!s->compact && std::abs(s->zoom - 1.0) > 1e-9);
    QMenu *opacity = menu->addMenu(i18n("Opacity"));
    const int levels[] = {100, 85, 70, 50, 30};
    QList<QAction *> opacityActions;
    for (int level : levels) {
        QAction *a = opacity->addAction(QStringLiteral("%1%").arg(level));
        a->setCheckable(true);
        a->setChecked(std::abs(s->opacity * 100 - level) < 2.5);
        a->setData(level);
        opacityActions.append(a);
    }
    menu->addSeparator();
    QAction *draw = menu->addAction(i18n("Draw boxes…\tB"));
    QAction *crop = menu->addAction(i18n("Crop…\tT"));
    QAction *turnRight = menu->addAction(i18n("Turn clockwise\tR"));
    QAction *flipH = menu->addAction(keyNames(i18n("Flip horizontally\tAlt+H")));
    QAction *flipV = menu->addAction(keyNames(i18n("Flip vertically\tAlt+V")));
    QAction *restore = s->isRearranged() || !s->boxes.isEmpty() ? menu->addAction(i18n("Restore the whole original picture")) : nullptr;
    menu->addSeparator();
    QAction *beside = nullptr;
    QList<QAction *> screenActions;
    if (m_backend->canPosition(this)) {
        beside = menu->addAction(i18n("Move aside"));
        const QList<QScreen *> screens = QGuiApplication::screens();
        if (screens.size() > 1) {
            QMenu *move = menu->addMenu(i18n("Move to monitor"));
            for (QScreen *screen : screens) {
                QAction *a = move->addAction(screen->name());
                a->setData(screen->name());
                a->setEnabled(screen != pinScreen());
                screenActions.append(a);
            }
        }
    }
    menu->addSeparator();
    QAction *hideAll = menu->addAction(i18n("Hide all pins"));
    QAction *close = menu->addAction(i18n("Close\tEsc"));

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
    } else if (chosen == draw) {
        startEdit(Edit::Boxes);
    } else if (chosen == crop) {
        startEdit(Edit::Crop);
    } else if (chosen == turnRight) {
        turn(turnedClockwise);
    } else if (chosen == flipH) {
        turn(flippedHorizontally);
    } else if (chosen == flipV) {
        turn(flippedVertically);
    } else if (chosen == restore) {
        restorePicture();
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
