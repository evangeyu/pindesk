// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// How pins and selection overlays become windows on the current desktop.
// The image view is the same everywhere; only showing, stacking and moving differ.
#pragma once

#include <QPoint>
#include <QString>

#include <functional>

class QScreen;
class QWidget;

namespace pd {

class WindowBackend
{
public:
    virtual ~WindowBackend() = default;

    virtual QString name() const = 0;
    virtual bool keepsAbove() const = 0;    // pins stay above other windows without user setup
    // Pins can be placed at exact coordinates; pins are layer surfaces. With a window: whether
    // that holds for this one, which may have been refused what the others got.
    virtual bool canPosition(const QWidget *window = nullptr) const = 0;
    virtual bool layerShell(const QWidget *window = nullptr) const
    {
        Q_UNUSED(window)
        return false;
    }
    // true: a pin is hidden for a capture by painting it fully transparent (no unmap,
    // so no compositor close animation can leak into the frame).
    virtual bool concealByTransparency() const { return false; }

    // Before the pin is shown for the first time. `posInScreen` is relative to `screen`.
    virtual void preparePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) = 0;
    // Also for a ghost and for the management window.
    virtual void movePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) = 0;
    // The picture that follows the pointer while a layer surface is dragged: it takes neither
    // pointer nor keyboard input. False when there cannot be one.
    virtual bool prepareGhost(QWidget *ghost, QScreen *screen, const QPoint &posInScreen, bool ofPanel)
    {
        Q_UNUSED(ghost) Q_UNUSED(screen) Q_UNUSED(posInScreen) Q_UNUSED(ofPanel)
        return false;
    }

    // Before the management window is shown for the first time. It must not end up behind pins.
    // True: it is a layer surface one step above theirs, at `posInScreen`, and the desktop gives
    // it no title bar. False: an ordinary window, kept above like the pins where that is possible.
    virtual bool preparePanel(QWidget *panel, QScreen *screen, const QPoint &posInScreen) = 0;

    // One overlay per screen, covering exactly that screen.
    virtual void prepareOverlay(QWidget *overlay, QScreen *screen) = 0;
    virtual void showOverlay(QWidget *overlay, QScreen *screen) = 0;

    // Returns once the window system has processed everything sent so far (best effort).
    virtual void sync() = 0;

    // What did not work as promised above; empty when all is well.
    virtual QString problem() const { return {}; }
};

// Ordinary top-level windows: Windows, X11, and Wayland without layer-shell.
class PlainWindowBackend : public WindowBackend
{
public:
    PlainWindowBackend();

    QString name() const override;
    bool canPosition(const QWidget * = nullptr) const override { return !m_wayland; }
    bool keepsAbove() const override { return !m_wayland; }
    bool concealByTransparency() const override { return m_wayland; }
    void preparePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) override;
    void movePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) override;
    bool preparePanel(QWidget *panel, QScreen *screen, const QPoint &posInScreen) override;
    void prepareOverlay(QWidget *overlay, QScreen *screen) override;
    void showOverlay(QWidget *overlay, QScreen *screen) override;
    void sync() override;

    // Extra step for sync(), e.g. a Wayland round trip. Set by the platform code.
    static void setDisplaySyncHook(std::function<void()> hook);
    static void runDisplaySyncHook();

private:
    bool m_wayland = false;
};

}  // namespace pd
