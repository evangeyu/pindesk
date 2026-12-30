// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// Windows and X11: grab each screen on its own with QScreen::grabWindow(0).
#pragma once

#include "platform/capture_backend.h"

namespace pd {

class QtScreenCapture : public CaptureBackend
{
    Q_OBJECT
public:
    using CaptureBackend::CaptureBackend;

    QString id() const override { return QStringLiteral("qt"); }
    QString name() const override { return QStringLiteral("Qt 逐屏抓取"); }
    void begin(quint64 requestId) override;
    void cancel() override { ++m_generation; }

private:
    quint64 m_generation = 0;
};

}  // namespace pd
