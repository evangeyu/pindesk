// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Ordinary windows as on Windows and X11, plus what only AppKit can say: pins are on every desktop
// (Space) and above full-screen programs, and the selection covers the menu bar and the Dock.
#pragma once

#include "platform/window_backend.h"

namespace pd {

class MacWindowBackend : public PlainWindowBackend
{
public:
    void preparePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) override;
    bool preparePanel(QWidget *panel, QScreen *screen, const QPoint &posInScreen) override;
    void prepareOverlay(QWidget *overlay, QScreen *screen) override;
    void showOverlay(QWidget *overlay, QScreen *screen) override;
    void sync() override;
};

}  // namespace pd
