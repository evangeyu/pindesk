// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "ui/manage_panel.h"

#include "core/geometry.h"
#include "core/i18n.h"
#include "platform/window_backend.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace pd {

namespace {
constexpr int kTitleReach = 60;  // part of the title bar that must stay on the screen

// Covers everything below it with nothing: the window becomes invisible but stays there.
class Curtain : public QWidget
{
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(rect(), Qt::transparent);
    }
};

class Grip : public QWidget
{
public:
    explicit Grip(QWidget *parent) : QWidget(parent)
    {
        setFixedSize(16, 16);
        setCursor(Qt::SizeFDiagCursor);
        setToolTip(i18n("Drag to resize"));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(palette().color(QPalette::Mid), 1.2));
        for (int d : {4, 8, 12})
            p.drawLine(QPointF(width() - d, height() - 2), QPointF(width() - 2, height() - d));
    }
};
}  // namespace

ManagePanel::ManagePanel(PinManager *pins, WindowBackend *backend, QScreen *screen, const QSize &size)
    : QWidget(nullptr), m_pins(pins), m_backend(backend), m_screen(screen),
      m_drag(this, backend,
             {true, [this](const QPoint &pos, const QSize &area) { return reachable(pos, area); },
              [this]() -> GhostDrag::Paint {
                  return [picture = m_carried](QPainter &p, double) { p.drawPixmap(0, 0, picture); };
              },
              [this] {
                  m_curtain->setGeometry(rect());
                  m_curtain->raise();
                  m_curtain->show();
                  repaint();
              }})
{
    setWindowTitle(i18n("PinDesk · Manage pins"));

    auto *layout = new QVBoxLayout(this);
    m_title = new QWidget;
    auto *title = new QHBoxLayout(m_title);
    title->setContentsMargins(2, 0, 0, 0);
    auto *caption = new QLabel(windowTitle());
    QFont bold = caption->font();
    bold.setBold(true);
    caption->setFont(bold);
    caption->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *close = new QToolButton;
    close->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    close->setAutoRaise(true);
    close->setFocusPolicy(Qt::NoFocus);
    close->setToolTip(i18n("Close this window (Esc); the pins are not affected"));
    connect(close, &QToolButton::clicked, this, &QWidget::hide);
    title->addWidget(caption, 1);
    title->addWidget(close);
    m_title->installEventFilter(this);
    layout->addWidget(m_title);
    auto *top = new QHBoxLayout;
    auto *capture = new QPushButton(i18n("Capture and pin"));
    auto *paste = new QPushButton(i18n("Paste as pin"));
    auto *open = new QPushButton(i18n("Pin from file…"));
    m_toggle = new QPushButton;
    m_undo = new QPushButton(i18n("Undo close"));
    top->addWidget(capture);
    top->addWidget(paste);
    top->addWidget(open);
    top->addStretch(1);
    top->addWidget(m_toggle);
    top->addWidget(m_undo);
    layout->addLayout(top);

    m_hint = new QLabel;
    m_hint->setWordWrap(true);
    m_hint->hide();
    layout->addWidget(m_hint);

    m_list = new QListWidget;
    m_list->setViewMode(QListView::IconMode);
    m_list->setIconSize(QSize(132, 88));
    m_list->setGridSize(QSize(152, 124));
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(m_list, 1);

    auto *bottom = new QHBoxLayout;
    m_copy = new QPushButton(i18n("Copy"));
    m_save = new QPushButton(i18n("Save as…"));
    m_close = new QPushButton(i18n("Close this pin"));
    auto *clear = new QPushButton(i18n("Clear local session"));
    bottom->addWidget(m_copy);
    bottom->addWidget(m_save);
    bottom->addWidget(m_close);
    bottom->addStretch(1);
    bottom->addWidget(clear);
    layout->addLayout(bottom);

    m_status = new QLabel;
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont small = m_status->font();
    small.setPointSizeF(small.pointSizeF() * 0.9);
    m_status->setFont(small);
    layout->addWidget(m_status);

    connect(capture, &QPushButton::clicked, this, &ManagePanel::captureRequested);
    connect(paste, &QPushButton::clicked, this, &ManagePanel::pasteRequested);
    connect(open, &QPushButton::clicked, this, &ManagePanel::openFileRequested);
    connect(m_toggle, &QPushButton::clicked, this, &ManagePanel::toggleAllRequested);
    connect(m_undo, &QPushButton::clicked, this, &ManagePanel::undoCloseRequested);
    connect(clear, &QPushButton::clicked, this, &ManagePanel::clearSessionRequested);
    connect(m_copy, &QPushButton::clicked, this, [this] {
        if (const QUuid id = selectedId(); !id.isNull())
            emit copyPinRequested(id);
    });
    connect(m_save, &QPushButton::clicked, this, [this] {
        if (const QUuid id = selectedId(); !id.isNull())
            emit savePinRequested(id);
    });
    connect(m_close, &QPushButton::clicked, this, [this] {
        if (const QUuid id = selectedId(); !id.isNull())
            emit closePinRequested(id);
    });
    connect(m_list, &QListWidget::itemSelectionChanged, this, &ManagePanel::updateButtons);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        emit revealPinRequested(QUuid::fromString(item->data(Qt::UserRole).toString()));
    });

    if (m_pins) {
        connect(m_pins, &PinManager::added, this, &ManagePanel::refresh);
        connect(m_pins, &PinManager::removed, this, &ManagePanel::refresh);
        connect(m_pins, &PinManager::visibilityChanged, this, &ManagePanel::refresh);
        connect(m_pins, &PinManager::pictureChanged, this, &ManagePanel::refresh);
    }

    m_grip = new Grip(this);
    m_grip->installEventFilter(this);
    m_curtain = new Curtain(this);
    m_curtain->hide();

    const bool layer = m_backend->layerShell();
    resize(size.isEmpty() ? QSize(560, layer ? 450 : 420) : size);
    fitScreen();
    if (m_screen) {
        const QSize area = m_screen->geometry().size();
        m_pos = reachable(QPoint((area.width() - width()) / 2, (area.height() - height()) / 2), area);
    }
    setAttribute(Qt::WA_TranslucentBackground, layer);  // for the curtain; to be said before the window exists
    m_ownFrame = m_backend->preparePanel(this, m_screen, m_pos);
    if (layer && !m_ownFrame) {
        setAttribute(Qt::WA_TranslucentBackground, false);
        setAttribute(Qt::WA_NoSystemBackground, false);
    }
    m_title->setVisible(m_ownFrame);
    m_grip->setVisible(m_ownFrame);
    if (m_ownFrame && m_screen)
        connect(m_screen, &QScreen::geometryChanged, this, &ManagePanel::fitScreen);
}

