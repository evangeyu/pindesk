// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "platform/linux/portal_capture.h"

#include "core/i18n.h"
#include "core/screen_layout.h"
#include "platform/linux/portal_bus.h"
#include "platform/platform.h"
#include "platform/window_backend.h"
#include "storage/image_files.h"

#include <QCloseEvent>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QScreen>
#include <QUrl>
#include <QWidget>
#include <QWindow>

#include <functional>
#include <utility>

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

// GNOME Shell shows a portal's permission dialog ("Allow PinDesk to Take Screenshots?") only for
// the application that has the focus, and refuses at once otherwise. Other desktops have no such
// rule: there a refusal is a refusal.
bool permissionNeedsFocus()
{
    const platform::SessionInfo info = platform::sessionInfo();
    return info.wayland && info.desktop.contains(QLatin1String("GNOME"), Qt::CaseInsensitive);
}

// GNOME Shell debounces changes to applications/ for 5 seconds before its window tracker can
// match a focused window to a newly installed launcher entry.
bool launcherEntryIsFresh()
{
    const QString entry = platform::installedDesktopEntry();
    if (entry.isEmpty())
        return false;
    const QDateTime stamp = QFileInfo(entry).lastModified();
    return stamp.isValid() && qAbs(stamp.msecsTo(QDateTime::currentDateTime())) < 6000;
}

// Takes the focus briefly for that one-time prompt.
class FocusHelper : public QWidget
{
public:
    FocusHelper(std::function<void()> onFocused, std::function<void()> onCancelled)
        : QWidget(nullptr), m_onFocused(std::move(onFocused)), m_onCancelled(std::move(onCancelled))
    {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose, false);
        setWindowTitle(QStringLiteral("PinDesk"));
        setFixedSize(360, 108);
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            const QRect area = screen->availableGeometry();
            move(area.center() - QPoint(width() / 2, height() / 2));
        }
        // If Mutter withholds focus (no activation token), reveal a clickable prompt.
        connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *) { checkFocus(); });
        QTimer::singleShot(250, this, [this] {
            if (!m_triggered && !m_cancelled && !m_prompt) {
                m_prompt = true;
                update();
            }
        });
    }

    // Nothing is reported from here on; the capture it was made for is over.
    void disarm()
    {
        m_cancelled = true;
        m_onFocused = {};
        m_onCancelled = {};
    }

    void checkFocus()
    {
        if (m_triggered || m_cancelled)
            return;
        QWindow *win = windowHandle();
        if (win && (win->isActive() || QGuiApplication::focusWindow() == win))
            trigger();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(rect(), Qt::transparent);
        if (!m_prompt)
            return;
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(QColor(0x39, 0x83, 0xff), 1.5));
        p.setBrush(QColor(0x15, 0x24, 0x41, 238));
        p.drawRoundedRect(QRectF(rect()).adjusted(2, 2, -2, -2), 12, 12);
        QFont f = font();
        f.setPixelSize(15);
        f.setBold(true);
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(QRectF(16, 20, width() - 32, 30), Qt::AlignCenter, i18n("The first capture needs your permission"));
        f.setPixelSize(13);
        f.setBold(false);
        p.setFont(f);
        p.setPen(QColor(215, 226, 245));
        p.drawText(QRectF(16, 54, width() - 32, 34), Qt::AlignCenter,
                   i18n("Click this window to be asked for it (Esc cancels)"));
    }

    void changeEvent(QEvent *event) override
    {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::ActivationChange)
            checkFocus();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::RightButton) {
            cancel();
            return;
        }
        if (event->button() == Qt::LeftButton) {
            activateWindow();
            trigger();
        }
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Escape)
            cancel();
        else
            QWidget::keyPressEvent(event);
    }

    void closeEvent(QCloseEvent *event) override
    {
        event->accept();
        cancel();
    }

