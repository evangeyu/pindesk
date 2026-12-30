// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "ui/selection_overlay.h"

#include "core/geometry.h"
#include "core/i18n.h"
#include "core/shortcut_spec.h"
#include "platform/window_backend.h"
#include "ui/frame_edit.h"

#include <QCloseEvent>
#include <QLineF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>

#include <algorithm>

namespace pd {

namespace {
constexpr double kLoupeSize = 112.0;
constexpr double kLoupeGap = 18.0;
constexpr double kLoupeLabel = 22.0;
constexpr int kLoupeRadiusPx = 7;       // 15 x 15 source pixels
const QColor kAccent(0x39, 0x83, 0xff);
const QColor kChipBg(0x15, 0x24, 0x41, 235);
}  // namespace

SelectionOverlay::SelectionOverlay(const ScreenFrame &frame, QScreen *screen, WindowBackend *backend, QWidget *parent)
    : QWidget(parent), m_frame(frame), m_screen(screen), m_backend(backend)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
    if (m_backend)
        m_backend->prepareOverlay(this, screen);
}

void SelectionOverlay::open()
{
    if (m_backend)
        m_backend->showOverlay(this, m_screen);
    else
        show();
}

QRectF SelectionOverlay::viewRect() const
{
    return QRectF(QPointF(0, 0), m_frame.logicalSize);
}

QPoint SelectionOverlay::toPixel(const QPointF &pos) const
{
    return frame::pixelAt(pos, viewRect(), m_frame.image.size());
}

QRectF SelectionOverlay::selectionView() const
{
    if (m_sel.isEmpty())
        return {};
    return mapPixelsToView(m_sel, viewRect(), m_frame.image.size());
}

void SelectionOverlay::setState(State state)
{
    m_state = state;
    update();
}

void SelectionOverlay::clearSelection()
{
    m_sel = QRect();
    m_edges = frame::None;
    setState(State::Idle);
}

void SelectionOverlay::updateCursor(const QPointF &pos)
{
    if (m_state != State::Adjust) {
        setCursor(Qt::CrossCursor);
        return;
    }
    for (const Chip &chip : toolbar()) {
        if (chip.rect.contains(pos)) {
            setCursor(Qt::PointingHandCursor);
            return;
        }
    }
    setCursor(frame::cursorFor(frame::edgesAt(pos, selectionView())));
}

QList<SelectionOverlay::Chip> SelectionOverlay::toolbar() const
{
    QList<Chip> chips;
    const QRectF sel = selectionView();
    if (m_state != State::Adjust || sel.isEmpty())
        return chips;
    QFont f = font();
    f.setPixelSize(13);
    const QFontMetricsF fm(f);
    const QString texts[] = {i18n("Pin  Enter"), keyNames(i18n("Copy  Ctrl+C")), i18n("Cancel  Esc")};
    constexpr double h = 28, pad = 12, gap = 6;
    double total = 0;
    QList<double> widths;
    for (const QString &t : texts) {
        widths.append(fm.horizontalAdvance(t) + pad * 2);
        total += widths.last();
    }
    total += gap * 2;
    // Below the selection, else above, else inside; only the toolbar moves.
    double y = sel.bottom() + 8;
    if (y + h > height())
        y = sel.top() - 8 - h;
    if (y < 0)
        y = sel.bottom() - 8 - h;
    double x = std::clamp(sel.right() - total, 0.0, std::max(0.0, width() - total));
    for (int i = 0; i < 3; ++i) {
        chips.append({QRectF(x, y, widths.at(i), h), texts[i], i + 1});
        x += widths.at(i) + gap;
    }
    return chips;
}

QRectF SelectionOverlay::loupeRect() const
{
    QPointF topLeft = m_cursor + QPointF(kLoupeGap, kLoupeGap);
    if (topLeft.x() + kLoupeSize > width())
        topLeft.setX(m_cursor.x() - kLoupeGap - kLoupeSize);
    if (topLeft.y() + kLoupeSize + kLoupeLabel > height())
        topLeft.setY(m_cursor.y() - kLoupeGap - kLoupeSize - kLoupeLabel);
    return QRectF(topLeft, QSizeF(kLoupeSize, kLoupeSize + kLoupeLabel));
}

QRectF SelectionOverlay::labelRect(const QRectF &sel) const
{
    constexpr double w = 150, h = 22;
    double y = sel.top() - h - 4;
    if (y < 0)
        y = sel.top() + 4;
    const double x = std::clamp(sel.left(), 0.0, std::max(0.0, width() - w));
    return QRectF(x, y, w, h);
}

