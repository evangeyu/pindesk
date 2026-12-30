// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// Reading and writing the image files a user names. A failed export must never damage what
// was there before.
#include "core/i18n.h"
#include "storage/image_files.h"

#include <QDir>
#include <QFile>
#include <QImageWriter>
#include <QTemporaryDir>
#include <QTest>

using namespace pd;

static QImage picture()
{
    QImage image(40, 30, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(10, 90, 150));
    return image;
}

static void put(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(bytes);
}

static QByteArray get(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

class TestImages : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { setLanguage(QStringLiteral("en")); }

    void writesTheFormatTheSuffixNames_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("written");
        QTest::addColumn<QByteArray>("magic");
        QTest::newRow("png") << "a.png" << "a.png" << QByteArray("\x89PNG");
        QTest::newRow("jpeg") << "a.JPG" << "a.JPG" << QByteArray("\xff\xd8\xff");
        QTest::newRow("no suffix") << "a" << "a.png" << QByteArray("\x89PNG");
    }
    void writesTheFormatTheSuffixNames()
    {
        QFETCH(QString, name);
        QFETCH(QString, written);
        QFETCH(QByteArray, magic);
        QTemporaryDir dir;
        QString error;
        QVERIFY2(exportImage(picture(), dir.filePath(name), &error), qPrintable(error));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList{written});
        QVERIFY(get(dir.filePath(written)).startsWith(magic));
        QCOMPARE(QImage(dir.filePath(written)).size(), QSize(40, 30));
    }

    void replacesAnExistingFile()
    {
        QTemporaryDir dir;
        put(dir.filePath("a.png"), "old");
        QString error;
        QVERIFY(exportImage(picture(), dir.filePath("a.png"), &error));
        QCOMPARE(QImage(dir.filePath("a.png")).size(), QSize(40, 30));
    }

    void anUnknownFormatLeavesTheOldFileAlone()
    {
        QTemporaryDir dir;
        put(dir.filePath("user.unknown"), "safe");
        QString error;
        QVERIFY(!exportImage(picture(), dir.filePath("user.unknown"), &error));
        QVERIFY(error.contains(QStringLiteral(".unknown")));
        QCOMPARE(get(dir.filePath("user.unknown")), QByteArray("safe"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files).size(), 1);
    }

    void aFailureWhileEncodingLeavesTheOldFileAlone()
    {
        // JPEG cannot be wider than 65500 pixels: the encoder gives up after the file is open.
        QTemporaryDir dir;
        put(dir.filePath("wide.jpg"), "safe");
        QImage wide(70000, 2, QImage::Format_ARGB32_Premultiplied);
        wide.fill(Qt::white);
        QString error;
        QVERIFY(!exportImage(wide, dir.filePath("wide.jpg"), &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(get(dir.filePath("wide.jpg")), QByteArray("safe"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files).size(), 1);
    }

    void aMissingFolderIsReported()
    {
        QTemporaryDir dir;
        QString error;
        QVERIFY(!exportImage(picture(), dir.filePath("no/such/folder/a.png"), &error));
        QVERIFY(!error.isEmpty());
    }

    void readsLargePictures()
    {
        // 268 MB decoded: more than Qt allows unless told otherwise.
        QTemporaryDir dir;
        {
            QImage tall(1440, 48800, QImage::Format_RGB32);
            tall.fill(QColor(10, 90, 150));
            QImageWriter writer(dir.filePath("tall.png"));
            writer.setCompression(1);
            QVERIFY(writer.write(tall));
        }
        QString error;
        const QImage image = readImage(dir.filePath("tall.png"), &error);
        QVERIFY2(!image.isNull(), qPrintable(error));
        QCOMPARE(image.size(), QSize(1440, 48800));
        QCOMPARE(image.pixelColor(700, 48700), QColor(10, 90, 150));
    }

    void saysWhyAPictureCannotBeRead()
    {
        QTemporaryDir dir;
        QString error;
        QVERIFY(readImage(dir.filePath("missing.png"), &error).isNull());
        QVERIFY(!error.isEmpty());
        // Only the header matters: it announces 30000 x 30000 pixels, 3.6 GB.
        put(dir.filePath("huge.ppm"), "P6\n30000 30000\n255\n");
        QVERIFY(readImage(dir.filePath("huge.ppm"), &error).isNull());
        QVERIFY2(error.contains(QStringLiteral("too large")), qPrintable(error));
        QVERIFY(error.contains(QStringLiteral("30000×30000")));
    }
};

QTEST_GUILESS_MAIN(TestImages)
#include "test_images.moc"
