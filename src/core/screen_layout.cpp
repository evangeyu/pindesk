// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/screen_layout.h"

#include "core/geometry.h"
#include "core/i18n.h"

#include <cmath>

namespace pd {

namespace {
// The compositor renders the workspace at one scale and rounds the size to whole pixels,
// so the two axis ratios differ slightly. 2% covers that and nothing else.
constexpr double kAspectTolerance = 0.02;
constexpr double kMinRatio = 0.5;
constexpr double kMaxRatio = 8.0;
}  // namespace

SplitResult splitDesktopImage(const QSize &image, const QList<ScreenInfo> &screens)
{
    SplitResult out;
    if (image.isEmpty() || screens.isEmpty()) {
        out.reason = i18n("no image or no screen");
        return out;
    }
    for (const ScreenInfo &s : screens) {
        if (s.geometry.isEmpty()) {
            out.reason = i18n("the geometry of screen %1 is invalid").arg(s.name);
            return out;
        }
    }

    if (screens.size() == 1) {
        out.kind = SplitResult::Kind::PerScreen;
        out.slices.append({0, QRect(QPoint(0, 0), image)});
        return out;
    }

    QRect bounds;
    for (const ScreenInfo &s : screens)
        bounds = bounds.united(s.geometry);

    const double rx = double(image.width()) / bounds.width();
    const double ry = double(image.height()) / bounds.height();
    const bool uniform = std::abs(rx / ry - 1.0) <= kAspectTolerance && rx >= kMinRatio && rx <= kMaxRatio;
    if (uniform) {
        QList<FrameSlice> slices;
        for (int i = 0; i < screens.size(); ++i) {
            const QRect &g = screens.at(i).geometry;
            const int left = mapEdge(g.left(), bounds.left(), bounds.width(), image.width());
            const int right = mapEdge(g.left() + g.width(), bounds.left(), bounds.width(), image.width());
            const int top = mapEdge(g.top(), bounds.top(), bounds.height(), image.height());
            const int bottom = mapEdge(g.top() + g.height(), bounds.top(), bounds.height(), image.height());
            if (right <= left || bottom <= top) {
                slices.clear();
                break;
            }
            slices.append({i, QRect(left, top, right - left, bottom - top)});
        }
        if (!slices.isEmpty()) {
            out.kind = SplitResult::Kind::PerScreen;
            out.slices = slices;
            return out;
        }
    }

    // The image may be a single screen at its native resolution.
    QList<int> matches;
    for (int i = 0; i < screens.size(); ++i) {
        const ScreenInfo &s = screens.at(i);
        if (s.geometry.isEmpty())
            continue;
        if (s.dprRoundedUp && s.dpr > 1.5) {
            // Real scale unknown: accept the scale the image implies if it is a possible one.
            const double scale = double(image.width()) / s.geometry.width();
            const bool possible = scale > s.dpr - 1.0 + 0.01 && scale <= s.dpr + 0.01;
            if (possible && std::abs(s.geometry.height() * scale - image.height()) <= 2.0)
                matches.append(i);
            continue;
        }
        const int w = int(std::lround(s.geometry.width() * s.dpr));
        const int h = int(std::lround(s.geometry.height() * s.dpr));
        if (std::abs(w - image.width()) <= 2 && std::abs(h - image.height()) <= 2)
            matches.append(i);
    }
    if (matches.size() == 1) {
        out.kind = SplitResult::Kind::SingleScreen;
        out.slices.append({matches.first(), QRect(QPoint(0, 0), image)});
        return out;
    }

    out.reason = matches.isEmpty()
        ? i18n("the proportions of the picture, %1×%2, differ from those of the screen layout, %3×%4")
              .arg(image.width()).arg(image.height()).arg(bounds.width()).arg(bounds.height())
        : i18n("the picture, %1×%2, fits %3 screens, and it is not certain which one it shows")
              .arg(image.width()).arg(image.height()).arg(matches.size());
    return out;
}

}  // namespace pd
