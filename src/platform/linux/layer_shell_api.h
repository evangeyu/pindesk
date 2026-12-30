// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Boundary between the main program and the optional LayerShellQt module.
// The main program never links LayerShellQt: when the module or the library is
// missing or does not match, pins fall back to ordinary windows.
#pragma once

class QWindow;

#define PINDESK_LAYER_SHELL_ABI 3
#define PINDESK_LAYER_SHELL_SYMBOL "pindesk_layer_shell_api"

extern "C" {

enum PinDeskLayerFlags {
    PINDESK_LAYER_PASSIVE = 1,  // never takes the keyboard
    PINDESK_LAYER_PANEL = 2,    // the management window: above the pins
};

struct PinDeskLayerShellApi {
    int abi;
    // The window's screen must be set and the window must not have been shown yet.
    // x / y are relative to the top-left corner of that screen (the whole output, panels included).
    bool (*attach)(QWindow *window, int x, int y, int flags);
    void (*move)(QWindow *window, int x, int y);
    bool (*attachOverlay)(QWindow *window);
};

typedef const PinDeskLayerShellApi *(*PinDeskLayerShellEntry)();

}
