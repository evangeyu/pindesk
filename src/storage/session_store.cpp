// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "storage/session_store.h"

#include "core/i18n.h"
#include "storage/image_files.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>
#include <QSaveFile>

#include <cmath>
#include <filesystem>
#include <system_error>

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

bool certainlyMissing(const QString &path)
{
    return presenceOf(path) == Presence::Missing;
}

struct ImageList {
    QStringList files;  // the files in the image folder that carry one of our names
    QString problem;    // why the list may be incomplete
};
// Qt lists a folder it cannot read as an empty one, so this does not use QDir.
ImageList sessionImages(const QString &folder)
{
    ImageList out;
    if (certainlyMissing(folder))
        return out;
    std::error_code error;
    std::filesystem::directory_iterator entry(QFileInfo(folder).filesystemFilePath(), error);
    for (; !error && entry != std::filesystem::directory_iterator(); entry.increment(error)) {
        // Exactly our name: a copy that somebody put there, like "<uuid>-copy.png", is not ours.
        const QFileInfo file(entry->path());
        const QUuid id = QUuid::fromString(file.completeBaseName());
        if (!id.isNull() && file.fileName() == idText(id) + QStringLiteral(".png"))
            out.files.append(file.absoluteFilePath());
    }
    if (error)
        out.problem = QString::fromLocal8Bit(error.message().c_str());
    return out;
}

// Reads the fields of one pin. A value that is missing gets its default; one that makes no
// sense gets it too, and is remembered so that the user hears of it.
class Fields
{
public:
    explicit Fields(const QJsonObject &object) : m_object(object) {}

    double number(const char *name, double fallback, double min, double max)
    {
        const QJsonValue value = m_object.value(QLatin1String(name));
        if (value.isUndefined())
            return fallback;
        if (!value.isDouble() || !(value.toDouble() >= min) || !(value.toDouble() <= max)) {
            m_bad.append(QLatin1String(name));
            return fallback;
        }
        return value.toDouble();
    }
    bool flag(const char *name)
    {
        const QJsonValue value = m_object.value(QLatin1String(name));
        if (!value.isUndefined() && !value.isBool())
            m_bad.append(QLatin1String(name));
        return value.toBool();
    }
    QString text(const char *name)
    {
        const QJsonValue value = m_object.value(QLatin1String(name));
        if (!value.isUndefined() && !value.isString())
            m_bad.append(QLatin1String(name));
        return value.toString();
    }
    // The part of an image of this size that is shown; empty stands for all of it.
    QRect crop(const QSize &image)
    {
        const QString names[] = {QStringLiteral("cropX"), QStringLiteral("cropY"), QStringLiteral("cropWidth"),
                                 QStringLiteral("cropHeight")};
        int numbers[4] = {};
        int given = 0;
        bool good = true;
        for (int i = 0; i < 4; ++i) {
            const QJsonValue value = m_object.value(names[i]);
            given += value.isUndefined() ? 0 : 1;
            numbers[i] = value.toInt(-1);  // also for a number with a fraction
            good = good && numbers[i] >= 0;
        }
        if (given == 0)
            return {};
        const QRect part(numbers[0], numbers[1], numbers[2], numbers[3]);
        if (!good || part.isEmpty() || !QRect(QPoint(0, 0), image).contains(part)) {
            m_bad.append(QStringLiteral("crop"));
            return {};
        }
        return part.size() == image ? QRect() : part;
    }
    // What was drawn on an image of this size: x, y, width, height and the line of each box.
    QList<Box> boxes(const QSize &image)
    {
        const QJsonValue value = m_object.value(QStringLiteral("boxes"));
        bool good = value.isUndefined() || value.isArray();
        QList<Box> out;
        for (const QJsonValue &entry : value.toArray()) {
            const QJsonArray given = entry.toArray();
            int numbers[5] = {};
            bool usable = given.size() == 5;
            for (int i = 0; i < 5; ++i) {
                numbers[i] = given.at(i).toInt(-1);
                usable = usable && numbers[i] >= 0;
            }
            const QRect rect(numbers[0], numbers[1], numbers[2], numbers[3]);
            const int line = numbers[4];
            if (usable && !rect.isEmpty() && QRect(QPoint(0, 0), image).contains(rect) && line > 0 && line <= qMax(image.width(), image.height()))
                out.append({rect, line});
            else
                good = false;  // the others are still shown
        }
        if (!good)
            m_bad.append(QStringLiteral("boxes"));
        return out;
    }
    int rotation()
    {
        const QJsonValue value = m_object.value(QStringLiteral("rotation"));
        const int angle = value.toInt(-1);
        if (value.isUndefined())
            return 0;
        if (angle != 0 && angle != 90 && angle != 180 && angle != 270) {
            m_bad.append(QStringLiteral("rotation"));
            return 0;
        }
        return angle;
    }
    const QStringList &bad() const { return m_bad; }

private:
    QJsonObject m_object;
    QStringList m_bad;
};

}  // namespace

