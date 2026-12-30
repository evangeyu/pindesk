// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Reads the screens. Every backend returns one frame per screen (or says why it cannot),
// asynchronously, tagged with the request it belongs to.
#pragma once

#include "core/capture_types.h"

#include <QObject>

namespace pd {

class CaptureBackend : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    virtual QString id() const = 0;    // "kwin", "portal", "qt"
    virtual QString name() const = 0;  // shown to the user
    virtual void begin(quint64 requestId) = 0;
    virtual void cancel() = 0;

signals:
    void finished(quint64 requestId, const pd::CaptureResult &result);
};

}  // namespace pd
