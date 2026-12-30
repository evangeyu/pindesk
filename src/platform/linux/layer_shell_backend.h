// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// KDE Plasma (and other layer-shell compositors): each pin is its own layer surface
// on one output, above normal windows, placed by margins from the output's corner.
#pragma once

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

    QString name() const override { return QStringLiteral("KDE 层窗口（LayerShellQt，每张贴图一个）"); }
    bool canPosition() const override { return true; }
    bool keepsAbove() const override { return m_problem.isEmpty(); }
    bool layerShell() const override { return true; }
    bool concealByTransparency() const override { return true; }
    void preparePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) override;
    void movePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) override;
    void prepareGhost(QWidget *ghost, QScreen *screen, const QPoint &posInScreen) override;
    void prepareOverlay(QWidget *overlay, QScreen *screen) override;
    void showOverlay(QWidget *overlay, QScreen *screen) override;
    void sync() override;
    QString problem() const override { return m_problem; }

private:
    LayerShellWindowBackend() = default;
    void attach(QWidget *widget, QScreen *screen, const QPoint &posInScreen, bool passive);

    QLibrary m_library;
    const PinDeskLayerShellApi *m_api = nullptr;
    QString m_problem;
    PlainWindowBackend m_plain;  // for a selection window that could not become a layer surface
};

}  // namespace pd
