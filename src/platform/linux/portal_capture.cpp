// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "platform/linux/portal_capture.h"

#include "core/screen_layout.h"
#include "platform/linux/portal_bus.h"
#include "storage/image_files.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRandomGenerator>
#include <QScreen>
#include <QUrl>

#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace pd {

namespace {
const QString kService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kScreenshot = QStringLiteral("org.freedesktop.portal.Screenshot");
const QString kRequest = QStringLiteral("org.freedesktop.portal.Request");

// Whether the file named in the portal's reply is one it made for this request: a regular
// file of this user (no link to something else), created after the request was sent. When
// in doubt the answer is no, e.g. where the file system stores whole seconds only; the file then
// stays where the portal put it, and the user is told.
bool madeForRequest(const QString &path, qint64 askedMs)
{
    struct stat st;
    if (::lstat(QFile::encodeName(path).constData(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != ::geteuid() || st.st_nlink != 1)
        return false;
    const QFileInfo info(path);
    const QDateTime born = info.birthTime();
    return (born.isValid() ? born : info.lastModified()).toMSecsSinceEpoch() >= askedMs;
}

// The clock files are stamped with. It moves in steps of a few milliseconds, so the precise one
// can already be ahead of a file that is created later.
qint64 fileClockMs()
{
    timespec now{};
    ::clock_gettime(CLOCK_REALTIME_COARSE, &now);
    return qint64(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
}
}  // namespace

PortalScreenCapture::PortalScreenCapture(QObject *parent) : CaptureBackend(parent)
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        if (!m_active)
            return;
        // Tell the portal we are no longer waiting, then give up locally.
        portal::bus().asyncCall(
            QDBusMessage::createMethodCall(kService, m_handlePath, kRequest, QStringLiteral("Close")));
        fail(QStringLiteral("等待系统截图超时"));
    });
}

void PortalScreenCapture::subscribe(const QString &path)
{
    m_handlePath = path;
    portal::bus().connect(kService, path, kRequest, QStringLiteral("Response"), this,
                                          SLOT(onResponse(uint, QVariantMap)));
}

void PortalScreenCapture::unsubscribe()
{
    if (m_handlePath.isEmpty())
        return;
    portal::bus().disconnect(kService, m_handlePath, kRequest, QStringLiteral("Response"), this,
                                             SLOT(onResponse(uint, QVariantMap)));
    m_handlePath.clear();
}

void PortalScreenCapture::begin(quint64 requestId)
{
    cancel();
    m_requestId = requestId;
    m_notes.clear();
    m_leftBehind.clear();
    request(false);
}

void PortalScreenCapture::request(bool interactive)
{
    QDBusConnection bus = portal::bus();
    if (!bus.isConnected()) {
        m_active = true;
        fail(QStringLiteral("没有会话总线，无法使用系统截图"));
        return;
    }
    m_active = true;
    m_interactive = interactive;
    m_startedMs = fileClockMs();
    const quint64 generation = ++m_generation;

    // Subscribe to the expected request path before calling, so the answer cannot be missed.
    const QString token = QStringLiteral("pindesk_%1").arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
    QString sender = bus.baseService();
    if (sender.startsWith(QLatin1Char(':')))
        sender.remove(0, 1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    subscribe(QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    options.insert(QStringLiteral("interactive"), interactive);  // a preference; the desktop may still ask
    options.insert(QStringLiteral("modal"), false);
    QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kScreenshot, QStringLiteral("Screenshot"));
    call << QString() << options;

    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, 30000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (generation != m_generation || !m_active)
            return;
        const QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            fail(QStringLiteral("系统截图接口不可用：%1").arg(reply.error().message()));
            return;
        }
        const QString actual = reply.value().path();
        if (actual != m_handlePath) {
            // Old portals choose their own path; listen there instead.
            unsubscribe();
            subscribe(actual);
        }
    });
    // An authorisation dialog may be showing; the interactive mode waits for the user anyway.
    m_timeout.start(interactive ? 5 * 60 * 1000 : 60 * 1000);
}

void PortalScreenCapture::cancel()
{
    ++m_generation;
    m_timeout.stop();
    if (m_active && !m_handlePath.isEmpty()) {
        portal::bus().asyncCall(
            QDBusMessage::createMethodCall(kService, m_handlePath, kRequest, QStringLiteral("Close")));
    }
    unsubscribe();
    m_active = false;
}

