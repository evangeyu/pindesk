// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "platform/platform.h"

#include "platform/qt/qt_screen_capture.h"
#include "storage/session_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QSet>
#include <QSettings>

#ifdef Q_OS_LINUX
#include "platform/linux/kwin_capture.h"
#include "platform/linux/layer_shell_backend.h"
#include "platform/linux/portal_capture.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#endif

#if defined(PINDESK_HAVE_WAYLAND_CLIENT)
// What this program needs from wayland-client-core.h; only the runtime library is required.
extern "C" {
struct wl_display;
struct wl_event_queue;
struct wl_interface;
struct wl_proxy;
extern const struct wl_interface wl_registry_interface;
int wl_display_roundtrip(struct wl_display *display);
int wl_display_roundtrip_queue(struct wl_display *display, struct wl_event_queue *queue);
struct wl_event_queue *wl_display_create_queue(struct wl_display *display);
void wl_event_queue_destroy(struct wl_event_queue *queue);
void *wl_proxy_create_wrapper(void *proxy);
void wl_proxy_wrapper_destroy(void *wrapper);
void wl_proxy_set_queue(struct wl_proxy *proxy, struct wl_event_queue *queue);
struct wl_proxy *wl_proxy_marshal_constructor(struct wl_proxy *proxy, uint32_t opcode, const struct wl_interface *interface, ...);
int wl_proxy_add_listener(struct wl_proxy *proxy, void (**implementation)(void), void *data);
void wl_proxy_destroy(struct wl_proxy *proxy);
}
#endif

namespace pd::platform {

SessionInfo sessionInfo()
{
    SessionInfo info;
    info.qtPlatform = QGuiApplication::platformName();
    info.sessionType = qEnvironmentVariable("XDG_SESSION_TYPE");
    info.desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    info.wayland = info.qtPlatform.startsWith(QLatin1String("wayland"));
    // An xcb client inside a Wayland session is not a real X11 desktop: grabbing the
    // root window there shows only other X11 clients, so capture still goes through the portal.
    info.waylandSession = info.wayland || info.sessionType == QLatin1String("wayland")
        || !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
#ifdef Q_OS_WIN
    info.windows = true;
#endif
    return info;
}

QString activeScreenName()
{
#ifdef Q_OS_LINUX
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
                                                       QStringLiteral("org.kde.KWin"), QStringLiteral("activeOutputName"));
    call.setAutoStartService(false);
    const QDBusReply<QString> reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 300);
    if (reply.isValid())
        return reply.value();
#endif
    return {};
}

void installDisplaySync()
{
#if defined(PINDESK_HAVE_WAYLAND_CLIENT) && QT_CONFIG(wayland)
    if (!sessionInfo().wayland)
        return;
    PlainWindowBackend::setDisplaySyncHook([] {
        // After the round trip the compositor has processed every request sent before it,
        // e.g. the commit that made the pins transparent or moved a pin.
        if (auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()) {
            if (wl_display *display = app->display())
                wl_display_roundtrip(display);
        }
    });
#endif
}

#ifdef Q_OS_LINUX
#if defined(PINDESK_HAVE_WAYLAND_CLIENT) && QT_CONFIG(wayland)
// Reads the list of protocols the compositor offers, on a queue of its own so that nothing of
// Qt's is dispatched meanwhile. Empty when there is no Wayland connection.
static QSet<QByteArray> waylandGlobals()
{
    QSet<QByteArray> globals;
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    wl_display *display = app ? app->display() : nullptr;
    if (!display)
        return globals;
    struct Listener {
        void (*global)(void *, wl_proxy *, uint32_t, const char *, uint32_t);
        void (*globalRemove)(void *, wl_proxy *, uint32_t);
    };
    static Listener listener{
        [](void *data, wl_proxy *, uint32_t, const char *interface, uint32_t) {
            static_cast<QSet<QByteArray> *>(data)->insert(QByteArray(interface));
        },
        [](void *, wl_proxy *, uint32_t) {},
    };
    wl_event_queue *queue = wl_display_create_queue(display);
    auto *wrapper = static_cast<wl_proxy *>(wl_proxy_create_wrapper(display));
    wl_proxy_set_queue(wrapper, queue);
    constexpr uint32_t getRegistry = 1;  // wl_display.get_registry
    wl_proxy *registry = wl_proxy_marshal_constructor(wrapper, getRegistry, &wl_registry_interface, nullptr);
    wl_proxy_wrapper_destroy(wrapper);
    if (registry) {
        wl_proxy_add_listener(registry, reinterpret_cast<void (**)(void)>(&listener), &globals);
        wl_display_roundtrip_queue(display, queue);
        wl_proxy_destroy(registry);
    }
    wl_event_queue_destroy(queue);
    return globals;
}
#else
static QSet<QByteArray> waylandGlobals()
{
    return {};
}
#endif

