// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Where the program is and how macOS starts it at login. No Apple headers: tested on every platform.
#pragma once

#include <QByteArray>
#include <QString>

namespace pd::mac {

// "/Applications/PinDesk.app" for the executable inside it; empty when it is not in an app bundle.
QString bundleOf(const QString &executable);

// The property list for ~/Library/LaunchAgents that starts `executable background` at login.
QByteArray launchAgent(const QString &label, const QString &executable);

}  // namespace pd::mac