QRect SelectionOverlay::decorRect() const
{
    QRectF r;
    const QRectF sel = selectionView();
    if (!sel.isEmpty()) {
        r = sel.adjusted(-8, -8, 8, 8).united(labelRect(sel));
        for (const Chip &chip : toolbar())
            r = r.united(chip.rect);
    }
    if (m_state == State::Pressed || m_state == State::Dragging)
        r = r.united(QRectF(m_anchor, m_cursor).normalized().adjusted(-8, -8, 8, 8));
    if (m_hasCursor && m_state != State::Adjust)
        r = r.united(loupeRect());
    return r.toAlignedRect().adjusted(-2, -2, 2, 2);
}

void SelectionOverlay::refresh()
{
    const QRect now = decorRect();
    update(now.united(m_lastDecor));
    m_lastDecor = now;
}

void SelectionOverlay::handleKey(int key, Qt::KeyboardModifiers modifiers)
{
    if (key == Qt::Key_Escape) {
        emit cancelRequested();
        return;
    }
    if (m_state != State::Adjust || m_sel.isEmpty())
        return;
    if (frame::nudge(&m_sel, key, modifiers, m_frame.image.size())) {
        refresh();
        return;
    }
    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        emit committed(m_sel, false);
        break;
    case Qt::Key_C:
        if (modifiers & Qt::ControlModifier)
            emit committed(m_sel, true);
        break;
    default:
        break;
    }
}

void SelectionOverlay::keyPressEvent(QKeyEvent *event)
{
    // Keyboard focus may sit on another screen's overlay; the session routes keys.
    emit keyPressed(event->key(), event->modifiers());
    event->accept();
}

void SelectionOverlay::leaveEvent(QEvent *)
{
    if (m_state == State::Idle || m_state == State::Adjust) {
        m_hasCursor = false;
        refresh();
    }
}

void SelectionOverlay::mousePressEvent(QMouseEvent *event)
{
    const QPointF pos = event->position();
    m_cursor = pos;
    m_hasCursor = true;
    if (event->button() == Qt::RightButton) {
        if (m_state == State::Adjust)
            clearSelection();
        else
            emit cancelRequested();
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;

    if (m_state == State::Adjust) {
        for (const Chip &chip : toolbar()) {
            if (!chip.rect.contains(pos))
                continue;
            if (chip.action == 1)
                emit committed(m_sel, false);
            else if (chip.action == 2)
                emit committed(m_sel, true);
            else
                emit cancelRequested();
            return;
        }
        const int hit = frame::edgesAt(pos, selectionView());
        if (hit != frame::None) {
            m_anchor = pos;
            m_selAtPress = m_sel;
            m_edges = hit;
            setState(hit == frame::Inside ? State::Moving : State::Resizing);
            return;
        }
    }

    emit selectionStarted();
    m_anchor = pos;
    m_sel = QRect();
    m_edges = frame::None;
    setState(State::Pressed);
}

void SelectionOverlay::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF pos = event->position();
    m_cursor = pos;
    m_hasCursor = true;
    const QSize image = m_frame.image.size();

    switch (m_state) {
    case State::Pressed:
        if (QLineF(m_anchor, pos).length() < frame::kDragThreshold)
            break;
        m_state = State::Dragging;
        [[fallthrough]];
    case State::Dragging:
        m_sel = mapRectToPixels(QRectF(m_anchor, pos), viewRect(), image);
        break;
    case State::Moving: {
        const QPoint from = toPixel(m_anchor);
        const QPoint to = toPixel(pos);
        m_sel = frame::clamped(m_selAtPress.translated(to - from), image);
        break;
    }
    case State::Resizing:
        m_sel = frame::resized(m_selAtPress, m_edges, toPixel(pos), image);
        break;
    case State::Idle:
    case State::Adjust:
        updateCursor(pos);
        break;
    }
    refresh();
}

void SelectionOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_cursor = event->position();
    switch (m_state) {
    case State::Dragging:
        m_sel = mapRectToPixels(QRectF(m_anchor, m_cursor), viewRect(), m_frame.image.size());
        if (m_sel.isEmpty()) {
            setState(State::Idle);
        } else if (event->modifiers() & Qt::ShiftModifier) {
            // Shift held on release: stay for fine adjustment instead of pinning at once.
            setState(State::Adjust);
            updateCursor(m_cursor);
        } else {
            emit committed(m_sel, false);
        }
        break;
    case State::Pressed:
        // A click without a drag never creates a pin.
        setState(State::Idle);
        break;
    case State::Moving:
    case State::Resizing:
        setState(State::Adjust);
        updateCursor(m_cursor);
        break;
    default:
        break;
    }
}

void SelectionOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && !m_sel.isEmpty() && frame::edgesAt(event->position(), selectionView()) == frame::Inside) {
        m_state = State::Adjust;
        emit committed(m_sel, false);
    }
}

void SelectionOverlay::drawLoupe(QPainter &p)
{
    const QRectF whole = loupeRect();
    const QRectF box(whole.topLeft(), QSizeF(kLoupeSize, kLoupeSize));
    const QSize image = m_frame.image.size();
    QPoint c = toPixel(m_cursor);
    c.setX(std::clamp(c.x(), 0, image.width() - 1));
    c.setY(std::clamp(c.y(), 0, image.height() - 1));

    const int n = kLoupeRadiusPx * 2 + 1;
    const double cell = kLoupeSize / n;
    const QRect want(c.x() - kLoupeRadiusPx, c.y() - kLoupeRadiusPx, n, n);
    const QRect have = want.intersected(QRect(QPoint(0, 0), image));
    p.fillRect(box, Qt::black);
    if (!have.isEmpty()) {
        const QRectF target(box.left() + (have.left() - want.left()) * cell, box.top() + (have.top() - want.top()) * cell,
                            have.width() * cell, have.height() * cell);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(target, m_frame.image, QRectF(have));
    }
    p.setPen(QPen(kAccent, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(box.left() + kLoupeRadiusPx * cell, box.top() + kLoupeRadiusPx * cell, cell, cell));
    p.setPen(QPen(Qt::white, 1));
    p.drawRect(box.adjusted(0.5, 0.5, -0.5, -0.5));

    const QRectF label(box.left(), box.bottom(), kLoupeSize, kLoupeLabel);
    p.fillRect(label, kChipBg);
    QFont f = font();
    f.setPixelSize(12);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(label, Qt::AlignCenter, QStringLiteral("%1, %2").arg(c.x()).arg(c.y()));
}

void SelectionOverlay::closeEvent(QCloseEvent *event)
{
    // Closed by the desktop (Alt+F4, its screen went away); the program itself only hides it.
    event->accept();
    emit cancelRequested();
}

void SelectionOverlay::paintEvent(QPaintEvent *event)
{
    QPainter p(this);
    const QRectF view = viewRect();
    // The widget can be a fraction of a unit larger than the frame on fractional scales.
    p.fillRect(event->rect(), Qt::black);
    p.setRenderHint(QPainter::SmoothPixmapTransform, !m_frame.exact);
    p.drawImage(view, m_frame.image);

    const QRectF sel = selectionView();
    QPainterPath dim;
    dim.addRect(QRectF(rect()));
    if (!sel.isEmpty())
        dim.addRect(sel);
    p.fillPath(dim, QColor(4, 12, 25, 120));  // odd-even fill leaves the selection clear

    QFont f = font();
    f.setPixelSize(13);
    p.setFont(f);

    if (!sel.isEmpty()) {
        frame::paint(p, sel, m_state == State::Adjust || m_state == State::Moving || m_state == State::Resizing);
        frame::paintSize(p, labelRect(sel), m_sel.size());
    }

    p.setRenderHint(QPainter::Antialiasing, true);
    for (const Chip &chip : toolbar()) {
        p.setPen(Qt::NoPen);
        p.setBrush(chip.action == 1 ? kAccent : kChipBg);
        p.drawRoundedRect(chip.rect, 6, 6);
        p.setPen(Qt::white);
        p.drawText(chip.rect, Qt::AlignCenter, chip.text);
    }

    if (m_state == State::Idle && m_sel.isEmpty()) {
        const QString hint = i18n("Drag to select, let go to pin  ·  hold Shift while letting go to adjust  ·  Esc or right click cancels");
        const QFontMetricsF fm(f);
        const double w = fm.horizontalAdvance(hint) + 28;
        const QRectF chip((width() - w) / 2, 18, w, 30);
        p.setPen(Qt::NoPen);
        p.setBrush(kChipBg);
        p.drawRoundedRect(chip, 8, 8);
        p.setPen(Qt::white);
        p.drawText(chip, Qt::AlignCenter, hint);
    }
    p.setRenderHint(QPainter::Antialiasing, false);

    if (m_hasCursor && m_state != State::Adjust && m_state != State::Moving && m_state != State::Resizing)
        drawLoupe(p);
}

}  // namespace pd
