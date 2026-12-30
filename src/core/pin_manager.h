// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// The set of pins, independent of any window. Views come and go (screen removed,
// window backend changed); the entries here stay until the user closes them.
#pragma once

#include "core/box.h"
#include "core/orientation.h"

#include <QHash>
#include <QImage>
#include <QList>
#include <QObject>
#include <QPoint>
#include <QSet>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QUuid>

#include <functional>

namespace pd {

struct PinState {
    static constexpr double kMinZoom = 0.1;
    static constexpr double kMaxZoom = 8.0;
    static constexpr double kMinOpacity = 0.2;

    QUuid id;
    QImage image;             // original pixels; never scaled, dimmed, cropped, turned or drawn on
    QSizeF baseSize;          // logical size of the whole image at zoom 1
    QRect crop;               // the part of the image that is shown; empty: all of it
    Orientation orientation;  // how that part is mirrored and turned
    QList<Box> boxes;         // drawn on it, the last one on top
    double zoom = 1.0;
    double opacity = 1.0;
    bool compact = false;
    QPointF compactAnchorPx;  // point of the image kept visible while compact
    QString screenName;
    QPoint pos;               // top-left relative to the screen, logical
    bool hasPos = false;      // false: position unknown, let the desktop place it
    QSize screenSize;         // size of that screen when the position was recorded
    int order = 0;

    // What the user sees: the image, cropped and turned, with the boxes.
    QRect part() const { return crop.isEmpty() ? image.rect() : crop; }
    bool isRearranged() const { return !crop.isEmpty() || !orientation.isPlain(); }
    QSize pictureSize() const { return pd::pictureSize(part(), orientation); }
    QImage picture() const;  // made once, and again only when one of its ingredients changes
    void forgetPicture() const { m_made = {}; }
    QPointF compactAnchor() const { return imageToPicture(compactAnchorPx, part(), orientation); }

    // Logical size of the picture.
    QSizeF sizeAt(double atZoom) const;
    QSizeF fullSize() const { return sizeAt(zoom); }

private:
    struct Made {
        QImage picture;
        qint64 of = 0;  // QImage::cacheKey() of the image
        QRect part;
        Orientation orientation;
        QList<Box> boxes;
    };
    mutable Made m_made;
};

class PinManager : public QObject
{
    Q_OBJECT
public:
    static constexpr int kMaxClosed = 5;
    static constexpr qint64 kMaxClosedBytes = 64ll * 1024 * 1024;

    explicit PinManager(QObject *parent = nullptr);

    QUuid add(PinState state);                       // assigns id and order when missing
    bool close(const QUuid &id, bool recycle = true);
    const PinState *find(const QUuid &id) const;
    QList<QUuid> ids() const;                        // in creation order
    int count() const { return m_order.size(); }
    bool modify(const QUuid &id, const std::function<void(PinState &)> &change);

    // "Hide all" remembers which pins it hid. Pins created later stay visible,
    // and the next toggle restores only the remembered ones that still exist.
    bool isUserHidden(const QUuid &id) const { return m_hidden.contains(id); }
    bool anyUserHidden() const { return !m_hidden.isEmpty(); }
    bool toggleAllHidden();                          // returns true when pins are now hidden
    QSet<QUuid> hiddenSet() const { return m_hidden; }
    void setHiddenSet(const QSet<QUuid> &ids);
    void reveal(const QUuid &id);                    // this one only; the others stay hidden

    // Recently closed pins, memory only.
    int closedCount() const { return m_closed.size(); }
    qint64 closedBytes() const;
    bool restoreLastClosed(QUuid *restored = nullptr);

signals:
    void added(const QUuid &id);
    void removed(const QUuid &id);
    void changed(const QUuid &id);
    void pictureChanged(const QUuid &id);            // cropped, turned, drawn on or restored; comes before changed()
    void visibilityChanged();

private:
    void trimClosed();

    QHash<QUuid, PinState> m_pins;
    QList<QUuid> m_order;
    QSet<QUuid> m_hidden;
    QList<PinState> m_closed;  // oldest first
    int m_nextOrder = 0;
};

}  // namespace pd
