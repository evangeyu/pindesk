// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// Stands in for the LayerShellQt module in tests/desktop/run_nested.py: it accepts the trial at
// the start and refuses every window after that.
#include "platform/linux/layer_shell_api.h"

#include <QtGlobal>

namespace {
bool attachPin(QWindow *, int, int, bool)
{
    static bool first = true;
    const bool accepted = first;
    first = false;
    return accepted;
}
void movePin(QWindow *, int, int) {}
bool attachOverlay(QWindow *)
{
    return false;
}
const PinDeskLayerShellApi kApi{PINDESK_LAYER_SHELL_ABI, attachPin, movePin, attachOverlay};
}  // namespace

extern "C" Q_DECL_EXPORT const PinDeskLayerShellApi *pindesk_layer_shell_api()
{
    return &kApi;
}
