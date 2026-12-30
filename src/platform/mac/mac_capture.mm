// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Compiled with ARC. ScreenCaptureKit answers on threads of its own; everything this object keeps is
// only touched on the GUI thread.
#include "platform/mac/mac_capture.h"

#include "core/i18n.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPointer>
#include <QScreen>

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <cmath>
#include <utility>

namespace pd {

namespace {

template<typename Function>
void onGuiThread(Function function)
{
    if (QCoreApplication *app = QCoreApplication::instance())
        QMetaObject::invokeMethod(app, std::move(function), Qt::QueuedConnection);
}

QString textOf(NSError *error)
{
    return error ? QString::fromUtf8(error.localizedDescription.UTF8String) : QString();
}

// The pixels as the screen has them: drawn in the picture's own colour space nothing is converted.
QImage toImage(CGImageRef picture)
{
    if (!picture)
        return {};
    const size_t width = CGImageGetWidth(picture);
    const size_t height = CGImageGetHeight(picture);
    QImage image(int(width), int(height), QImage::Format_ARGB32_Premultiplied);
    if (image.isNull())
        return {};
    image.fill(Qt::transparent);
    const CGBitmapInfo layout = CGBitmapInfo(kCGImageAlphaPremultipliedFirst) | CGBitmapInfo(kCGBitmapByteOrder32Host);
    CGContextRef context = nullptr;
    if (CGColorSpaceRef own = CGImageGetColorSpace(picture))
        context = CGBitmapContextCreate(image.bits(), width, height, 8, size_t(image.bytesPerLine()), own, layout);
    if (!context) {
        CGColorSpaceRef plain = CGColorSpaceCreateDeviceRGB();
        context = CGBitmapContextCreate(image.bits(), width, height, 8, size_t(image.bytesPerLine()), plain, layout);
        CGColorSpaceRelease(plain);
    }
    if (!context)
        return {};
    CGContextSetBlendMode(context, kCGBlendModeCopy);
    CGContextSetInterpolationQuality(context, kCGInterpolationNone);
    CGContextDrawImage(context, CGRectMake(0, 0, CGFloat(width), CGFloat(height)), picture);
    CGContextRelease(context);
    return image;
}

}  // namespace

QString MacScreenCapture::name() const
{
    return i18n("ScreenCaptureKit, screen by screen");
}

void MacScreenCapture::begin(quint64 requestId)
{
    m_requestId = requestId;
    const quint64 round = ++m_round;
    m_waiting = 0;
    m_frames.clear();
    m_problems.clear();
    const QPointer<MacScreenCapture> self(this);

    // Without the permission macOS hands out pictures that show the wallpaper and nothing else.
    // Asking makes the system show its own question the first time, and lists the program in the settings.
    if (!CGPreflightScreenCaptureAccess() && !CGRequestScreenCaptureAccess()) {
        onGuiThread([self, requestId, round] {
            if (!self || self->m_round != round)
                return;
            CaptureResult result;
            result.backend = self->name();
            result.notAuthorized = true;
            result.error = i18n("macOS does not allow PinDesk to record the screen yet. Switch it on under System Settings → Privacy & "
                                "Security → Screen & System Audio Recording, then quit PinDesk and start it again");
            emit self->finished(requestId, result);
        });
        return;
    }

    for (const QScreen *screen : QGuiApplication::screens()) {
        ScreenFrame frame;
        frame.screenName = screen->name();
        frame.screenGeometry = screen->geometry();
        frame.logicalSize = screen->geometry().size();
        m_frames.append(frame);
    }
    [SCShareableContent getShareableContentExcludingDesktopWindows:NO
                                               onScreenWindowsOnly:YES
                                                 completionHandler:^(SCShareableContent *content, NSError *error) {
        const QString problem = content ? QString() : textOf(error);
        onGuiThread([self, round, content, problem] {
            if (self)
                self->onDisplays(round, (__bridge void *)content, problem);
        });
    }];
}

void MacScreenCapture::onDisplays(quint64 round, void *content, const QString &error)
{
    if (round != m_round)
        return;
    SCShareableContent *shareable = (__bridge SCShareableContent *)content;
    if (!shareable) {
        m_problems.append(error);
        finishRound();
        return;
    }
    const QPointer<MacScreenCapture> self(this);
    QList<std::pair<int, SCDisplay *>> found;
    for (int index = 0; index < m_frames.size(); ++index) {
        // Both count in points from the upper left corner of the main screen.
        const QRect geometry = m_frames.at(index).screenGeometry;
        SCDisplay *match = nil;
        for (SCDisplay *display in shareable.displays) {
            const CGRect frame = display.frame;
            if (QRectF(frame.origin.x, frame.origin.y, frame.size.width, frame.size.height).toRect() == geometry) {
                match = display;
                break;
            }
        }
        if (match)
            found.append({index, match});
        else
            m_problems.append(i18n("Screen %1 could not be captured").arg(m_frames.at(index).screenName));
    }
    m_waiting = int(found.size());
    if (m_waiting == 0) {
        finishRound();
        return;
    }
    for (const auto &[index, display] : std::as_const(found)) {
        SCContentFilter *filter = [[SCContentFilter alloc] initWithDisplay:display excludingWindows:@[]];
        SCStreamConfiguration *configuration = [[SCStreamConfiguration alloc] init];
        configuration.width = size_t(std::lround(filter.contentRect.size.width * filter.pointPixelScale));
        configuration.height = size_t(std::lround(filter.contentRect.size.height * filter.pointPixelScale));
        configuration.captureResolution = SCCaptureResolutionBest;
        configuration.showsCursor = NO;
        const int at = index;
        [SCScreenshotManager captureImageWithFilter:filter
                                      configuration:configuration
                                  completionHandler:^(CGImageRef picture, NSError *problem) {
            const QImage image = toImage(picture);  // `picture` is only valid in here
            const QString text = textOf(problem);
            onGuiThread([self, round, at, image, text] {
                if (self)
                    self->onImage(round, at, image, text);
            });
        }];
    }
}

void MacScreenCapture::onImage(quint64 round, int index, const QImage &image, const QString &error)
{
    if (round != m_round)
        return;
    ScreenFrame &frame = m_frames[index];
    if (image.isNull()) {
        const QString what = i18n("Screen %1 could not be captured").arg(frame.screenName);
        m_problems.append(error.isEmpty() ? what : i18n("%1: %2").arg(what, error));
    }
    frame.image = image;
    if (--m_waiting == 0)
        finishRound();
}

void MacScreenCapture::finishRound()
{
    CaptureResult result;
    result.backend = name();
    for (const ScreenFrame &frame : std::as_const(m_frames)) {
        if (!frame.image.isNull())
            result.frames.append(frame);
    }
    if (result.frames.isEmpty()) {
        result.status = CaptureResult::Status::Failed;
        result.error = m_problems.isEmpty() ? i18n("No screen could be captured") : m_problems.join(i18n("; "));
    } else {
        result.status = CaptureResult::Status::Ok;
        result.notes = m_problems;
    }
    m_frames.clear();
    ++m_round;
    emit finished(m_requestId, result);
}

void MacScreenCapture::cancel()
{
    ++m_round;
    m_waiting = 0;
    m_frames.clear();
}

}  // namespace pd
