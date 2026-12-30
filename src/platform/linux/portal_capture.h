// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Wayland in general: xdg-desktop-portal Screenshot. The portal returns ONE image
// for the whole desktop; it is cut into one frame per screen before anything is shown.
#pragma once

#include "core/i18n.h"
#include "platform/capture_backend.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>

class QWidget;

namespace pd {

class PortalScreenCapture : public CaptureBackend
{
    Q_OBJECT
public:
    explicit PortalScreenCapture(QObject *parent = nullptr);
    ~PortalScreenCapture() override;

    QString id() const override { return QStringLiteral("portal"); }
    QString name() const override { return i18n("Portal, cut per screen"); }
    void begin(quint64 requestId) override;
    void cancel() override;

    // The KDE portal leaves its PNG in the Pictures folder. Remove the file this request created.
    void setRemoveResultFile(bool remove) { m_removeFile = remove; }

private slots:
    void onResponse(uint response, const QVariantMap &results);

private:
    void request(bool interactive);
    void requestWithFocus();
    void closeFocusHelper();
    void subscribe(const QString &connectionName, const QString &path);
    void unsubscribe();
    void finish(CaptureResult result);
    void fail(const QString &error);
    void handleImage(const QImage &image);

    quint64 m_requestId = 0;
    quint64 m_generation = 0;
    bool m_active = false;
    bool m_interactive = false;
    bool m_retriedFocused = false;
    bool m_removeFile = true;
    QString m_connection;
    QString m_handlePath;
    qint64 m_startedMs = 0;
    QElapsedTimer m_attemptClock;
    QPointer<QWidget> m_focusHelper;
    QTimer m_timeout;
    QStringList m_notes;
    QStringList m_leftBehind;  // over both requests of a round
};

}  // namespace pd
