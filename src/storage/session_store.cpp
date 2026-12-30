// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "storage/session_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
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

}  // namespace

SessionStore::SessionStore(const QString &root) : m_root(root)
{
    m_pool.setMaxThreadCount(1);  // one serial write queue
}

SessionStore::~SessionStore()
{
    flush();
}

QString SessionStore::indexPath() const
{
    return m_root + QStringLiteral("/session/v1/index.json");
}

QString SessionStore::lastError() const
{
    QMutexLocker lock(&m_mutex);
    return m_lastError;
}

void SessionStore::setError(const QString &error)
{
    QMutexLocker lock(&m_mutex);
    m_lastError = error;
}

SessionStore::LoadResult SessionStore::load()
{
    flush();
    LoadResult out;
    QFile file(indexPath());
    if (!file.exists())
        return out;
    out.found = true;
    if (!file.open(QIODevice::ReadOnly)) {
        out.warnings.append(QStringLiteral("无法读取会话索引：%1").arg(file.errorString()));
        return out;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (!doc.isObject()) {
        out.warnings.append(QStringLiteral("会话索引损坏：%1").arg(parseError.errorString()));
        return out;
    }
    const QJsonObject root = doc.object();
    const int version = root.value(QStringLiteral("version")).toInt(-1);
    if (version != kVersion) {
        // Unknown layout: leave the files alone so the version that wrote them can still read them.
        out.readOnly = true;
        m_readOnly = true;
        out.warnings.append(QStringLiteral("会话数据的版本是 %1，本程序只认识版本 %2，已保留不动").arg(version).arg(kVersion));
        return out;
    }

    const QString base = QFileInfo(indexPath()).absolutePath();
    QSet<QUuid> seen;
    const QJsonArray pins = root.value(QStringLiteral("pins")).toArray();
    for (const QJsonValue &value : pins) {
        const QJsonObject o = value.toObject();
        const QUuid id = QUuid::fromString(o.value(QStringLiteral("id")).toString());
        if (id.isNull() || seen.contains(id)) {
            out.warnings.append(QStringLiteral("跳过一个没有有效标识的条目"));
            continue;
        }
        // The image always lives at images/<uuid>.png; a path from the index is not trusted.
        const QString imagePath = base + QStringLiteral("/images/") + idText(id) + QStringLiteral(".png");
        QImage image(imagePath);
        if (image.isNull()) {
            out.warnings.append(QStringLiteral("跳过 %1：图片缺失或无法解码").arg(idText(id)));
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
    const QJsonArray hidden = root.value(QStringLiteral("hidden")).toArray();
    for (const QJsonValue &value : hidden) {
        const QUuid id = QUuid::fromString(value.toString());
        if (seen.contains(id))
            out.snapshot.hidden.insert(id);
    }
    {
        QMutexLocker lock(&m_mutex);
        m_written = seen;
    }
    return out;
}

void SessionStore::save(const Snapshot &snapshot)
{
    if (m_readOnly)
        return;
    const quint64 generation = ++m_generation;
    // QImage is implicitly shared, so the snapshot is cheap and the worker only reads it.
    m_pool.start([this, snapshot, generation] { writeNow(snapshot, generation); });
}

void SessionStore::writeNow(const Snapshot &snapshot, quint64 generation)
{
    if (generation != m_generation.load())
        return;  // superseded by a later save or by clear()

    const QString base = m_root + QStringLiteral("/session/v1");
    const QString images = base + QStringLiteral("/images");
    if (!ensurePrivateDir(m_root) || !ensurePrivateDir(base) || !ensurePrivateDir(images)) {
        setError(QStringLiteral("无法创建会话目录 %1").arg(base));
        return;
    }

    QStringList failed;
    QJsonArray pins;
    QSet<QUuid> current;
    for (const PinState &s : snapshot.pins) {
        const QString name = idText(s.id) + QStringLiteral(".png");
        bool onDisk;
        {
            QMutexLocker lock(&m_mutex);
            onDisk = m_written.contains(s.id);
        }
        if (!onDisk) {
            QSaveFile file(images + QLatin1Char('/') + name);
            if (file.open(QIODevice::WriteOnly) && s.image.save(&file, "PNG") && file.commit()) {
                QFile::setPermissions(file.fileName(), kPrivateFile);
                QMutexLocker lock(&m_mutex);
                m_written.insert(s.id);
            } else {
                // The pin stays in memory; it is simply not part of this index.
                failed.append(idText(s.id));
                continue;
            }
        }
        QJsonObject o;
        o.insert(QStringLiteral("id"), idText(s.id));
        o.insert(QStringLiteral("image"), QStringLiteral("images/") + name);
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

    QJsonArray hidden;
    for (const QUuid &id : snapshot.hidden) {
        if (current.contains(id))
            hidden.append(idText(id));
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), kVersion);
    root.insert(QStringLiteral("app"), QStringLiteral("pindesk"));
    root.insert(QStringLiteral("pins"), pins);
    root.insert(QStringLiteral("hidden"), hidden);

    QSaveFile index(base + QStringLiteral("/index.json"));
    if (!index.open(QIODevice::WriteOnly) || index.write(QJsonDocument(root).toJson()) < 0 || !index.commit()) {
        setError(QStringLiteral("无法写入会话索引：%1").arg(index.errorString()));
        return;
    }
    QFile::setPermissions(index.fileName(), kPrivateFile);

    // Only after the index no longer refers to them: remove images of closed pins.
    const QStringList files = QDir(images).entryList({QStringLiteral("*.png")}, QDir::Files);
    for (const QString &file : files) {
        const QUuid id = QUuid::fromString(QFileInfo(file).completeBaseName());
        if (id.isNull() || current.contains(id))
            continue;  // not ours by name, or still in use
        QFile::remove(images + QLatin1Char('/') + file);
        QMutexLocker lock(&m_mutex);
        m_written.remove(id);
    }

    setError(failed.isEmpty() ? QString()
                              : QStringLiteral("以下贴图没能写入磁盘，仅保留在内存中：%1").arg(failed.join(QStringLiteral(", "))));
}

void SessionStore::clear()
{
    ++m_generation;  // queued writes become no-ops
    flush();
    const QString base = m_root + QStringLiteral("/session/v1");
    const QString images = base + QStringLiteral("/images");
    const QStringList files = QDir(images).entryList({QStringLiteral("*.png")}, QDir::Files);
    for (const QString &file : files) {
        if (!QUuid::fromString(QFileInfo(file).completeBaseName()).isNull())
            QFile::remove(images + QLatin1Char('/') + file);
    }
    QFile::remove(base + QStringLiteral("/index.json"));
    QDir().rmdir(images);
    QDir().rmdir(base);
    QDir().rmdir(m_root + QStringLiteral("/session"));
    QMutexLocker lock(&m_mutex);
    m_written.clear();
    m_lastError.clear();
    m_readOnly = false;
}

void SessionStore::flush()
{
    m_pool.waitForDone();
}

}  // namespace pd
