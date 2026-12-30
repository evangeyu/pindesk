// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// One capture round on screen: one overlay per screen that has a frame.
// Whichever screen receives the press owns the selection.
#pragma once

#include "core/capture_types.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>

namespace pd {

class SelectionOverlay;
class WindowBackend;

class SelectionSession : public QObject
{
    Q_OBJECT
public:
    SelectionSession(const QList<ScreenFrame> &frames, WindowBackend *backend, QObject *parent = nullptr);
    ~SelectionSession() override;

    int start();   // number of overlays shown; 0 means nothing can be selected
    void close();
    QStringList notes() const { return m_notes; }
    QList<SelectionOverlay *> overlays() const;

signals:
    void picked(const pd::ScreenFrame &frame, const QRect &px, bool copyOnly);
    void cancelled();

private:
    QList<ScreenFrame> m_frames;
    WindowBackend *m_backend;
    QList<QPointer<SelectionOverlay>> m_overlays;
    QPointer<SelectionOverlay> m_active;
    QStringList m_notes;
    bool m_done = false;
};

}  // namespace pd
