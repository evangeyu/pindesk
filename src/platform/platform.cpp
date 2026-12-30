// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "platform/platform.h"

#include "platform/qt/qt_screen_capture.h"

#include <QGuiApplication>

#ifdef Q_OS_LINUX
#include "platform/linux/kwin_capture.h"
#include "platform/linux/layer_shell_backend.h"
#include "platform/linux/portal_capture.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#endif

#if defined(PINDESK_HAVE_WAYLAND_CLIENT)
// The two declarations this program needs from wayland-client-core.h.
extern "C" {
struct wl_display;
int wl_display_roundtrip(struct wl_display *display);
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
static bool compositorHasLayerShell()
{
    const QByteArray forced = qgetenv("PINDESK_LAYER_SHELL");
    if (!forced.isEmpty())
        return forced != "0";
    // KWin is on the session bus under this name; the others are recognised by name.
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

#ifndef Q_OS_LINUX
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
        *message = QStringLiteral("登录时自动启动目前只在 Linux 上实现");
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
        *message = QStringLiteral("只有 Linux 需要安装启动器条目");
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
#endif

}  // namespace pd::platform
