// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/placement.h"

#include <algorithm>
#include <limits>

namespace pd {

namespace {

qint64 areaOf(const QRect &r)
{
    return r.isEmpty() ? 0 : qint64(r.width()) * r.height();
}

qint64 coveredArea(const QRect &r, const QList<QRect> &existing)
{
    qint64 sum = 0;
    for (const QRect &e : existing)
        sum += areaOf(r.intersected(e));
    return sum;
}

}  // namespace

QPoint choosePlacement(const QRect &desired, const QRect &area, const QList<QRect> &existing, bool alwaysInPlace)
{
    if (alwaysInPlace || desired.isEmpty())
        return desired.topLeft();

    // "Large overlap": at least half of the smaller of the two pins is covered.
    bool heavy = false;
    for (const QRect &e : existing) {
        const qint64 shared = areaOf(desired.intersected(e));
        if (shared > 0 && shared * 2 >= std::min(areaOf(desired), areaOf(e))) {
            heavy = true;
            break;
        }
    }
    if (!heavy)
        return desired.topLeft();

    constexpr int gap = 8;
    const int w = desired.width();
    const int h = desired.height();
    const QPoint candidates[] = {
        QPoint(desired.left() + w + gap, desired.top()),   // right
        QPoint(desired.left() - w - gap, desired.top()),   // left
        QPoint(desired.left(), desired.top() + h + gap),   // below
        QPoint(desired.left(), desired.top() - h - gap),   // above
    };

    bool found = false;
    QPoint best;
    qint64 bestCovered = std::numeric_limits<qint64>::max();
    int bestDistance = std::numeric_limits<int>::max();
    for (const QPoint &c : candidates) {
        const QRect r(c, desired.size());
        if (!area.contains(r))
            continue;
        const qint64 covered = coveredArea(r, existing);
        const int distance = (c - desired.topLeft()).manhattanLength();
        if (covered < bestCovered || (covered == bestCovered && distance < bestDistance)) {
            found = true;
            best = c;
            bestCovered = covered;
            bestDistance = distance;
        }
    }
    if (found)
        return best;

    // No free side: keep the size and shift by one corner.
    QPoint shifted = desired.topLeft() + QPoint(24, 24);
    if (!area.isEmpty()) {
        shifted.setX(std::clamp(shifted.x(), area.left(), std::max(area.left(), area.left() + area.width() - w)));
        shifted.setY(std::clamp(shifted.y(), area.top(), std::max(area.top(), area.top() + area.height() - h)));
    }
    return shifted;
}

QPoint makeRoom(const QRect &window, const QRect &area, const QRect &pin)
{
    const qint64 now = areaOf(window.intersected(pin));
    if (now * 2 < areaOf(pin) || area.isEmpty())
        return window.topLeft();

    constexpr int gap = 8;
    const QPoint candidates[] = {
        QPoint(pin.left() - gap - window.width(), window.top()),
        QPoint(pin.left() + pin.width() + gap, window.top()),
        QPoint(window.left(), pin.top() - gap - window.height()),
        QPoint(window.left(), pin.top() + pin.height() + gap),
    };
    QPoint best = window.topLeft();
    qint64 bestHidden = now;
    int bestDistance = 0;
    for (const QPoint &c : candidates) {
        const QPoint to(std::clamp(c.x(), area.left(), std::max(area.left(), area.left() + area.width() - window.width())),
                        std::clamp(c.y(), area.top(), std::max(area.top(), area.top() + area.height() - window.height())));
        const qint64 hidden = areaOf(QRect(to, window.size()).intersected(pin));
        const int distance = (to - window.topLeft()).manhattanLength();
        if (hidden < bestHidden || (hidden == bestHidden && hidden < now && distance < bestDistance)) {
            best = to;
            bestHidden = hidden;
            bestDistance = distance;
        }
    }
    return best;
}

}  // namespace pd