void PortalScreenCapture::finish(CaptureResult result)
{
    result.leftBehind = m_leftBehind.join(QStringLiteral("；"));
    m_timeout.stop();
    unsubscribe();
    m_active = false;
    ++m_generation;
    emit finished(m_requestId, result);
}

void PortalScreenCapture::fail(const QString &error)
{
    CaptureResult result;
    result.backend = name();
    result.status = CaptureResult::Status::Failed;
    result.error = error;
    result.notes = m_notes;
    finish(result);
}

void PortalScreenCapture::onResponse(uint response, const QVariantMap &results)
{
    if (!m_active)
        return;
    m_timeout.stop();
    if (response == 1) {
        CaptureResult result;
        result.backend = name();
        result.status = CaptureResult::Status::Cancelled;
        result.error = QStringLiteral("系统截图被取消或被拒绝");
        finish(result);
        return;
    }
    if (response != 0) {
        fail(QStringLiteral("系统截图失败（代码 %1）").arg(response));
        return;
    }
    const QUrl url(results.value(QStringLiteral("uri")).toString());
    if (!url.isLocalFile()) {
        fail(QStringLiteral("系统截图没有返回本地文件"));
        return;
    }
    const QString path = url.toLocalFile();
    QString why;
    const QImage image = readImage(path, &why);

    if (image.isNull()) {
        fail(QStringLiteral("系统截图的结果无法解码：%1（文件 %2）").arg(why, path));
        return;
    }
    // KDE's portal leaves its picture of the whole desktop in the Pictures folder. It is
    // removed once its content is safely in memory, and only when it was made for this request.
    if (m_removeFile) {
        QFile file(path);
        if (!madeForRequest(path, m_startedMs))
            m_leftBehind.append(QStringLiteral("系统截图返回的图片 %1 不能确认是这次产生的，没有删除").arg(path));
        else if (!file.remove())
            m_leftBehind.append(QStringLiteral("系统截图留下的桌面图片没能删除：%1（%2）").arg(path, file.errorString()));
    }
    handleImage(image);
}

void PortalScreenCapture::handleImage(const QImage &source)
{
    QImage image = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(1.0);

    CaptureResult result;
    result.backend = name();
    result.notes = m_notes;

    if (m_interactive) {
        // The user already chose in the system's own dialog. Where that region was on the
        // desktop is unknown, so it is pinned as it is.
        result.status = CaptureResult::Status::Ok;
        result.preselected = image;
        finish(result);
        return;
    }

    QList<ScreenInfo> infos;
    const QList<QScreen *> screens = QGuiApplication::screens();
    const bool roundedUp = QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
    for (QScreen *s : screens)
        infos.append({s->name(), s->geometry(), s->devicePixelRatio(), roundedUp});
    const SplitResult split = splitDesktopImage(image.size(), infos);

    if (split.kind == SplitResult::Kind::Unknown) {
        // Never show the whole desktop squeezed onto one screen. Let the system's own
        // selection take over for this round instead.
        m_notes.append(QStringLiteral("无法把系统返回的整图对应到各显示器（%1），改用系统自带的选择").arg(split.reason));
        unsubscribe();
        request(true);
        return;
    }

    for (const FrameSlice &slice : split.slices) {
        const ScreenInfo &info = infos.at(slice.screenIndex);
        ScreenFrame frame;
        frame.screenName = info.name;
        frame.screenGeometry = info.geometry;
        frame.image = image.copy(slice.sourcePx);
        frame.logicalSize = info.geometry.size();
        // Exact only when the piece is known to have this screen's own pixel density.
        const double ratio = double(slice.sourcePx.width()) / info.geometry.width();
        const bool scaleKnown = !info.dprRoundedUp || info.dpr < 1.5;
        frame.exact = scaleKnown && qAbs(ratio / info.dpr - 1.0) < 0.002;
        const bool plausible = scaleKnown ? frame.exact : (ratio > info.dpr - 1.0 + 0.01 && ratio <= info.dpr + 0.01);
        if (!plausible)
            result.notes.append(QStringLiteral("屏幕 %1 的画面由合成器缩放过（图中 %2 倍，与屏幕自身的缩放不同）")
                                    .arg(info.name).arg(ratio, 0, 'f', 3));
        result.frames.append(frame);
    }
    if (split.kind == SplitResult::Kind::SingleScreen)
        result.notes.append(QStringLiteral("系统只返回了屏幕 %1 的画面").arg(infos.at(split.slices.first().screenIndex).name));
    result.status = CaptureResult::Status::Ok;
    finish(result);
}

}  // namespace pd
