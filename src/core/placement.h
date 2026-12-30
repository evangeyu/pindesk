// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// Where a new pin goes when it would cover an existing one.
#pragma once

#include <QList>
#include <QPoint>
#include <QRect>

namespace pd {

// All rectangles are in the same coordinates (relative to one screen).
// Returns the top-left for a pin of desired.size().
QPoint choosePlacement(const QRect &desired, const QRect &area, const QList<QRect> &existing, bool alwaysInPlace);

}  // namespace pd
