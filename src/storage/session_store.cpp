// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "storage/session_store.h"

#include "storage/image_files.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>
#include <QSaveFile>

namespace pd {

namespace {

const QFileDevice::Permissions kPrivateDir = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
const QFileDevice::Permissions kPrivateFile = QFileDevice::ReadOwner | QFileDevice::WriteOwner;

QString idText(const QUuid &id)
{
    return id.toString(QUuid::WithoutBraces);
}

bool ensurePrivateDir(const QString &path)
{
    QDir dir(path);
    if (!dir.exists() && !QDir().mkpath(path))
        return false;
    QFile::setPermissions(path, kPrivateDir);
    return true;
}

// The files in the image folder that carry one of our names.
QStringList sessionImages(const QString &folder)
{
    QStringList out;
    const QFileInfoList files = QDir(folder).entryInfoList({QStringLiteral("*.png")}, QDir::Files);
    for (const QFileInfo &file : files) {
        if (!QUuid::fromString(file.completeBaseName()).isNull())
            out.append(file.absoluteFilePath());
    }
    return out;
}

}  // namespace

SessionStore::SessionStore(const QString &root, QObject *parent)
    : QObject(parent), m_root(root), m_lock(root + QStringLiteral("/session.lock"))
{
    m_lock.setStaleLockTime(0);  // only a dead owner makes the lock stale, never its age
    m_pool.setMaxThreadCount(1);  // one serial write queue
}

SessionStore::~SessionStore()
{
    flush();
}

QString SessionStore::sessionDir() const
{
    return m_root + QStringLiteral("/session/v1");
}

QString SessionStore::imageDir() const
{
    return sessionDir() + QStringLiteral("/images");
}

QString SessionStore::imagePath(const QUuid &id) const
{
    return imageDir() + QLatin1Char('/') + idText(id) + QStringLiteral(".png");
}

QString SessionStore::indexPath() const
{
    return sessionDir() + QStringLiteral("/index.json");
}

QString SessionStore::lastError() const
{
    QMutexLocker lock(&m_mutex);
    return m_lastError;
}

void SessionStore::setError(const QString &error)
{
    {
        QMutexLocker lock(&m_mutex);
        if (m_lastError == error)
            return;
        m_lastError = error;
    }
    emit problemChanged(error);
}

SessionStore::Lock SessionStore::acquire()
{
    if (m_lock.isLocked())
        return Lock::Taken;
    if (!ensurePrivateDir(m_root)) {
        setError(QStringLiteral("无法创建会话目录 %1").arg(m_root));
        return Lock::Failed;
    }
    if (m_lock.tryLock(0))
        return Lock::Taken;
    if (m_lock.error() != QLockFile::LockFailedError) {
        setError(QStringLiteral("会话目录 %1 不能写入，贴图只留在内存里").arg(m_root));
        return Lock::Failed;
    }
    qint64 pid = 0;
    QString host, app;
    m_lock.getLockInfo(&pid, &host, &app);
    setError(QStringLiteral("另一个 PinDesk（进程 %1）正在使用会话目录 %2，它退出之前这里的贴图只留在内存里").arg(pid).arg(m_root));
    return Lock::Busy;
}

bool SessionStore::lock(QString *error)
{
    const bool taken = acquire() == Lock::Taken;
    if (!taken && error)
        *error = lastError();
    return taken;
}

void SessionStore::unlock()
{
    flush();
    m_lock.unlock();
    m_access = Access::Unopened;
}

SessionStore::Index SessionStore::readIndex() const
{
    Index out;
    QFile file(indexPath());
    if (!file.exists())
        return out;
    out.status = Index::Status::Bad;
    if (!file.open(QIODevice::ReadOnly)) {
        out.problem = QStringLiteral("无法读取会话索引（%1）").arg(file.errorString());
        return out;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (!doc.isObject()) {
        out.problem = QStringLiteral("会话索引损坏（%1）").arg(parseError.errorString());
        return out;
    }
    const QJsonObject root = doc.object();
    const int version = root.value(QStringLiteral("version")).toInt(-1);
    if (version != kVersion) {
        out.problem = QStringLiteral("会话数据的版本是 %1，本程序只认识版本 %2").arg(version).arg(kVersion);
        return out;
    }
    const QJsonValue pins = root.value(QStringLiteral("pins"));
    const QJsonValue hidden = root.value(QStringLiteral("hidden"));
    if (!pins.isArray() || !(hidden.isArray() || hidden.isUndefined())) {
        out.problem = QStringLiteral("会话索引损坏（缺少贴图列表）");
        return out;
    }
    out.status = Index::Status::Good;
    out.pins = pins.toArray();
    out.hidden = hidden.toArray();
    return out;
}

// Decides whether this store may write. An index that is not understood says nothing about
// which images are still wanted, so it and everything next to it stay as they are.
bool SessionStore::accept(const Index &index)
{
    if (index.status == Index::Status::Bad) {
        m_access = Access::Protected;
        setError(QStringLiteral("%1。原有文件保留在 %2，本次运行不保存会话；不再需要它们时用“清除本地会话”删除").arg(index.problem, sessionDir()));
        return false;
    }
    if (m_lock.isLocked()) {
        m_access = Access::Ready;
        setError(QString());
    }
    return true;
}

SessionStore::LoadResult SessionStore::load()
{
    flush();
    LoadResult out;
    if (!QDir(m_root).exists())
        return out;  // nothing was ever saved; the first save() creates and locks the folder
    switch (acquire()) {
    case Lock::Taken:
        break;
    case Lock::Busy:
        m_access = Access::Busy;
        return out;
    case Lock::Failed:
        break;  // e.g. a full disk: the pins can still be shown, only not saved
    }
    const Index index = readIndex();
    out.found = index.status != Index::Status::Missing;
    if (!accept(index))
        return out;
    if (!out.found) {
        const qsizetype orphans = sessionImages(imageDir()).size();
        if (orphans > 0)
            out.warnings.append(QStringLiteral("会话索引不见了，%1 里的 %2 张图片没有恢复，已原样保留").arg(imageDir()).arg(orphans));
    }

    QSet<QUuid> seen;
    Kept kept;
    QSet<QUuid> keptIds;
    for (const QJsonValue &value : index.pins) {
        const QJsonObject o = value.toObject();
        const QUuid id = QUuid::fromString(o.value(QStringLiteral("id")).toString());
        if (id.isNull() || seen.contains(id) || keptIds.contains(id)) {
            out.warnings.append(QStringLiteral("跳过一个没有有效标识的条目"));
            continue;
        }
        // The image always lives at images/<uuid>.png; a path from the index is not trusted.
        const QString path = imagePath(id);
        const QImage image = readImage(path);
        if (image.isNull()) {
            if (QFileInfo::exists(path)) {
                // Perhaps only unreadable right now: the file and its entry stay for the next start.
                kept.pins.append(o);
                keptIds.insert(id);
                out.warnings.append(QStringLiteral("一张贴图没有恢复：读不出 %1，文件已保留").arg(path));
            } else {
                out.warnings.append(QStringLiteral("一张贴图没有恢复：图片 %1 不见了").arg(path));
            }
            continue;
        }
        PinState s;
        s.id = id;
        s.image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        s.baseSize = QSizeF(o.value(QStringLiteral("baseWidth")).toDouble(), o.value(QStringLiteral("baseHeight")).toDouble());
        if (!(s.baseSize.width() > 0) || !(s.baseSize.height() > 0))
            s.baseSize = image.size();
        s.zoom = qBound(0.1, o.value(QStringLiteral("zoom")).toDouble(1.0), 8.0);
        s.opacity = qBound(0.2, o.value(QStringLiteral("opacity")).toDouble(1.0), 1.0);
        s.compact = o.value(QStringLiteral("compact")).toBool();
        s.compactAnchorPx = QPointF(o.value(QStringLiteral("anchorX")).toDouble(), o.value(QStringLiteral("anchorY")).toDouble());
        s.screenName = o.value(QStringLiteral("screen")).toString();
        s.hasPos = o.value(QStringLiteral("hasPos")).toBool();
        s.pos = QPoint(o.value(QStringLiteral("x")).toInt(), o.value(QStringLiteral("y")).toInt());
        s.screenSize = QSize(o.value(QStringLiteral("screenWidth")).toInt(), o.value(QStringLiteral("screenHeight")).toInt());
        seen.insert(id);
        out.snapshot.pins.append(s);
    }
    for (const QJsonValue &value : index.hidden) {
        const QUuid id = QUuid::fromString(value.toString());
        if (seen.contains(id))
            out.snapshot.hidden.insert(id);
        else if (keptIds.contains(id))
            kept.hidden.append(value);
    }
    m_kept = kept;
    QMutexLocker lock(&m_mutex);
    m_ours = seen;
    return out;
}

void SessionStore::save(const Snapshot &snapshot)
{
    if (m_access == Access::Protected)
        return;
    if (m_access != Access::Ready) {
        // First save without a load(): restoring was switched on just now, or the process that
        // had the folder is gone. Pins it finds there were never closed, so they are kept.
        const Lock taken = acquire();
        if (taken != Lock::Taken) {
            m_access = taken == Lock::Busy ? Access::Busy : Access::Unopened;
            return;
        }
        const Index index = readIndex();
        if (!accept(index))
            return;
        m_kept = {};
        QMutexLocker lock(&m_mutex);
        for (const QJsonValue &value : index.pins) {
            const QUuid id = QUuid::fromString(value.toObject().value(QStringLiteral("id")).toString());
            if (!id.isNull() && !m_ours.contains(id))
                m_kept.pins.append(value);
        }
        m_kept.hidden = index.hidden;
    }
    const quint64 generation = ++m_generation;
    // QImage is implicitly shared, so the snapshot is cheap and the worker only reads it.
    m_pool.start([this, snapshot, kept = m_kept, generation] { writeNow(snapshot, kept, generation); });
}

void SessionStore::writeNow(const Snapshot &snapshot, const Kept &kept, quint64 generation)
{
    if (generation != m_generation.load())
        return;  // superseded by a later save or by clear()

    if (!ensurePrivateDir(m_root) || !ensurePrivateDir(sessionDir()) || !ensurePrivateDir(imageDir())) {
        setError(QStringLiteral("无法创建会话目录 %1，贴图只留在内存里").arg(sessionDir()));
        return;
    }

    int failed = 0;
    QJsonArray pins;
    QSet<QUuid> current;
    for (const PinState &s : snapshot.pins) {
        const QString path = imagePath(s.id);
        bool onDisk;
        {
            QMutexLocker lock(&m_mutex);
            onDisk = m_ours.contains(s.id);
        }
        // An index must never name an image that is not there, whoever removed it.
        const QFileInfo existing(path);
        if (!onDisk || !existing.isFile() || existing.size() == 0) {
            QSaveFile file(path);
            if (file.open(QIODevice::WriteOnly) && file.setPermissions(kPrivateFile) && s.image.save(&file, "PNG") && file.commit()) {
                QMutexLocker lock(&m_mutex);
                m_ours.insert(s.id);
            } else {
                // The pin stays in memory; it is simply not part of this index.
                ++failed;
                continue;
            }
        }
        QJsonObject o;
        o.insert(QStringLiteral("id"), idText(s.id));
        o.insert(QStringLiteral("image"), QStringLiteral("images/") + idText(s.id) + QStringLiteral(".png"));
        o.insert(QStringLiteral("baseWidth"), s.baseSize.width());
        o.insert(QStringLiteral("baseHeight"), s.baseSize.height());
        o.insert(QStringLiteral("zoom"), s.zoom);
        o.insert(QStringLiteral("opacity"), s.opacity);
        o.insert(QStringLiteral("compact"), s.compact);
        o.insert(QStringLiteral("anchorX"), s.compactAnchorPx.x());
        o.insert(QStringLiteral("anchorY"), s.compactAnchorPx.y());
        o.insert(QStringLiteral("screen"), s.screenName);
        o.insert(QStringLiteral("hasPos"), s.hasPos);
        o.insert(QStringLiteral("x"), s.pos.x());
        o.insert(QStringLiteral("y"), s.pos.y());
        o.insert(QStringLiteral("screenWidth"), s.screenSize.width());
        o.insert(QStringLiteral("screenHeight"), s.screenSize.height());
        if (s.hasPos && !s.screenSize.isEmpty()) {
            // Normalised offset, used when the pin has to move to a screen of another size.
            o.insert(QStringLiteral("nx"), double(s.pos.x()) / s.screenSize.width());
            o.insert(QStringLiteral("ny"), double(s.pos.y()) / s.screenSize.height());
        }
        o.insert(QStringLiteral("order"), s.order);
        pins.append(o);
        current.insert(s.id);
    }

    if (generation != m_generation.load())
        return;

    QSet<QUuid> named = current;
    for (const QJsonValue &value : kept.pins) {
        const QUuid id = QUuid::fromString(value.toObject().value(QStringLiteral("id")).toString());
        if (named.contains(id))
            continue;
        named.insert(id);
        pins.append(value);
    }
    QJsonArray hidden;
    for (const QUuid &id : snapshot.hidden) {
        if (current.contains(id))
            hidden.append(idText(id));
    }
    for (const QJsonValue &value : kept.hidden) {
        const QUuid id = QUuid::fromString(value.toString());
        if (named.contains(id) && !current.contains(id))
            hidden.append(idText(id));
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), kVersion);
    root.insert(QStringLiteral("app"), QStringLiteral("pindesk"));
    root.insert(QStringLiteral("pins"), pins);
    root.insert(QStringLiteral("hidden"), hidden);

    QSaveFile index(indexPath());
    if (!index.open(QIODevice::WriteOnly) || !index.setPermissions(kPrivateFile)
        || index.write(QJsonDocument(root).toJson()) < 0 || !index.commit()) {
        setError(QStringLiteral("无法写入会话索引（%1），最近的改动只留在内存里").arg(index.errorString()));
        return;
    }

    // Only after the index no longer refers to them: remove the images of closed pins. Files
    // this store knows nothing about are left alone, whatever they are called.
    int leftover = 0;
    QSet<QUuid> closed;
    {
        QMutexLocker lock(&m_mutex);
        closed = m_ours - named;
    }
    for (const QUuid &id : std::as_const(closed)) {
        const QString path = imagePath(id);
        if (QFile::exists(path) && !QFile::remove(path)) {
            ++leftover;  // tried again after the next save
            continue;
        }
        QMutexLocker lock(&m_mutex);
        m_ours.remove(id);
    }

    if (failed > 0)
        setError(QStringLiteral("有 %1 张贴图没能写入 %2，只留在内存里").arg(failed).arg(imageDir()));
    else if (leftover > 0)
        setError(QStringLiteral("有 %1 张已关闭贴图的图片没能从 %2 删除").arg(leftover).arg(imageDir()));
    else
        setError(QString());
}

bool SessionStore::clear(QString *error)
{
    ++m_generation;  // queued writes become no-ops
    flush();
    if (QDir(m_root).exists() && acquire() != Lock::Taken) {
        if (error)
            *error = QStringLiteral("没有清除。%1").arg(lastError());
        return false;
    }
    // Everything with one of our names goes, also images no index mentions any more.
    int leftover = 0;
    const QStringList files = sessionImages(imageDir());
    for (const QString &file : files) {
        if (!QFile::remove(file))
            ++leftover;
    }
    if (QFile::exists(indexPath()) && !QFile::remove(indexPath()))
        ++leftover;
    QDir().rmdir(imageDir());  // only when empty
    QDir().rmdir(sessionDir());
    QDir().rmdir(m_root + QStringLiteral("/session"));

    m_kept = {};
    m_access = Access::Unopened;
    {
        QMutexLocker lock(&m_mutex);
        m_ours.clear();
    }
    setError(QString());
    if (leftover > 0 && error)
        *error = QStringLiteral("有 %1 个文件没能删除，还在 %2").arg(leftover).arg(sessionDir());
    return leftover == 0;
}

void SessionStore::flush()
{
    m_pool.waitForDone();
}

}  // namespace pd