Presence presenceOf(const QString &path)
{
    std::error_code error;
    switch (std::filesystem::symlink_status(QFileInfo(path).filesystemFilePath(), error).type()) {
    case std::filesystem::file_type::not_found:
        return Presence::Missing;
    case std::filesystem::file_type::none:
        return Presence::Unknown;
    default:
        return Presence::There;
    }
}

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
        setError(i18n("Cannot create the session folder %1").arg(m_root));
        return Lock::Failed;
    }
    if (m_lock.tryLock(0))
        return Lock::Taken;
    if (m_lock.error() != QLockFile::LockFailedError) {
        setError(i18n("The session folder %1 is not writable; pins only stay in memory").arg(m_root));
        return Lock::Failed;
    }
    qint64 pid = 0;
    QString host, app;
    m_lock.getLockInfo(&pid, &host, &app);
    setError(i18n("Another PinDesk (process %1) is using the session folder %2; until it ends, the pins here only stay in memory")
                 .arg(pid).arg(m_root));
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
    if (certainlyMissing(indexPath()))
        return out;
    QFile file(indexPath());
    out.status = Index::Status::Bad;
    if (!file.open(QIODevice::ReadOnly)) {
        out.problem = i18n("Cannot read the session index (%1)").arg(file.errorString());
        return out;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (!doc.isObject()) {
        out.problem = i18n("The session index is damaged (%1)").arg(parseError.errorString());
        return out;
    }
    const QJsonObject root = doc.object();
    const int version = root.value(QStringLiteral("version")).toInt(-1);
    if (version != kVersion) {
        out.problem = i18n("The session data has version %1; this program only knows version %2").arg(version).arg(kVersion);
        return out;
    }
    const QJsonValue pins = root.value(QStringLiteral("pins"));
    const QJsonValue hidden = root.value(QStringLiteral("hidden"));
    if (!pins.isArray() || !(hidden.isArray() || hidden.isUndefined())) {
        out.problem = i18n("The session index is damaged (the list of pins is missing)");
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
        setError(i18n("%1. The existing files stay in %2, and the session is not saved during this run; when they are no longer needed, "
                      "delete them with “Clear local session”").arg(index.problem, sessionDir()));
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
        const qsizetype orphans = sessionImages(imageDir()).files.size();
        if (orphans > 0)
            out.warnings.append(i18n("The session index is gone. Images in %1 that were not restored and stay as they are: %2")
                                    .arg(imageDir()).arg(orphans));
    }

    QSet<QUuid> seen;
    Kept kept;
    QSet<QUuid> keptIds;
    for (const QJsonValue &value : index.pins) {
        const QJsonObject o = value.toObject();
        const QUuid id = QUuid::fromString(o.value(QStringLiteral("id")).toString());
        if (id.isNull() || seen.contains(id) || keptIds.contains(id)) {
            out.warnings.append(i18n("An entry without a valid identifier was skipped"));
            continue;
        }
        // The image always lives at images/<uuid>.png; a path from the index is not trusted.
        const QString path = imagePath(id);
        const QImage image = readImage(path);
        if (image.isNull()) {
            if (!certainlyMissing(path)) {
                // Perhaps only unreadable right now: the file and its entry stay for the next start.
                kept.pins.append(o);
                keptIds.insert(id);
                out.warnings.append(i18n("A pin was not restored: %1 cannot be read; its record stays and is tried again at the next "
                                         "start").arg(path));
            } else {
                out.warnings.append(i18n("A pin was not restored: the image %1 is gone").arg(path));
            }
            continue;
        }
        PinState s;
        s.id = id;
        s.image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        Fields fields(o);
        constexpr double kFar = 1e6;  // beyond any desktop
        s.baseSize = QSizeF(fields.number("baseWidth", 0, 1e-3, kFar), fields.number("baseHeight", 0, 1e-3, kFar));
        if (!(s.baseSize.width() > 0) || !(s.baseSize.height() > 0))
            s.baseSize = image.size();
        s.crop = fields.crop(image.size());
        s.orientation = {fields.rotation(), fields.flag("mirrored")};
        s.boxes = fields.boxes(image.size());
        s.zoom = fields.number("zoom", 1.0, PinState::kMinZoom, PinState::kMaxZoom);
        s.opacity = fields.number("opacity", 1.0, PinState::kMinOpacity, 1.0);
        s.compact = fields.flag("compact");
        s.compactAnchorPx = QPointF(fields.number("anchorX", 0, -kFar, kFar), fields.number("anchorY", 0, -kFar, kFar));
        s.screenName = fields.text("screen");
        s.hasPos = fields.flag("hasPos");
        s.pos = QPointF(fields.number("x", 0, -kFar, kFar), fields.number("y", 0, -kFar, kFar)).toPoint();
        s.screenSize = QSizeF(fields.number("screenWidth", 0, 0, kFar), fields.number("screenHeight", 0, 0, kFar)).toSize();
        if (!fields.bad().isEmpty()) {
            out.warnings.append(i18n("The record of a pin has wrong values (%1), which were replaced by defaults: %2")
                                    .arg(fields.bad().join(i18n(", ")), path));
        }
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
    m_savedPins = int(seen.size());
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
            if (!id.isNull() && !m_ours.contains(id) && !certainlyMissing(imagePath(id)))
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
        setError(i18n("Cannot create the session folder %1; pins only stay in memory").arg(sessionDir()));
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
        // Older versions do not know these and show the image without them.
        if (!s.crop.isEmpty()) {
            o.insert(QStringLiteral("cropX"), s.crop.x());
            o.insert(QStringLiteral("cropY"), s.crop.y());
            o.insert(QStringLiteral("cropWidth"), s.crop.width());
            o.insert(QStringLiteral("cropHeight"), s.crop.height());
        }
        if (!s.orientation.isPlain()) {
            o.insert(QStringLiteral("rotation"), s.orientation.rotation);
            o.insert(QStringLiteral("mirrored"), s.orientation.mirrored);
        }
        if (!s.boxes.isEmpty()) {
            QJsonArray boxes;
            for (const Box &box : s.boxes)
                boxes.append(QJsonArray{box.rect.x(), box.rect.y(), box.rect.width(), box.rect.height(), box.line});
            o.insert(QStringLiteral("boxes"), boxes);
        }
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
        setError(i18n("Cannot write the session index (%1); the latest changes only stay in memory").arg(index.errorString()));
        return;
    }

    m_savedPins = int(current.size());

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
        setError(i18n("Pins that could not be written to %2 and only stay in memory: %1").arg(failed).arg(imageDir()));
    else if (leftover > 0)
        setError(i18n("Images of closed pins that could not be deleted from %2: %1").arg(leftover).arg(imageDir()));
    else
        setError(QString());
}

