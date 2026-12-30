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
constexpr char kRefused[] = "pindeskLayerRefused";  // this one is an ordinary window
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
        if (!api->attach(&trial, 0, 0, PINDESK_LAYER_PASSIVE)) {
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
    if (attach(pin, screen, posInScreen, 0))
        return;
    // Usable, but the desktop decides where it goes.
    m_pinRefused = true;
    m_problem = QStringLiteral("有贴图没能成为层窗口：它的位置由桌面安排，也可能被别的窗口盖住");
}

bool LayerShellWindowBackend::preparePanel(QWidget *panel, QScreen *screen, const QPoint &posInScreen)
{
    const Qt::WindowFlags usual = panel->windowFlags();
    panel->setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    if (attach(panel, screen, posInScreen, PINDESK_LAYER_PANEL))
        return true;
    m_problem = QStringLiteral("管理窗口没能成为层窗口：它可能被贴图盖住");
    panel->setWindowFlags(usual);
    return m_plain.preparePanel(panel, screen, posInScreen);
}

bool LayerShellWindowBackend::layerShell(const QWidget *window) const
{
    return !window || !window->property(kRefused).toBool();
}

bool LayerShellWindowBackend::prepareGhost(QWidget *ghost, QScreen *screen, const QPoint &posInScreen, bool ofPanel)
{
    ghost->setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
    ghost->setWindowTitle(QStringLiteral("PinDesk-Drag"));
    return attach(ghost, screen, posInScreen, PINDESK_LAYER_PASSIVE | (ofPanel ? PINDESK_LAYER_PANEL : 0));
}

bool LayerShellWindowBackend::attach(QWidget *widget, QScreen *screen, const QPoint &posInScreen, int flags)
{
    // Order matters: the screen first, then the native window, then the layer role.
    // Changing the screen later would recreate the native window without the role.
    if (screen)
        widget->setScreen(screen);
    widget->winId();
    QWindow *window = widget->windowHandle();
    if (screen && window->screen() != screen)
        window->setScreen(screen);
    if (!m_api->attach(window, posInScreen.x(), posInScreen.y(), flags)) {
        widget->setProperty(kRefused, true);
        return false;
    }
    if (screen)
        widget->move(screen->geometry().topLeft() + posInScreen);
    return true;
}

void LayerShellWindowBackend::movePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen)
{
    QWindow *window = pin->windowHandle();
    if (!window || !layerShell(pin))
        return;
    m_api->move(window, posInScreen.x(), posInScreen.y());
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
        overlay->setProperty(kRefused, true);
    }
}

void LayerShellWindowBackend::showOverlay(QWidget *overlay, QScreen *screen)
{
    if (layerShell(overlay))
        overlay->show();
    else
        m_plain.showOverlay(overlay, screen);
}

void LayerShellWindowBackend::sync()
{
    QCoreApplication::sendPostedEvents();
    PlainWindowBackend::runDisplaySyncHook();
}

}  // namespace pd
