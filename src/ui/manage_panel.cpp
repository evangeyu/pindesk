// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "ui/manage_panel.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace pd {

ManagePanel::ManagePanel(PinManager *pins, QWidget *parent) : QWidget(parent), m_pins(pins)
{
    setWindowTitle(QStringLiteral("PinDesk · 贴图管理"));
    resize(560, 420);

    auto *layout = new QVBoxLayout(this);
    auto *top = new QHBoxLayout;
    auto *capture = new QPushButton(QStringLiteral("截图并贴图"));
    auto *paste = new QPushButton(QStringLiteral("粘贴为贴图"));
    auto *open = new QPushButton(QStringLiteral("从文件贴图…"));
    m_toggle = new QPushButton;
    m_undo = new QPushButton(QStringLiteral("撤销关闭"));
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
    m_copy = new QPushButton(QStringLiteral("复制"));
    m_save = new QPushButton(QStringLiteral("另存为…"));
    m_close = new QPushButton(QStringLiteral("关闭这张"));
    auto *clear = new QPushButton(QStringLiteral("清除本地会话"));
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

    const QList<QWidget *> parts = findChildren<QWidget *>();
    for (QWidget *part : parts)
        part->installEventFilter(this);
    installEventFilter(this);

    if (m_pins) {
        connect(m_pins, &PinManager::added, this, &ManagePanel::refresh);
        connect(m_pins, &PinManager::removed, this, &ManagePanel::refresh);
        connect(m_pins, &PinManager::visibilityChanged, this, &ManagePanel::refresh);
    }
}

void ManagePanel::setStatusText(const QString &text)
{
    m_status->setText(text);
}

void ManagePanel::requestPasteWhenActive()
{
    m_pastePending = true;
    m_hint->setText(QStringLiteral("这个桌面只把剪贴板交给有焦点的窗口：点一下本窗口，或在这里按 Ctrl+V。"));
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
        m_toggle->setText(m_pins->anyUserHidden() ? QStringLiteral("显示全部") : QStringLiteral("隐藏全部"));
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
    emit frontChanged(false);
}

bool ManagePanel::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        emit used();
    } else if (event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key != Qt::Key_Escape && key != Qt::Key_Control && key != Qt::Key_Shift && key != Qt::Key_Alt && key != Qt::Key_Meta)
            emit used();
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
        QString label = QStringLiteral("%1 · %2×%3").arg(index).arg(s->image.width()).arg(s->image.height());
        if (m_pins->isUserHidden(id))
            label += QStringLiteral(" · 已隐藏");
        // The list shows the whole image, also for a collapsed pin.
        auto *item = new QListWidgetItem(QIcon(thumbnail(id, s->image)), label);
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
    if (event->type() == QEvent::ActivationChange)
        emit frontChanged(isActiveWindow());
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && m_pastePending) {
        m_pastePending = false;
        m_hint->hide();
        emit pasteRequested();
    }
}

void ManagePanel::keyPressEvent(QKeyEvent *event)
{
    if (event->matches(QKeySequence::Paste)) {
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