SessionStore::Cleared SessionStore::clear(QString *error)
{
    ++m_generation;  // queued writes become no-ops
    flush();
    QString ignored;
    QString &why = error ? *error : ignored;
    if (QDir(m_root).exists() && acquire() != Lock::Taken) {
        why = i18n("Nothing was cleared. %1").arg(lastError());
        return Cleared::Nothing;
    }
    // Everything with one of our names goes, also images no index mentions any more. What
    // cannot even be listed must not be reported as gone.
    const ImageList images = sessionImages(imageDir());
    if (!images.problem.isEmpty()) {
        why = i18n("Nothing was cleared: cannot look at %1 (%2); the images in it are still there").arg(imageDir(), images.problem);
        return Cleared::Nothing;
    }
    QStringList left;
    int removed = 0;
    for (const QString &file : images.files + QStringList{indexPath()}) {
        if (certainlyMissing(file))
            continue;
        if (QFile::remove(file))
            ++removed;
        else
            left.append(file);
    }
    if (!left.isEmpty()) {
        constexpr int kNamed = 5;
        why = i18n("Files that could not be deleted: %1\n"
                   "%2").arg(left.size()).arg(left.first(qMin(kNamed, left.size())).join(QLatin1Char('\n')));
        if (left.size() > kNamed)
            why += i18n("\n… all in %1").arg(sessionDir());
        if (removed == 0) {
            why = i18n("Nothing was cleared: ") + why;
            return Cleared::Nothing;
        }
    }
    QDir().rmdir(imageDir());  // only when empty
    QDir().rmdir(sessionDir());
    QDir().rmdir(m_root + QStringLiteral("/session"));

    m_kept = {};
    m_savedPins = 0;
    m_access = Access::Unopened;
    {
        QMutexLocker lock(&m_mutex);
        m_ours.clear();
    }
    setError(left.isEmpty() ? QString() : why);
    return left.isEmpty() ? Cleared::All : Cleared::Partly;
}

void SessionStore::flush()
{
    m_pool.waitForDone();
}

}  // namespace pd