private:
    void trigger()
    {
        if (m_triggered || m_cancelled)
            return;
        m_triggered = true;
        if (m_prompt) {
            m_prompt = false;
            repaint();
            QGuiApplication::sync();
            PlainWindowBackend::runDisplaySyncHook();
        }
        // Give GNOME Shell a moment to update Shell.WindowTracker.focus_app.
        QTimer::singleShot(80, this, [this] {
            if (!m_cancelled && m_onFocused)
                std::exchange(m_onFocused, {})();
        });
    }

    void cancel()
    {
        if (m_triggered || m_cancelled)
            return;
        m_cancelled = true;
        if (m_onCancelled)
            std::exchange(m_onCancelled, {})();
    }

    bool m_prompt = false;
    bool m_triggered = false;
    bool m_cancelled = false;
    std::function<void()> m_onFocused;
    std::function<void()> m_onCancelled;
};
}  // namespace

PortalScreenCapture::PortalScreenCapture(QObject *parent) : CaptureBackend(parent)
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        if (!m_active)
            return;
        // Tell the portal we are no longer waiting, then give up locally.
        if (!m_handlePath.isEmpty() && !m_connection.isEmpty()) {
            QDBusConnection(m_connection).asyncCall(
                QDBusMessage::createMethodCall(kService, m_handlePath, kRequest, QStringLiteral("Close")));
        }
        fail(i18n("The system's screenshot did not arrive in time"));
    });
}

PortalScreenCapture::~PortalScreenCapture()
{
    unsubscribe();
    delete m_focusHelper.data();
}

void PortalScreenCapture::subscribe(const QString &connectionName, const QString &path)
{
    m_connection = connectionName;
    m_handlePath = path;
    portal::hold(m_connection);
    QDBusConnection(m_connection).connect(kService, path, kRequest, QStringLiteral("Response"), this,
                                          SLOT(onResponse(uint, QVariantMap)));
}

void PortalScreenCapture::unsubscribe()
{
    if (m_handlePath.isEmpty())
        return;
    const QString connectionName = std::exchange(m_connection, {});
    const QString path = std::exchange(m_handlePath, {});
    QDBusConnection(connectionName).disconnect(kService, path, kRequest, QStringLiteral("Response"), this,
                                               SLOT(onResponse(uint, QVariantMap)));
    portal::release(connectionName);
}

void PortalScreenCapture::begin(quint64 requestId)
{
    cancel();
    m_requestId = requestId;
    m_retriedFocused = false;
    m_notes.clear();
    m_leftBehind.clear();
    request(false);
}

void PortalScreenCapture::request(bool interactive)
{
    unsubscribe();
    QDBusConnection bus = portal::bus();
    if (!bus.isConnected()) {
        m_active = true;
        fail(i18n("There is no session bus, so the system's screenshot cannot be used"));
        return;
    }
    m_active = true;
    m_interactive = interactive;
    if (interactive)
        closeFocusHelper();  // the system's own window takes over; an invisible one on top is in its way
    m_startedMs = fileClockMs();
    m_attemptClock.restart();
    const quint64 generation = ++m_generation;

    // Subscribe to the expected request path before calling, so the answer cannot be missed.
    const QString token = QStringLiteral("pindesk_%1").arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
    QString sender = bus.baseService();
    if (sender.startsWith(QLatin1Char(':')))
        sender.remove(0, 1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    subscribe(bus.name(), QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token));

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
            fail(i18n("The system's screenshot interface is not available: %1").arg(reply.error().message()));
            return;
        }
        const QString actual = reply.value().path();
        if (actual != m_handlePath) {
            // Old portals choose their own path; listen there instead while keeping the connection held.
            const QString connectionName = m_connection;
            portal::hold(connectionName);
            unsubscribe();
            subscribe(connectionName, actual);
            portal::release(connectionName);
        }
    });
    // An authorisation dialog may be showing; the interactive mode waits for the user anyway.
    m_timeout.start(interactive ? 5 * 60 * 1000 : 60 * 1000);
}

void PortalScreenCapture::requestWithFocus()
{
    m_retriedFocused = true;
    unsubscribe();
    closeFocusHelper();
    const quint64 generation = ++m_generation;
    auto *helper = new FocusHelper(
        [this, generation] {
            if (generation != m_generation || !m_active)
                return;
            request(false);
        },
        [this, generation] {
            if (generation != m_generation || !m_active)
                return;
            CaptureResult result;
            result.backend = name();
            result.status = CaptureResult::Status::Cancelled;
            result.error = i18n("Asking for the permission to capture was cancelled");
            finish(result);
        });
    m_focusHelper = helper;
    m_timeout.start(60 * 1000);
    helper->show();
    helper->raise();
}

