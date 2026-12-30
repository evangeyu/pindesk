// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// Built as a separate module that links LayerShellQt.
#include "platform/linux/layer_shell_api.h"

#include <LayerShellQt/Window>

#include <QMargins>
#include <QWindow>

namespace {

using LayerWindow = LayerShellQt::Window;

// KWin derives the window type from the scope. "utility" keeps the pins and the
// selection out of the open / close animations meant for ordinary application windows.
const QString kScope = QStringLiteral("utility");

bool attachPin(QWindow *window, int x, int y, bool passive)
{
    LayerWindow *layer = LayerWindow::get(window);
    if (!layer)
        return false;
    layer->setScreenConfiguration(LayerWindow::ScreenFromQWindow);  // the output is the QWindow's screen
    layer->setLayer(LayerWindow::LayerTop);
    layer->setScope(kScope);
    layer->setAnchors(LayerWindow::Anchors(LayerWindow::AnchorTop | LayerWindow::AnchorLeft));
    // -1: positioned against the whole output, not the work area. With 0 every pin would be
    // shifted by the size of a top or left panel.
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(passive ? LayerWindow::KeyboardInteractivityNone : LayerWindow::KeyboardInteractivityOnDemand);
    layer->setCloseOnDismissed(false);  // an unplugged screen must not destroy the pin
    layer->setMargins(QMargins(x, y, 0, 0));
    return true;
}

void movePin(QWindow *window, int x, int y)
{
    if (LayerWindow *layer = LayerWindow::get(window))
        layer->setMargins(QMargins(x, y, 0, 0));
}

bool attachOverlay(QWindow *window)
{
    LayerWindow *layer = LayerWindow::get(window);
    if (!layer)
        return false;
    layer->setScreenConfiguration(LayerWindow::ScreenFromQWindow);
    layer->setLayer(LayerWindow::LayerOverlay);
    layer->setScope(kScope);
    // All four edges, ignoring panels: the overlay is exactly the output.
    layer->setAnchors(LayerWindow::Anchors(LayerWindow::AnchorTop | LayerWindow::AnchorBottom
                                           | LayerWindow::AnchorLeft | LayerWindow::AnchorRight));
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(LayerWindow::KeyboardInteractivityExclusive);
    layer->setCloseOnDismissed(false);
    return true;
}

const PinDeskLayerShellApi kApi{PINDESK_LAYER_SHELL_ABI, attachPin, movePin, attachOverlay};

}  // namespace

extern "C" Q_DECL_EXPORT const PinDeskLayerShellApi *pindesk_layer_shell_api()
{
    return &kApi;
}
