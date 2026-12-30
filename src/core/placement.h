// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Where a new pin goes when it would cover an existing one, and where the management window goes
// when it would hide a pin.
#pragma once

#include <QList>
#include <QPoint>
#include <QRect>

namespace pd {

// All rectangles are in the same coordinates (relative to one screen).
// Returns the top-left for a pin of desired.size().
QPoint choosePlacement(const QRect &desired, const QRect &area, const QList<QRect> &existing, bool alwaysInPlace);

// The top-left for `window`, which lies above `pin`: unchanged as long as at least half of the pin
// can be seen, otherwise the nearest place beside it, or the one that hides least when none is free.
QPoint makeRoom(const QRect &window, const QRect &area, const QRect &pin);

}  // namespace pd