// The title bar never leaves the screen: without it the window could not be fetched back.
QPoint ManagePanel::reachable(const QPoint &pos, const QSize &area) const
{
    const QPoint to = clampTopLeft(pos, size(), QRect(QPoint(0, 0), area), kTitleReach);
    return QPoint(to.x(), std::max(0, to.y()));
}

// Never larger than its screen and all of it there, or the corner to resize it could not be reached.
void ManagePanel::fitScreen()
{
    if (!m_screen)
        return;
    const QSize area = m_screen->geometry().size();
    resize(size().boundedTo(area));  // the layout keeps the least size it needs
    m_pos = QPoint(std::clamp(m_pos.x(), 0, std::max(0, area.width() - width())),
                   std::clamp(m_pos.y(), 0, std::max(0, area.height() - height())));
    if (m_ownFrame) {
        m_backend->movePin(this, m_screen, m_pos);
        update();
    }
}

QRect ManagePanel::placeInScreen() const
{
    if (m_ownFrame)
        return QRect(m_pos, size());
    const QScreen *on = screen();
    return on ? frameGeometry().translated(-on->geometry().topLeft()) : frameGeometry();
}

void ManagePanel::placeOnScreen(QScreen *screen)
{
    if (!screen || m_ownFrame || !m_backend->canPosition(this))
        return;
    m_screen = screen;
    setScreen(screen);
    const QSize area = screen->geometry().size();
    resize(size().boundedTo(area));
    m_pos = reachable(QPoint((area.width() - width()) / 2, (area.height() - height()) / 2), area);
    m_backend->movePin(this, screen, m_pos);
}

void ManagePanel::moveInScreen(const QPoint &topLeft)
{
    QScreen *on = panelScreen();
    if (!on)
        return;
    const QPoint to = reachable(topLeft, on->geometry().size());
    if (to == placeInScreen().topLeft())
        return;
    m_pos = to;
    m_backend->movePin(this, on, to);
    if (m_ownFrame && isVisible())
        repaint();  // the new place takes effect with the next commit of the surface
}

void ManagePanel::onTitleMouse(QEvent *event)
{
    auto *mouse = static_cast<QMouseEvent *>(event);
    const QPointF at = m_title->mapTo(this, mouse->position());
    if (event->type() == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton) {
        m_pressed = true;
        m_grab = at;
    } else if (event->type() == QEvent::MouseMove && m_pressed && m_screen) {
        if (!m_drag.active()) {
            if ((at - m_grab).manhattanLength() < 4)
                return;
            m_carried = grab();  // now: once a ghost shows, this window is invisible
            m_drag.start(m_screen, m_pos, m_grab);
        }
        m_drag.moveTo(at);
    } else if (event->type() == QEvent::MouseButtonRelease && mouse->button() == Qt::LeftButton) {
        dropTitle();
    }
}

void ManagePanel::dropTitle()
{
    m_pressed = false;
    if (!m_drag.active())
        return;
    const GhostDrag::Place place = m_drag.finish();
    m_curtain->hide();
    if (place.screen && place.screen != m_screen) {
        emit droppedOnScreen(place.screen, place.pos, m_drag.take());
    } else if (place.screen) {
        moveInScreen(place.pos);
        repaint();
        m_backend->sync();  // it is in place before its ghost goes
    }
    m_drag.removeAll();
}

