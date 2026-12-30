// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "platform/linux/kwin_capture.h"

#include "core/i18n.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QGuiApplication>
#include <QScreen>

#include <cmath>
#include <cstring>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace pd {

namespace {

const QString kService = QStringLiteral("org.kde.KWin");
const QString kPath = QStringLiteral("/org/kde/KWin/ScreenShot2");
const QString kInterface = QStringLiteral("org.kde.KWin.ScreenShot2");
constexpr qint64 kMaxBytes = 1ll << 30;
constexpr int kWriteTimeoutMs = 4000;

// KWin writes the pixels to the descriptor after it has replied. With a pipe the tail of
// the data can get lost (KWin 6.3 flushes its last buffered chunk without waiting when the
// pipe is full). A memory file never blocks the writer, so the data is always complete,
// and its size tells us when the writer has finished.
int createMemoryFile()
{
    int fd = ::memfd_create("pindesk-frame", MFD_CLOEXEC);
    if (fd >= 0)
        return fd;
    char path[] = "/tmp/pindesk-frame-XXXXXX";
    fd = ::mkostemp(path, O_CLOEXEC);
    if (fd >= 0)
        ::unlink(path);
    return fd;
}

}  // namespace

KWinScreenCapture::KWinScreenCapture(QObject *parent) : CaptureBackend(parent)
{
    m_poll.setInterval(2);
    connect(&m_poll, &QTimer::timeout, this, &KWinScreenCapture::poll);
}

KWinScreenCapture::~KWinScreenCapture()
{
    closeAll();
}

bool KWinScreenCapture::serviceAvailable()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    return bus.isConnected() && bus.interface() && bus.interface()->isServiceRegistered(kService);
}

void KWinScreenCapture::closeAll()
{
    for (Job &job : m_jobs) {
        if (job.fd >= 0) {
            ::close(job.fd);
            job.fd = -1;
        }
    }
}

void KWinScreenCapture::cancel()
{
    ++m_generation;
    m_active = false;
    m_poll.stop();
    closeAll();
    m_jobs.clear();
}

void KWinScreenCapture::begin(quint64 requestId)
{
    cancel();
    m_requestId = requestId;
    m_active = true;
    const quint64 generation = m_generation;

    QDBusConnection bus = QDBusConnection::sessionBus();
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *screen : screens) {
        Job job;
        job.screenName = screen->name();
        job.geometry = screen->geometry();
        job.fd = createMemoryFile();
        m_jobs.append(job);
    }

    for (int i = 0; i < m_jobs.size(); ++i) {
        Job &job = m_jobs[i];
        if (job.fd < 0) {
            job.replied = job.done = true;
            job.error = i18n("Cannot create a buffer for the picture");
            continue;
        }
        QVariantMap options;
        options.insert(QStringLiteral("native-resolution"), true);
        options.insert(QStringLiteral("include-cursor"), false);
        QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("CaptureScreen"));
        call << job.screenName << options << QVariant::fromValue(QDBusUnixFileDescriptor(job.fd));
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, 15000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, generation, i](QDBusPendingCallWatcher *w) { onReply(generation, i, w); });
    }
    finishIfDone();
}

void KWinScreenCapture::onReply(quint64 generation, int index, QDBusPendingCallWatcher *watcher)
{
    watcher->deleteLater();
    if (generation != m_generation || !m_active || index >= m_jobs.size())
        return;
    Job &job = m_jobs[index];
    job.replied = true;
    const QDBusPendingReply<QVariantMap> reply = *watcher;
    if (reply.isError()) {
        job.done = true;
        job.error = reply.error().message();
        // KWin spells it "NoAuthorized".
        job.notAuthorized = reply.error().name().contains(QLatin1String("Authorized"));
        finishIfDone();
        return;
    }
    job.meta = reply.value();
    const qint64 stride = job.meta.value(QStringLiteral("stride")).toLongLong();
    const qint64 height = job.meta.value(QStringLiteral("height")).toLongLong();
    const qint64 width = job.meta.value(QStringLiteral("width")).toLongLong();
    job.expected = stride * height;
    if (job.meta.value(QStringLiteral("type")).toString() != QLatin1String("raw") || width <= 0 || height <= 0
        || width > 32768 || height > 32768 || stride < width || job.expected <= 0 || job.expected > kMaxBytes) {
        job.done = true;
        job.error = i18n("KWin returned an image description that cannot be understood");
        finishIfDone();
        return;
    }
    job.sinceReply.start();
    if (!m_poll.isActive())
        m_poll.start();
    poll();
}

