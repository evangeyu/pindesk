// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Data passed from a capture backend to the selection overlays.
#pragma once

#include <QImage>
#include <QList>
#include <QMetaType>
#include <QRect>
#include <QSizeF>
#include <QString>
#include <QStringList>

namespace pd {

// One frozen frame for exactly one screen. A capture never hands several screens
// to one overlay: each screen gets its own frame and its own selection window.
struct ScreenFrame {
    QString screenName;    // QScreen::name() at capture time
    QRect screenGeometry;  // logical geometry of that screen at capture time
    QImage image;          // device pixels, devicePixelRatio 1
    QSizeF logicalSize;    // logical extent the image covers on that screen
    bool exact = true;     // false: cut out of a whole-desktop image scaled by the compositor

    double logicalPerPixelX() const { return image.width() > 0 ? logicalSize.width() / image.width() : 1.0; }
    double logicalPerPixelY() const { return image.height() > 0 ? logicalSize.height() / image.height() : 1.0; }
};

struct CaptureResult {
    enum class Status { Ok, Cancelled, Failed };
    Status status = Status::Failed;
    QList<ScreenFrame> frames;
    QImage preselected;        // the system already chose the region; no selection step
    QString backend;           // human readable name of the backend that produced this
    QString error;
    QStringList notes;         // non-fatal remarks, e.g. a screen that could not be read
    QString leftBehind;        // a picture of the desktop that is still on the disk, and why
    bool notAuthorized = false;
};

}  // namespace pd

Q_DECLARE_METATYPE(pd::CaptureResult)