void ManagePanel::onGripMouse(QEvent *event)
{
    // The top left corner stays, so positions inside the window do not change with its size.
    auto *mouse = static_cast<QMouseEvent *>(event);
    const QPointF at = m_grip->mapTo(this, mouse->position());
    if (event->type() == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton) {
        m_grab = at;
        m_grabSize = size();
    } else if (event->type() == QEvent::MouseMove && (mouse->buttons() & Qt::LeftButton) && m_screen) {
        const QSize room = m_screen->geometry().size() - QSize(std::max(0, m_pos.x()), std::max(0, m_pos.y()));
        const QPoint by = (at - m_grab).toPoint();
        resize((m_grabSize + QSize(by.x(), by.y())).boundedTo(room).expandedTo(minimumSizeHint()));
    }
}

void ManagePanel::paintEvent(QPaintEvent *event)
{
    if (!m_ownFrame) {
        QWidget::paintEvent(event);
        return;
    }
    QPainter p(this);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(rect(), palette().window());
    p.setPen(palette().color(QPalette::Mid));
    p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
}

void ManagePanel::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_grip->move(width() - m_grip->width() - 1, height() - m_grip->height() - 1);
    m_grip->raise();
}

void ManagePanel::setStatusText(const QString &text)
{
    m_status->setText(text);
}

void ManagePanel::requestPasteWhenActive()
{
    m_pastePending = true;
    m_hint->setText(i18n("This desktop only gives the clipboard to the window with the focus: click this window, or press Ctrl+V here."));
    m_hint->show();
    if (isActiveWindow()) {
        m_pastePending = false;
        m_hint->hide();
        emit pasteRequested();
    }
}

QUuid ManagePanel::selectedId() const
{
    const QList<QListWidgetItem *> items = m_list->selectedItems();
    return items.isEmpty() ? QUuid() : QUuid::fromString(items.first()->data(Qt::UserRole).toString());
}

void ManagePanel::updateButtons()
{
    const bool has = !selectedId().isNull();
    m_copy->setEnabled(has);
    m_save->setEnabled(has);
    m_close->setEnabled(has);
    if (m_pins) {
        m_toggle->setText(m_pins->anyUserHidden() ? i18n("Show all") : i18n("Hide all"));
        m_toggle->setEnabled(m_pins->count() > 0);
        m_undo->setEnabled(m_pins->closedCount() > 0);
    }
}

void ManagePanel::refresh()
{
    if (m_refreshPending || !isVisible())
        return;
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this] {
        m_refreshPending = false;
        rebuild();
    });
}

void ManagePanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    rebuild();
}

void ManagePanel::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    cancelDrag();  // e.g. a capture takes it away in the middle of one
}

// The window stays where it was.
void ManagePanel::cancelDrag()
{
    m_pressed = false;
    if (m_drag.active())
        m_drag.finish();
    m_curtain->hide();
    if (isVisible())
        repaint();
    m_drag.removeAll();
}

bool ManagePanel::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease:
        if (watched == m_title || watched == m_grip) {
            watched == m_title ? onTitleMouse(event) : onGripMouse(event);
            return true;
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

QPixmap ManagePanel::thumbnail(const QUuid &id, const QImage &image)
{
    Thumbnail &known = m_thumbnails[id];
    if (known.of != image.cacheKey())
        known = {image.cacheKey(), QPixmap::fromImage(image.scaled(QSize(132, 88), Qt::KeepAspectRatio, Qt::SmoothTransformation))};
    return known.pixmap;
}

void ManagePanel::rebuild()
{
    if (!m_pins)
        return;
    const QUuid keep = selectedId();
    m_list->clear();
    m_thumbnails.removeIf([this](const std::pair<const QUuid &, Thumbnail &> &entry) { return !m_pins->find(entry.first); });
    int index = 0;
    for (const QUuid &id : m_pins->ids()) {
        const PinState *s = m_pins->find(id);
        if (!s)
            continue;
        ++index;
        QString label = QStringLiteral("%1 · %2×%3").arg(index).arg(s->pictureSize().width()).arg(s->pictureSize().height());
        if (m_pins->isUserHidden(id))
            label += i18n(" · hidden");
        // The list shows the whole picture, also for a collapsed pin.
        auto *item = new QListWidgetItem(QIcon(thumbnail(id, s->picture())), label);
        item->setData(Qt::UserRole, id.toString());
        m_list->addItem(item);
        if (id == keep)
            item->setSelected(true);
    }
    updateButtons();
}

void ManagePanel::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && m_pastePending) {
        m_pastePending = false;
        m_hint->hide();
        emit pasteRequested();
    }
}

void ManagePanel::keyPressEvent(QKeyEvent *event)
{
    if (m_drag.active()) {
        if (event->key() == Qt::Key_Escape)
            cancelDrag();
    } else if (event->matches(QKeySequence::Paste)) {
        m_pastePending = false;
        m_hint->hide();
        emit pasteRequested();
    } else if (event->key() == Qt::Key_Delete) {
        if (const QUuid id = selectedId(); !id.isNull())
            emit closePinRequested(id);
    } else if (event->key() == Qt::Key_Escape) {
        hide();
    } else {
        QWidget::keyPressEvent(event);
    }
}

}  // namespace pd