void PortalScreenCapture::closeFocusHelper()
{
    if (QWidget *helper = m_focusHelper.data()) {
        m_focusHelper = nullptr;
        static_cast<FocusHelper *>(helper)->disarm();
        helper->hide();
        helper->deleteLater();
    }
}

void PortalScreenCapture::cancel()
{
    ++m_generation;
    m_timeout.stop();
    if (m_active && !m_handlePath.isEmpty() && !m_connection.isEmpty()) {
        QDBusConnection(m_connection).asyncCall(
            QDBusMessage::createMethodCall(kService, m_handlePath, kRequest, QStringLiteral("Close")));
    }
    unsubscribe();
    closeFocusHelper();
    m_active = false;
}

void PortalScreenCapture::finish(CaptureResult result)
{
    result.leftBehind = m_leftBehind.join(i18n("; "));
    m_timeout.stop();
    unsubscribe();
    m_active = false;
    ++m_generation;
    emit finished(m_requestId, result);
    // Keep the focused helper alive until SelectionOverlay has been created and shown.
    closeFocusHelper();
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
        result.error = i18n("The system's screenshot was cancelled or refused");
        finish(result);
        return;
    }
    if (response != 0) {
        if (!m_interactive && response == 2 && permissionNeedsFocus()) {
            if (!m_retriedFocused) {
                requestWithFocus();
                return;
            }
            // Nobody answers a dialog this fast: either the desktop is still indexing a fresh
            // launcher entry, or it remembers an earlier "no".
            if (m_attemptClock.elapsed() < 300) {
                m_notes.append(launcherEntryIsFresh()
                                   ? i18n("The desktop is still indexing the new launcher entry; its own screenshot window is used this time")
                                   : i18n("The desktop has not allowed direct captures; its own screenshot window is used instead"));
                unsubscribe();
                request(true);
                return;
            }
            CaptureResult result;
            result.backend = name();
            result.status = CaptureResult::Status::Cancelled;
            result.error = i18n("Captures were not allowed in the system's window (this can be changed in Settings → Apps → PinDesk)");
            finish(result);
            return;
        }
        fail(i18n("The system's screenshot failed (code %1)").arg(response));
        return;
    }
    const QUrl url(results.value(QStringLiteral("uri")).toString());
    if (!url.isLocalFile()) {
        fail(i18n("The system's screenshot did not return a local file"));
        return;
    }
    const QString path = url.toLocalFile();
    QString why;
    const QImage image = readImage(path, &why);

    if (image.isNull()) {
        fail(i18n("The result of the system's screenshot cannot be decoded: %1 (file %2)").arg(why, path));
        return;
    }
    // KDE's portal leaves its picture of the whole desktop in the Pictures folder. It is
    // removed once its content is safely in memory, and only when it was made for this request.
    if (m_removeFile) {
        QFile file(path);
        if (!madeForRequest(path, m_startedMs))
            m_leftBehind.append(i18n("It is not certain that the picture %1 returned by the system was made for this capture; it was not "
                                     "deleted").arg(path));
        else if (!file.remove())
            m_leftBehind.append(i18n("The picture of the desktop left by the system could not be deleted: %1 (%2)")
                                    .arg(path, file.errorString()));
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
        m_notes.append(i18n("The system's picture cannot be matched to the monitors (%1); the system's own selection is used instead")
                           .arg(split.reason));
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
            result.notes.append(i18n("The compositor has scaled the picture of screen %1 (%2 times in the picture, which differs from the "
                                     "screen's own scale)")
                                    .arg(info.name).arg(ratio, 0, 'f', 3));
        result.frames.append(frame);
    }
    if (split.kind == SplitResult::Kind::SingleScreen)
        result.notes.append(i18n("The system only returned the picture of screen %1").arg(infos.at(split.slices.first().screenIndex).name));
    result.status = CaptureResult::Status::Ok;
    finish(result);
}

}  // namespace pd
