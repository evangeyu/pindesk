// SPDX-FileCopyrightText: 2026 喻斌强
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
    virtual bool canPosition() const = 0;   // pins can be placed at exact coordinates
    virtual bool keepsAbove() const = 0;    // pins stay above other windows without user setup
    virtual bool layerShell() const { return false; }
    // true: a pin is hidden for a capture by painting it fully transparent (no unmap,
    // so no compositor close animation can leak into the frame).
    virtual bool concealByTransparency() const { return false; }

    // Before the pin is shown for the first time. `posInScreen` is relative to `screen`.
    virtual void preparePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) = 0;
    virtual void movePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) = 0;
    // The picture that follows the pointer while a pin is dragged. Looks like a pin, but takes
    // neither pointer nor keyboard input. Only used by backends whose pins are layer surfaces.
    virtual void prepareGhost(QWidget *ghost, QScreen *screen, const QPoint &posInScreen)
    {
        preparePin(ghost, screen, posInScreen);
    }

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
    bool canPosition() const override { return !m_wayland; }
    bool keepsAbove() const override { return !m_wayland; }
    bool concealByTransparency() const override { return m_wayland; }
    void preparePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) override;
    void movePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen) override;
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
