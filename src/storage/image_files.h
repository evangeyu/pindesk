// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Image files the user names: reading one to pin it, and writing a pin's image. A file is
// replaced only once the new one is complete, so a failed export never damages the old one.
#pragma once

#include <QImage>
#include <QString>

namespace pd {

// Null with a reason when the file is missing, broken or too large to decode.
QImage readImage(const QString &path, QString *error = nullptr);

// The path the image will really be written to: ".png" is added when there is no suffix.
QString exportPath(const QString &path);

bool exportImage(const QImage &image, const QString &path, QString *error);

}  // namespace pd
