// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "platform/window_backend.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QWidget>
#include <QWindow>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#endif

namespace pd {

namespace {
std::function<void()> s_syncHook;
}

void PlainWindowBackend::setDisplaySyncHook(std::function<void()> hook)
{
    s_syncHook = std::move(hook);
}

void PlainWindowBackend::runDisplaySyncHook()
{
    if (s_syncHook)
        s_syncHook();
}

PlainWindowBackend::PlainWindowBackend()
    : m_wayland(QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
{
}

QString PlainWindowBackend::name() const
{
    if (!m_wayland)
        return QStringLiteral("普通置顶窗口");
    const bool kde = qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE"), Qt::CaseInsensitive);
    return kde ? QStringLiteral("普通窗口（Wayland：位置由桌面安排，置顶需要 KWin 规则）")
               : QStringLiteral("普通窗口（Wayland：位置由桌面安排，置顶需在窗口菜单里开启）");
}

void PlainWindowBackend::preparePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen)
{
    Qt::WindowFlags flags = Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint;
    if (m_wayland) {
        // A normal toplevel: the title is what the shipped KWin rule matches.
        flags |= Qt::Window;
    } else {
        flags |= Qt::Tool;  // no task bar entry
    }
    pin->setWindowFlags(flags);
    pin->setWindowTitle(QStringLiteral("PinDesk-Pin"));
    if (screen)
        pin->setScreen(screen);
    movePin(pin, screen, posInScreen);
}

void PlainWindowBackend::movePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen)
{
    if (!screen || m_wayland)
        return;  // a Wayland toplevel cannot be positioned by the client
    pin->move(screen->geometry().topLeft() + posInScreen);
#ifdef Q_OS_WIN
    // Some windows lose their place in the z-order; restate it without taking focus.
    if (pin->isVisible()) {
        SetWindowPos(reinterpret_cast<HWND>(pin->winId()), HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
#endif
}

bool PlainWindowBackend::preparePanel(QWidget *panel, QScreen *, const QPoint &)
{
    // On Wayland the shipped KWin rule does this, for the pins and for this window.
    panel->setWindowFlag(Qt::WindowStaysOnTopHint, !m_wayland);
    return false;
}

void PlainWindowBackend::prepareOverlay(QWidget *overlay, QScreen *screen)
{
    Qt::WindowFlags flags = Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint;
#ifdef Q_OS_WIN
    flags |= Qt::Tool;
#endif
    overlay->setWindowFlags(flags);
    overlay->setWindowTitle(QStringLiteral("PinDesk-Selection"));
    if (screen) {
        overlay->setScreen(screen);
        overlay->setGeometry(screen->geometry());
    }
}

void PlainWindowBackend::showOverlay(QWidget *overlay, QScreen *screen)
{
    if (screen) {
        overlay->setScreen(screen);
        overlay->setGeometry(screen->geometry());
    }
#ifdef Q_OS_WIN
    // Exact geometry plus topmost is more predictable than the fullscreen state on mixed-DPI setups.
    overlay->show();
#else
    overlay->showFullScreen();  // Qt passes the window's screen to the window system
#endif
    overlay->raise();
}

void PlainWindowBackend::sync()
{
    QCoreApplication::sendPostedEvents();
    QGuiApplication::sync();
    runDisplaySyncHook();
#ifdef Q_OS_WIN
    DwmFlush();  // returns after the next desktop composition
#endif
}

}  // namespace pd
