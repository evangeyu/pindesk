// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// One picture per screen in its own pixels, through ScreenCaptureKit (macOS 14).
#pragma once

#include "platform/capture_backend.h"

#include <QList>

namespace pd {

class MacScreenCapture : public CaptureBackend
{
    Q_OBJECT
public:
    using CaptureBackend::CaptureBackend;

    QString id() const override { return QStringLiteral("mac"); }
    QString name() const override;
    void begin(quint64 requestId) override;
    void cancel() override;

private:
    // Both are called on the GUI thread; `round` tells a late answer from the one that is waited for.
    void onDisplays(quint64 round, void *content, const QString &error);
    void onImage(quint64 round, int index, const QImage &image, const QString &error);
    void finishRound();

    quint64 m_requestId = 0;
    quint64 m_round = 0;
    int m_waiting = 0;
    QList<ScreenFrame> m_frames;  // one per screen, in Qt's order; without a picture until it arrives
    QStringList m_problems;
};

}  // namespace pd
