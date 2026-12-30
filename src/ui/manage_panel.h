// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// The management window: the entry point where there is no tray, the list of pins,
// and the place where "paste" works on desktops that only give the clipboard to a focused window.
#pragma once

#include "core/pin_manager.h"

#include <QHash>
#include <QPixmap>
#include <QPointer>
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
    explicit ManagePanel(PinManager *pins, QWidget *parent = nullptr);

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
    // This window became the active one, or stopped being it.
    void frontChanged(bool front);
    void used();  // a click or a key in it

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QUuid selectedId() const;
    void rebuild();
    QPixmap thumbnail(const QUuid &id, const QImage &image);
    void updateButtons();

    QPointer<PinManager> m_pins;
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
