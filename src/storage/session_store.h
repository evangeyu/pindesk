// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Optional restore of unclosed pins: session/v1/index.json plus images/<uuid>.png
// under the application's own data directory.
//
// Two rules protect what is already there:
// - One process writes at a time. The folder is locked for as long as a store uses it; a
//   second process (another graphical session of the same user) keeps its pins in memory.
// - Nothing is written or removed before the existing index has been read and understood,
//   and only images this store loaded or wrote itself are ever cleaned up.
// "Not there" always means that the system said so. A file or folder that cannot be looked at
// (permissions, a failing disk) counts as there: its entry is kept, and nothing is reported gone.
#pragma once

#include "core/pin_manager.h"

#include <QJsonArray>
#include <QList>
#include <QLockFile>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QThreadPool>

#include <atomic>

namespace pd {

// Qt answers "does not exist" also for what it is not allowed to look at. This tells the difference.
enum class Presence { There, Missing, Unknown };
Presence presenceOf(const QString &path);

class SessionStore : public QObject
{
    Q_OBJECT
public:
    static constexpr int kVersion = 1;

    enum class Access {
        Unopened,   // not read yet; load() or the first save() does it
        Ready,      // locked by this store, index understood: saving works
        Busy,       // another process has the folder; tried again at the next save
        Protected,  // index damaged, unreadable or from a newer version: left untouched
    };
    struct Snapshot {
        QList<PinState> pins;
        QSet<QUuid> hidden;
    };
    struct LoadResult {
        bool found = false;      // an index file exists
        Snapshot snapshot;
        QStringList warnings;    // entries that could not be restored, or not completely
    };

    explicit SessionStore(const QString &root, QObject *parent = nullptr);
    ~SessionStore() override;

    QString root() const { return m_root; }
    QString indexPath() const;
    Access access() const { return m_access; }

    LoadResult load();
    // Queued on one worker thread: new images first, then the index (atomic replace),
    // then images of closed pins. Later calls supersede earlier ones.
    void save(const Snapshot &snapshot);
    enum class Cleared {
        All,
        Partly,   // `error` names the files that are left
        Nothing,  // refused or failed before anything was removed: everything goes on as before
    };
    // Removes this application's session files, also protected ones, and invalidates queued writes.
    // Only files with exactly the names it gives them, then the folders if nothing else is in them.
    Cleared clear(QString *error = nullptr);
    void flush();  // waits for queued writes
    // Why the pins are currently not (all) on disk; empty when everything is fine.
    QString lastError() const;
    // How many pins the index on the disk brings back at the next start.
    int savedPins() const { return m_savedPins.load(); }

    // Takes the folder without reading it. Used before the whole folder is deleted.
    bool lock(QString *error = nullptr);
    void unlock();

signals:
    // lastError() changed. Emitted from the worker thread as well: connect with a context object.
    void problemChanged(const QString &problem);

private:
    struct Index {
        enum class Status { Missing, Good, Bad } status = Status::Missing;
        QJsonArray pins;
        QJsonArray hidden;
        QString problem;
    };
    // Index entries of pins that are not in memory; they are written back unchanged.
    struct Kept {
        QJsonArray pins;
        QJsonArray hidden;
    };

    enum class Lock { Taken, Busy, Failed };
    Lock acquire();
    Index readIndex() const;
    bool accept(const Index &index);
    void writeNow(const Snapshot &snapshot, const Kept &kept, quint64 generation);
    void setError(const QString &error);
    QString sessionDir() const;
    QString imageDir() const;
    QString imagePath(const QUuid &id) const;

    QString m_root;
    QLockFile m_lock;
    Access m_access = Access::Unopened;  // main thread only
    Kept m_kept;                         // main thread only; the worker gets a copy
    QThreadPool m_pool;
    std::atomic<quint64> m_generation{0};
    std::atomic<int> m_savedPins{0};
    mutable QMutex m_mutex;
    QString m_lastError;
    QSet<QUuid> m_ours;  // images loaded or written by this store, i.e. the ones it may remove
};

}  // namespace pd
