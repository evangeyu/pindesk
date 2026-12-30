// SPDX-FileCopyrightText: 2026 EvangeYu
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

void useWindowScreen(LayerWindow *layer)
{
#ifdef LAYERSHELLQTINTERFACE_DEPRECATED_VERSION_6_6
    layer->setWantsToBeOnActiveScreen(false);
#else
    layer->setScreenConfiguration(LayerWindow::ScreenFromQWindow);  // the output is the QWindow's screen
#endif
}

bool attach(QWindow *window, int x, int y, int flags)
{
    const bool passive = flags & PINDESK_LAYER_PASSIVE;
    LayerWindow *layer = LayerWindow::get(window);
    if (!layer)
        return false;
    useWindowScreen(layer);
    layer->setLayer(flags & PINDESK_LAYER_PANEL ? LayerWindow::LayerOverlay : LayerWindow::LayerTop);
    layer->setScope(kScope);
    layer->setAnchors(LayerWindow::Anchors(LayerWindow::AnchorTop | LayerWindow::AnchorLeft));
    // -1: positioned against the whole output, not the work area. With 0 every pin would be
    // shifted by the size of a top or left panel.
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(passive ? LayerWindow::KeyboardInteractivityNone : LayerWindow::KeyboardInteractivityOnDemand);
    // The compositor "closes" a surface when the user closes the window (Alt+F4) and when its
    // screen goes away. It ignores every later move of that surface, so the window has to hear
    // of it; the controller then finds out which of the two it was.
    layer->setCloseOnDismissed(!passive);
    layer->setMargins(QMargins(x, y, 0, 0));
    return true;
}

void move(QWindow *window, int x, int y)
{
    if (LayerWindow *layer = LayerWindow::get(window))
        layer->setMargins(QMargins(x, y, 0, 0));
}

bool attachOverlay(QWindow *window)
{
    LayerWindow *layer = LayerWindow::get(window);
    if (!layer)
        return false;
    useWindowScreen(layer);
    layer->setLayer(LayerWindow::LayerOverlay);
    layer->setScope(kScope);
    // All four edges, ignoring panels: the overlay is exactly the output.
    layer->setAnchors(LayerWindow::Anchors(LayerWindow::AnchorTop | LayerWindow::AnchorBottom
                                           | LayerWindow::AnchorLeft | LayerWindow::AnchorRight));
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(LayerWindow::KeyboardInteractivityExclusive);
    layer->setCloseOnDismissed(true);  // arrives as a close event and cancels the capture
    return true;
}

const PinDeskLayerShellApi kApi{PINDESK_LAYER_SHELL_ABI, attach, move, attachOverlay};

}  // namespace

extern "C" Q_DECL_EXPORT const PinDeskLayerShellApi *pindesk_layer_shell_api()
{
    return &kApi;
}
