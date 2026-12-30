// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "platform/qt/qt_screen_capture.h"

#include "core/i18n.h"

#include <QGuiApplication>
#include <QPixmap>
#include <QScreen>

namespace pd {

void QtScreenCapture::begin(quint64 requestId)
{
    CaptureResult result;
    result.backend = name();
    // GUI thread, one screen after the other. Global coordinates are not assumed to be
    // contiguous: each frame only knows its own screen.
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *screen : screens) {
        const QPixmap pixmap = screen->grabWindow(0);
        if (pixmap.isNull()) {
            result.notes.append(i18n("Screen %1 could not be captured").arg(screen->name()));
            continue;
        }
        const double dpr = pixmap.devicePixelRatio() > 0 ? pixmap.devicePixelRatio() : 1.0;
        ScreenFrame frame;
        frame.screenName = screen->name();
        frame.screenGeometry = screen->geometry();
        frame.image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        frame.image.setDevicePixelRatio(1.0);
        frame.logicalSize = QSizeF(frame.image.width() / dpr, frame.image.height() / dpr);
        frame.exact = true;
        result.frames.append(frame);
    }
    if (result.frames.isEmpty()) {
        result.status = CaptureResult::Status::Failed;
        result.error = i18n("No screen could be captured");
    } else {
        result.status = CaptureResult::Status::Ok;
    }
    const quint64 generation = ++m_generation;
    QMetaObject::invokeMethod(this, [this, requestId, result, generation] {
        if (generation == m_generation)
            emit finished(requestId, result);
    }, Qt::QueuedConnection);
}

}  // namespace pd
