// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "storage/image_files.h"

#include "core/i18n.h"

#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QSaveFile>

namespace pd {

namespace {
// Qt refuses images of more than 256 MB. A long stitched picture or the whole desktop of
// several 4K screens can be larger than that.
constexpr int kReadLimitMb = 1024;
}  // namespace

QImage readImage(const QString &path, QString *error)
{
    QImageReader::setAllocationLimit(kReadLimitMb);
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (!image.isNull() || !error)
        return image;
    *error = reader.errorString();
    const QImageReader header(path);
    const QSize size = header.size();
    const qint64 bits = header.imageFormat() == QImage::Format_Invalid ? 32 : QImage::toPixelFormat(header.imageFormat()).bitsPerPixel();
    if (size.isValid() && qint64(size.width()) * size.height() * bits / 8 > qint64(kReadLimitMb) << 20)
        *error = i18n("The image is too large (%1×%2 pixels): decoding it needs more than %3 MB of memory")
                     .arg(size.width()).arg(size.height()).arg(kReadLimitMb);
    return image;
}

QString exportPath(const QString &path)
{
    return QFileInfo(path).suffix().isEmpty() ? path + QStringLiteral(".png") : path;
}

bool exportImage(const QImage &image, const QString &path, QString *error)
{
    const QString target = exportPath(path);
    auto fail = [&](const QString &why) {
        if (error)
            *error = i18n("Cannot save to %1: %2").arg(target, why);
        return false;
    };

    // The format is settled before the target is opened: QImageWriter given a file name
    // truncates that file first and only then finds out that it cannot write the format.
    const QByteArray format = QFileInfo(target).suffix().toLower().toLatin1();
    if (!QImageWriter::supportedImageFormats().contains(format))
        return fail(i18n("Unsupported image format .%1").arg(QFileInfo(target).suffix()));

    QSaveFile file(target);  // writes next to the target, commit() renames over it
    if (!file.open(QIODevice::WriteOnly))
        return fail(file.errorString());
    QImageWriter writer(&file, format);
    if (!writer.write(image)) {
        file.cancelWriting();
        return fail(writer.errorString());
    }
    if (!file.commit())
        return fail(file.errorString());
    return true;
}

}  // namespace pd
