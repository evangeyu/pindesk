// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Compiled with ARC.
#include "platform/mac/mac_windows.h"

#include "platform/platform.h"

#include <QScreen>
#include <QWidget>

#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>

#include <unistd.h>

namespace pd {

namespace {

NSRunningApplication *g_before = nil;  // the program the user was in when the selection appeared
int g_overlays = 0;

NSWindow *nativeWindow(QWidget *widget)
{
    NSView *view = (__bridge NSView *)reinterpret_cast<void *>(widget->winId());
    return view.window;
}

// AppKit throws when two values of one group are combined, so the others of each group are taken out.
void setSpaces(NSWindow *window, NSWindowCollectionBehavior where)
{
    NSWindowCollectionBehavior behavior = window.collectionBehavior;
    behavior &= ~(NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorMoveToActiveSpace);
    behavior &= ~(NSWindowCollectionBehaviorFullScreenPrimary | NSWindowCollectionBehaviorFullScreenNone);
    window.collectionBehavior = behavior | where | NSWindowCollectionBehaviorFullScreenAuxiliary;
}

// A selection takes the keyboard, and with it this program becomes the active one. When the last
// selection window is gone, the program the user was in gets the keyboard back.
void overlayGone()
{
    if (--g_overlays > 0)
        return;
    NSRunningApplication *before = g_before;
    g_before = nil;
    if (!before || before.terminated || !NSApp.active || NSApp.modalWindow)
        return;
    [NSApp yieldActivationToApplication:before];
    [before activateFromApplication:NSRunningApplication.currentApplication options:0];
}

}  // namespace

void MacWindowBackend::preparePin(QWidget *pin, QScreen *screen, const QPoint &posInScreen)
{
    // Without this a tool window vanishes as soon as another program becomes active.
    pin->setAttribute(Qt::WA_MacAlwaysShowToolWindow);
    PlainWindowBackend::preparePin(pin, screen, posInScreen);
    NSWindow *window = nativeWindow(pin);
    setSpaces(window, NSWindowCollectionBehaviorCanJoinAllSpaces);
    window.animationBehavior = NSWindowAnimationBehaviorNone;  // gone at once when a capture begins
    window.hasShadow = NO;
}

bool MacWindowBackend::preparePanel(QWidget *panel, QScreen *screen, const QPoint &posInScreen)
{
    const bool ownFrame = PlainWindowBackend::preparePanel(panel, screen, posInScreen);
    NSWindow *window = nativeWindow(panel);
    setSpaces(window, NSWindowCollectionBehaviorMoveToActiveSpace);  // opens where the user is
    window.animationBehavior = NSWindowAnimationBehaviorNone;
    return ownFrame;
}

void MacWindowBackend::prepareOverlay(QWidget *overlay, QScreen *screen)
{
    PlainWindowBackend::prepareOverlay(overlay, screen);
    NSWindow *window = nativeWindow(overlay);
    setSpaces(window, NSWindowCollectionBehaviorCanJoinAllSpaces);
    window.animationBehavior = NSWindowAnimationBehaviorNone;
    window.hasShadow = NO;
    window.level = NSScreenSaverWindowLevel;  // the menu bar, the Dock and the pins are below that

    if (g_overlays++ == 0) {
        NSRunningApplication *front = NSWorkspace.sharedWorkspace.frontmostApplication;
        g_before = front.processIdentifier == getpid() ? nil : front;
    }
    QObject::connect(overlay, &QObject::destroyed, [] { overlayGone(); });
}

// Not Qt's full-screen state: macOS would slide to a new desktop for each of these windows.
void MacWindowBackend::showOverlay(QWidget *overlay, QScreen *screen)
{
    if (screen) {
        overlay->setScreen(screen);
        overlay->setGeometry(screen->geometry());
    }
    overlay->show();
    NSWindow *window = nativeWindow(overlay);
    window.level = NSScreenSaverWindowLevel;
    [window orderFrontRegardless];
    platform::activateProgram();
}

void MacWindowBackend::sync()
{
    PlainWindowBackend::sync();
    [CATransaction flush];
}

}  // namespace pd

namespace pd::platform {

// The program has no Dock icon, and neither a hotkey nor its menu in the menu bar makes it the active
// one. Its windows would open without the keyboard and possibly behind others.
void activateProgram()
{
    if (NSApp.active)
        return;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    // The newer -activate only asks the program in front to step back, which it need not do.
    [NSApp activateIgnoringOtherApps:YES];
#pragma clang diagnostic pop
}

}  // namespace pd::platform
