// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// KDE Plasma (Wayland): org.kde.KWin.ScreenShot2.CaptureScreen, once per screen.
// Each screen arrives at its own native resolution, so screens with different
// scale factors are never squeezed into one image.
#pragma once

#include "core/i18n.h"
#include "platform/capture_backend.h"

#include <QElapsedTimer>
#include <QList>
#include <QRect>
#include <QTimer>
#include <QVariantMap>

class QDBusPendingCallWatcher;

namespace pd {

class KWinScreenCapture : public CaptureBackend
{
    Q_OBJECT
public:
    explicit KWinScreenCapture(QObject *parent = nullptr);
    ~KWinScreenCapture() override;

    static bool serviceAvailable();

    QString id() const override { return QStringLiteral("kwin"); }
    QString name() const override { return i18n("KWin, screen by screen"); }
    void begin(quint64 requestId) override;
    void cancel() override;

private:
    struct Job {
        QString screenName;
        QRect geometry;
        int fd = -1;
        bool replied = false;
        bool done = false;
        bool ok = false;
        qint64 expected = 0;
        QVariantMap meta;
        QElapsedTimer sinceReply;
        QString error;
        bool notAuthorized = false;
        QImage image;
        double scale = 1.0;
    };

    void onReply(quint64 generation, int index, QDBusPendingCallWatcher *watcher);
    void poll();
    bool readFrame(Job &job);
    void finishIfDone();
    void closeAll();

    quint64 m_requestId = 0;
    quint64 m_generation = 0;
    bool m_active = false;
    QList<Job> m_jobs;
    QTimer m_poll;
};

}  // namespace pd