bool KWinScreenCapture::readFrame(Job &job)
{
    const int width = job.meta.value(QStringLiteral("width")).toInt();
    const int height = job.meta.value(QStringLiteral("height")).toInt();
    const qint64 stride = job.meta.value(QStringLiteral("stride")).toLongLong();
    const int formatValue = job.meta.value(QStringLiteral("format")).toInt();
    if (formatValue <= QImage::Format_Invalid || formatValue >= QImage::NImageFormats) {
        job.error = i18n("KWin returned the unknown pixel format %1").arg(formatValue);
        return false;
    }
    QImage image(width, height, QImage::Format(formatValue));
    if (image.isNull() || image.bytesPerLine() > stride) {
        job.error = i18n("Cannot allocate memory for a picture of %1×%2").arg(width).arg(height);
        return false;
    }
    void *map = ::mmap(nullptr, size_t(job.expected), PROT_READ, MAP_SHARED, job.fd, 0);
    if (map == MAP_FAILED) {
        job.error = i18n("Cannot read the picture data");
        return false;
    }
    const auto *src = static_cast<const uchar *>(map);
    const qsizetype lineBytes = image.bytesPerLine();
    for (int y = 0; y < height; ++y)
        std::memcpy(image.scanLine(y), src + qint64(y) * stride, size_t(lineBytes));
    ::munmap(map, size_t(job.expected));

    job.image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    job.image.setDevicePixelRatio(1.0);
    const double scale = job.meta.value(QStringLiteral("scale")).toDouble();
    job.scale = scale > 0 ? scale : 1.0;
    return true;
}

void KWinScreenCapture::poll()
{
    if (!m_active)
        return;
    bool waiting = false;
    for (Job &job : m_jobs) {
        if (!job.replied || job.done)
            continue;
        struct stat st {};
        const bool complete = ::fstat(job.fd, &st) == 0 && st.st_size >= job.expected;
        if (complete) {
            job.ok = readFrame(job);
            job.done = true;
        } else if (job.sinceReply.elapsed() > kWriteTimeoutMs) {
            job.done = true;
            job.error = i18n("The picture data is incomplete (received %1 of %2 bytes)").arg(qint64(st.st_size)).arg(job.expected);
        } else {
            waiting = true;
        }
    }
    if (!waiting)
        m_poll.stop();
    finishIfDone();
}

void KWinScreenCapture::finishIfDone()
{
    if (!m_active)
        return;
    for (const Job &job : std::as_const(m_jobs)) {
        if (!job.done)
            return;
    }
    m_active = false;
    m_poll.stop();

    CaptureResult result;
    result.backend = name();
    QString firstError;
    for (const Job &job : std::as_const(m_jobs)) {
        if (!job.ok) {
            if (firstError.isEmpty())
                firstError = job.error;
            if (job.notAuthorized)
                result.notAuthorized = true;
            else
                result.notes.append(i18n("Screen %1 could not be captured: %2").arg(job.screenName, job.error));
            continue;
        }
        ScreenFrame frame;
        frame.screenName = job.screenName;
        frame.screenGeometry = job.geometry;
        frame.image = job.image;
        // The frame is the output's real pixels, so its logical extent follows from the
        // output scale, not from the rounded logical geometry (3840 / 1.475 is not an integer).
        frame.logicalSize = QSizeF(job.image.width() / job.scale, job.image.height() / job.scale);
        frame.exact = true;
        if (std::abs(frame.logicalSize.width() - job.geometry.width()) > 2.0
            || std::abs(frame.logicalSize.height() - job.geometry.height()) > 2.0) {
            // The layout changed between asking and answering; fit the frame to the screen.
            frame.logicalSize = job.geometry.size();
            frame.exact = false;
        }
        result.frames.append(frame);
    }
    closeAll();
    m_jobs.clear();

    if (result.frames.isEmpty()) {
        result.status = CaptureResult::Status::Failed;
        result.error = result.notAuthorized
            ? i18n("KWin has not allowed this program to capture directly")
            : (firstError.isEmpty() ? i18n("No screen could be captured") : firstError);
    } else {
        result.status = CaptureResult::Status::Ok;
    }
    emit finished(m_requestId, result);
}

}  // namespace pd