static bool compositorHasLayerShell()
{
    const QByteArray forced = qgetenv("PINDESK_LAYER_SHELL");
    if (!forced.isEmpty())
        return forced != "0";
    if (const QSet<QByteArray> globals = waylandGlobals(); !globals.isEmpty())
        return globals.contains("zwlr_layer_shell_v1");
    // The compositor could not be asked. KWin is on the session bus under this name; the others
    // are recognised by name.
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface() && bus.interface()->isServiceRegistered(QStringLiteral("org.kde.KWin")))
        return true;
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
    for (const char *known : {"kde", "sway", "hyprland", "wlroots", "niri", "cosmic", "labwc", "river", "wayfire"}) {
        if (desktop.contains(QLatin1String(known)))
            return true;
    }
    return false;
}
#endif

std::unique_ptr<WindowBackend> createWindowBackend(QStringList *notes)
{
#ifdef Q_OS_LINUX
    if (sessionInfo().wayland) {
        if (!compositorHasLayerShell()) {
            if (notes)
                notes->append(QStringLiteral("这个桌面没有 layer-shell 协议，贴图使用普通窗口"));
        } else {
            QString why;
            if (auto backend = LayerShellWindowBackend::tryCreate(&why))
                return backend;
            if (notes)
                notes->append(QStringLiteral("KDE 层窗口不可用（%1），贴图使用普通窗口").arg(why));
        }
    }
#else
    Q_UNUSED(notes);
#endif
    return std::make_unique<PlainWindowBackend>();
}

QList<CaptureBackend *> createCaptureBackends(QObject *parent, bool removePortalFile, QStringList *notes)
{
    QList<CaptureBackend *> backends;
    const QString forced = qEnvironmentVariable("PINDESK_CAPTURE_BACKEND").toLower();
#ifdef Q_OS_LINUX
    const SessionInfo info = sessionInfo();
    const bool wantKwin = forced.isEmpty() ? info.waylandSession : forced == QLatin1String("kwin");
    const bool wantPortal = forced.isEmpty() ? info.waylandSession : forced == QLatin1String("portal");
    const bool wantQt = forced.isEmpty() ? !info.waylandSession : forced == QLatin1String("qt");
    if (wantKwin) {
        if (KWinScreenCapture::serviceAvailable())
            backends.append(new KWinScreenCapture(parent));
        else if (!forced.isEmpty() && notes)
            notes->append(QStringLiteral("会话总线上没有 KWin，无法使用 KWin 取图"));
    }
    if (wantPortal) {
        auto *portal = new PortalScreenCapture(parent);
        portal->setRemoveResultFile(removePortalFile);
        backends.append(portal);
    }
    if (wantQt)
        backends.append(new QtScreenCapture(parent));
#else
    Q_UNUSED(removePortalFile);
    Q_UNUSED(forced);
    Q_UNUSED(notes);
    backends.append(new QtScreenCapture(parent));
#endif
    if (backends.isEmpty())
        backends.append(new QtScreenCapture(parent));
    return backends;
}

QString desktopId()
{
    return QStringLiteral("io.github.pindesk");
}

#if !defined(Q_OS_LINUX) && !defined(Q_OS_WIN)
QString desktopEntryPath()
{
    return {};
}

QString installedDesktopEntry()
{
    return {};
}

QString autostartEntryPath()
{
    return {};
}

bool autostartEnabled()
{
    return false;
}

bool setAutostart(bool, QString *message)
{
    if (message)
        *message = QStringLiteral("登录时自动启动目前只在 Linux 和 Windows 上实现");
    return false;
}

bool forgetDesktopShortcuts(QString *message)
{
    if (message)
        message->clear();
    return true;
}

bool installDesktopEntry(QString *message)
{
    if (message)
        *message = QStringLiteral("只有 Linux 和 Windows 上能安装启动器条目");
    return false;
}

bool uninstallDesktopEntry(QString *message)
{
    return installDesktopEntry(message);
}
#endif

#ifndef Q_OS_WIN
QString shortcutStatus()
{
    return QStringLiteral("由桌面的快捷键设置调用命令行（本程序自己不占用全局键）");
}

QString settingsLocation()
{
    return QSettings().fileName();
}

bool hasSavedSettings()
{
    return presenceOf(settingsLocation()) == Presence::There;
}

QString savedSettingsProblem()
{
    const QString settingsFile = settingsLocation();
    const Presence presence = presenceOf(settingsFile);
    if (presence == Presence::Unknown)
        return QStringLiteral("无法查看 %1，请检查它和上级目录的权限").arg(settingsFile);
    const QString folder = QFileInfo(settingsFile).absolutePath();
    if (presence == Presence::There && !QFileInfo(folder).isWritable())
        return QStringLiteral("不能改动目录 %1，请检查它的权限").arg(folder);
    return {};
}

bool removeSavedSettings(QString *error)
{
    const QString settingsFile = settingsLocation();
    if (hasSavedSettings() && !QFile::remove(settingsFile)) {
        if (error)
            *error = QStringLiteral("没能删除设置：%1").arg(settingsFile);
        return false;
    }
    QDir().rmdir(QFileInfo(settingsFile).absolutePath());  // only when empty
    return true;
}
#endif

}  // namespace pd::platform
