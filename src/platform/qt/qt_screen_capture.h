// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Windows and X11: grab each screen on its own with QScreen::grabWindow(0).
#pragma once

#include "core/i18n.h"
#include "platform/capture_backend.h"

namespace pd {

class QtScreenCapture : public CaptureBackend
{
    Q_OBJECT
public:
    using CaptureBackend::CaptureBackend;

    QString id() const override { return QStringLiteral("qt"); }
    QString name() const override { return i18n("Qt, screen by screen"); }
    void begin(quint64 requestId) override;
    void cancel() override { ++m_generation; }

private:
    quint64 m_generation = 0;
};

}  // namespace pd
