// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
// The source code speaks English and translations/pindesk_zh_CN.ts holds the Chinese. This
// reads both, so a text without a translation, or a translation nobody uses, is noticed.
#include "core/i18n.h"

#include <QDirIterator>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QTest>
#include <QXmlStreamReader>

using namespace pd;

namespace {

constexpr char kLiteral[] = "\"(?:[^\"\\\\]|\\\\.)*\"";  // a string in C++, with its quotes

QString contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QMap<QString, QString> sources()  // path and contents
{
    QMap<QString, QString> out;
    QDirIterator it(QStringLiteral(PINDESK_SOURCE_DIR "/src"), {QStringLiteral("*.cpp"), QStringLiteral("*.mm"), QStringLiteral("*.h")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        out.insert(path, contents(path));
    }
    return out;
}

// What the compiler makes of one or more literals in a row.
QString valueOf(const QString &literals)
{
    static const QRegularExpression piece(QString::fromLatin1(kLiteral));
    QString joined;
    for (const auto &match : piece.globalMatch(literals))
        joined += match.captured().sliced(1).chopped(1);
    QString out;
    for (qsizetype i = 0; i < joined.size(); ++i) {
        if (joined.at(i) != QLatin1Char('\\')) {
            out += joined.at(i);
            continue;
        }
        const QChar c = joined.at(++i);
        out += c == QLatin1Char('n') ? QLatin1Char('\n') : c == QLatin1Char('t') ? QLatin1Char('\t') : c;
    }
    return out;
}

QStringList placeholders(const QString &text)
{
    static const QRegularExpression placeholder(QStringLiteral("%\\d+"));
    QStringList out;
    for (const auto &match : placeholder.globalMatch(text))
        out.append(match.captured());
    out.sort();
    return out;
}

}  // namespace

class TestTranslations : public QObject
{
    Q_OBJECT

private:
    QMap<QString, QString> m_sources;
    QMap<QString, QString> m_used;  // text and the file it is in
    QMap<QString, QString> m_chinese;

private slots:
    void initTestCase()
    {
        m_sources = sources();
        QVERIFY(m_sources.size() > 30);

        static const QRegularExpression call(QStringLiteral("\\bi18n\\(\\s*((?:%1\\s*)+)(?:, Language::Chinese)?\\)")
                                                 .arg(QLatin1String(kLiteral)));
        static const QRegularExpression any(QStringLiteral("\\bi18n\\("));
        for (auto it = m_sources.cbegin(); it != m_sources.cend(); ++it) {
            if (it.key().contains(QLatin1String("core/i18n.")))
                continue;
            qsizetype found = 0;
            for (const auto &match : call.globalMatch(it.value())) {
                m_used.insert(valueOf(match.captured(1)), it.key());
                ++found;
            }
            // A call with anything else in it would escape the checks below.
            QVERIFY2(found == it.value().count(any), qPrintable(it.key()));
        }
        QVERIFY(m_used.size() > 200);

        QXmlStreamReader xml(contents(QStringLiteral(PINDESK_SOURCE_DIR "/translations/pindesk_zh_CN.ts")));
        QString source;
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement)
                continue;
            if (xml.name() == QLatin1String("source")) {
                source = xml.readElementText();
                QVERIFY2(!m_chinese.contains(source), qPrintable(source));
            } else if (xml.name() == QLatin1String("translation")) {
                m_chinese.insert(source, xml.readElementText());
            }
        }
        QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
    }

    void everyTextIsTranslated()
    {
        QStringList missing;
        for (auto it = m_used.cbegin(); it != m_used.cend(); ++it) {
            if (m_chinese.value(it.key()).isEmpty())
                missing.append(it.value() + QStringLiteral(": ") + it.key());
        }
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QLatin1Char('\n'))));
    }

    void everyTranslationIsUsed()
    {
        QStringList unused;
        for (auto it = m_chinese.cbegin(); it != m_chinese.cend(); ++it) {
            if (!m_used.contains(it.key()))
                unused.append(it.key());
        }
        QVERIFY2(unused.isEmpty(), qPrintable(unused.join(QLatin1Char('\n'))));
    }

    void placeholdersAgree()
    {
        for (auto it = m_chinese.cbegin(); it != m_chinese.cend(); ++it)
            QVERIFY2(placeholders(it.key()) == placeholders(it.value()), qPrintable(it.key()));
    }

    void theSourceCodeIsEnglish()
    {
        static const QRegularExpression chinese(QStringLiteral("[\\x{3000}-\\x{303f}\\x{4e00}-\\x{9fff}\\x{ff00}-\\x{ffef}]"));
        for (auto it = m_sources.cbegin(); it != m_sources.cend(); ++it)
            QVERIFY2(!it.value().contains(chinese), qPrintable(it.key()));
    }

    void theProgramHasTheWholeFile()
    {
        for (auto it = m_chinese.cbegin(); it != m_chinese.cend(); ++it) {
            const QByteArray english = it.key().toUtf8();
            QCOMPARE(i18n(english.constData(), Language::Chinese), it.value());
            QCOMPARE(i18n(english.constData(), Language::English), it.key());
        }
    }

    void theLanguageCanBeChosen()
    {
        const QString chinese = m_chinese.value(QStringLiteral("Quit"));
        QVERIFY(!chinese.isEmpty());
        setLanguage(QStringLiteral("zh_CN"));
        QCOMPARE(i18n("Quit"), chinese);
        setLanguage(QStringLiteral("en"));
        QCOMPARE(i18n("Quit"), QStringLiteral("Quit"));
    }
};

QTEST_APPLESS_MAIN(TestTranslations)
#include "test_translations.moc"
