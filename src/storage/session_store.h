// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// Optional restore of unclosed pins: session/v1/index.json plus images/<uuid>.png
// under the application's own data directory. Only the main process writes here.
#pragma once

#include "core/pin_manager.h"

#include <QList>
#include <QMutex>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QThreadPool>

#include <atomic>

namespace pd {

class SessionStore
{
public:
    static constexpr int kVersion = 1;

    struct Snapshot {
        QList<PinState> pins;
        QSet<QUuid> hidden;
    };
    struct LoadResult {
        bool found = false;      // an index file exists
        bool readOnly = false;   // written by a newer version: keep it, do not overwrite
        Snapshot snapshot;
        QStringList warnings;    // skipped entries
    };

    explicit SessionStore(const QString &root);
    ~SessionStore();

    QString root() const { return m_root; }
    QString indexPath() const;

    LoadResult load();
    // Queued on one worker thread: new images first, then the index (atomic replace),
    // then images no longer referenced. Later calls supersede earlier ones.
    void save(const Snapshot &snapshot);
    // Removes this application's session files and invalidates queued writes.
    void clear();
    void flush();  // waits for queued writes
    QString lastError() const;

private:
    void writeNow(const Snapshot &snapshot, quint64 generation);
    void setError(const QString &error);

    QString m_root;
    QThreadPool m_pool;
    std::atomic<quint64> m_generation{0};
    std::atomic<bool> m_readOnly{false};
    mutable QMutex m_mutex;
    QString m_lastError;
    QSet<QUuid> m_written;  // images known to be on disk (worker thread only, plus load/clear under mutex)
};

}  // namespace pd
