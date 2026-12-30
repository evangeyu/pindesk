// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
#include "platform/linux/layer_shell_backend.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QWidget>
#include <QWindow>

#ifndef PINDESK_MODULE_NAME
#define PINDESK_MODULE_NAME "libpindesk_layershell.so"
#endif
#ifndef PINDESK_MODULE_INSTALL_DIR
#define PINDESK_MODULE_INSTALL_DIR ""
#endif

namespace pd {

namespace {
constexpr char kPlainOverlay[] = "pindeskPlainOverlay";
}  // namespace

std::unique_ptr<LayerShellWindowBackend> LayerShellWindowBackend::tryCreate(QString *whyNot)
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString module = QStringLiteral(PINDESK_MODULE_NAME);
    QStringList candidates{
        appDir + QLatin1Char('/') + module,                                  // build tree
        appDir + QStringLiteral("/../lib/pindesk/") + module,         // relocatable install
    };
    const QString installDir = QStringLiteral(PINDESK_MODULE_INSTALL_DIR);
    if (!installDir.isEmpty())
        candidates.append(installDir + QLatin1Char('/') + module);

    std::unique_ptr<LayerShellWindowBackend> backend(new LayerShellWindowBackend);
    QString lastError = QStringLiteral("没有找到 %1").arg(module);
    for (const QString &path : std::as_const(candidates)) {
        if (!QFileInfo::exists(path))
            continue;
        backend->m_library.setFileName(QFileInfo(path).canonicalFilePath());
        if (!backend->m_library.load()) {
            lastError = backend->m_library.errorString();  // e.g. LayerShellQt itself is not installed
            continue;
        }
        const auto entry = reinterpret_cast<PinDeskLayerShellEntry>(backend->m_library.resolve(PINDESK_LAYER_SHELL_SYMBOL));
        const PinDeskLayerShellApi *api = entry ? entry() : nullptr;
        if (!api || api->abi != PINDESK_LAYER_SHELL_ABI) {
            lastError = QStringLiteral("%1 的接口版本不匹配").arg(path);
            backend->m_library.unload();
            continue;
        }
        // One trial on a window that is never shown. When it fails, ordinary windows are used.
        QWindow trial;
        trial.create();
        if (!api->attachPin(&trial, 0, 0, true)) {
            lastError = QStringLiteral("窗口不能成为层窗口");
            break;
        }
        backend->m_api = api;
        return backend;
    }
    if (whyNot)
        *whyNot = lastError;
    return nullptr;
}

void LayerShellWindowBackend::preparePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen)
{
    pin->setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    pin->setWindowTitle(QStringLiteral("PinDesk-Pin"));
    attach(pin, screen, posInScreen, false);
}

void LayerShellWindowBackend::prepareGhost(QWidget *ghost, QScreen *screen, const QPoint &posInScreen)
{
    ghost->setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
    ghost->setWindowTitle(QStringLiteral("PinDesk-Drag"));
    attach(ghost, screen, posInScreen, true);
}

void LayerShellWindowBackend::attach(QWidget *pin, QScreen *screen, const QPoint &posInScreen, bool passive)
{
    // Order matters: the screen first, then the native window, then the layer role.
    // Changing the screen later would recreate the native window without the role.
    if (screen)
        pin->setScreen(screen);
    pin->winId();
    QWindow *window = pin->windowHandle();
    if (screen && window->screen() != screen)
        window->setScreen(screen);
    // Refused, it is an ordinary window: usable, but the desktop decides where it goes.
    if (!m_api->attachPin(window, posInScreen.x(), posInScreen.y(), passive) && !passive)
        m_problem = QStringLiteral("有贴图没能成为层窗口：它的位置由桌面安排，也可能被别的窗口盖住");
    if (screen)
        pin->move(screen->geometry().topLeft() + posInScreen);
}

void LayerShellWindowBackend::movePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen)
{
    QWindow *window = pin->windowHandle();
    if (!window)
        return;
    m_api->movePin(window, posInScreen.x(), posInScreen.y());
    // The compositor ignores this, but it keeps Qt's own idea of where the window is
    // correct, which is what popup menus are placed against.
    if (screen)
        pin->move(screen->geometry().topLeft() + posInScreen);
}

void LayerShellWindowBackend::prepareOverlay(QWidget *overlay, QScreen *screen)
{
    overlay->setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    overlay->setWindowTitle(QStringLiteral("PinDesk-Selection"));
    if (screen) {
        overlay->setScreen(screen);
        overlay->setGeometry(screen->geometry());
    }
    overlay->winId();
    QWindow *window = overlay->windowHandle();
    if (screen && window->screen() != screen)
        window->setScreen(screen);
    if (!m_api->attachOverlay(window)) {
        m_problem = QStringLiteral("选区窗口没能成为层窗口，这次改用普通的全屏窗口");
        overlay->setProperty(kPlainOverlay, true);
    }
}

void LayerShellWindowBackend::showOverlay(QWidget *overlay, QScreen *screen)
{
    if (overlay->property(kPlainOverlay).toBool())
        m_plain.showOverlay(overlay, screen);
    else
        overlay->show();
}

void LayerShellWindowBackend::sync()
{
    QCoreApplication::sendPostedEvents();
    PlainWindowBackend::runDisplaySyncHook();
}

}  // namespace pd
