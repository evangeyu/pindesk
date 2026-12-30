// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// KDE Plasma (and other layer-shell compositors): each pin is its own layer surface
// on one output, above normal windows, placed by margins from the output's corner.
#pragma once

#include "core/i18n.h"
#include "platform/linux/layer_shell_api.h"
#include "platform/window_backend.h"

#include <QLibrary>

#include <memory>

namespace pd {

class LayerShellWindowBackend : public WindowBackend
{
public:
    // Returns null and says why when the module cannot be used.
    static std::unique_ptr<LayerShellWindowBackend> tryCreate(QString *whyNot);

    QString name() const override { return i18n("KDE layer windows (LayerShellQt, one per pin)"); }
    bool canPosition(const QWidget *window = nullptr) const override { return layerShell(window); }
    bool keepsAbove() const override { return !m_pinRefused; }
    bool layerShell(const QWidget *window = nullptr) const override;
    bool concealByTransparency() const override { return true; }
    void preparePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) override;
    void movePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) override;
    bool prepareGhost(QWidget *ghost, QScreen *screen, const QPoint &posInScreen, bool ofPanel) override;
    bool preparePanel(QWidget *panel, QScreen *screen, const QPoint &posInScreen) override;
    void prepareOverlay(QWidget *overlay, QScreen *screen) override;
    void showOverlay(QWidget *overlay, QScreen *screen) override;
    void sync() override;
    QString problem() const override { return m_problem; }

private:
    LayerShellWindowBackend() = default;
    bool attach(QWidget *widget, QScreen *screen, const QPoint &posInScreen, int flags);

    QLibrary m_library;
    const PinDeskLayerShellApi *m_api = nullptr;
    QString m_problem;
    bool m_pinRefused = false;
    PlainWindowBackend m_plain;  // for a window that could not become a layer surface
};

}  // namespace pd
