// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "core/i18n.h"

#include <QFile>
#include <QHash>
#include <QLocale>
#include <QXmlStreamReader>

#include <optional>

// Part of a static library, so the resource has to be asked for (outside any namespace).
static void initTranslations()
{
    Q_INIT_RESOURCE(translations);
}

namespace pd {

namespace {

std::optional<Language> s_language;

Language systemLanguage()
{
    const QStringList wanted = QLocale::system().uiLanguages();
    return wanted.value(0).startsWith(QLatin1String("zh")) ? Language::Chinese : Language::English;
}

QHash<QString, QString> readChinese()
{
    initTranslations();
    QHash<QString, QString> out;
    QFile file(QStringLiteral(":/pindesk/pindesk_zh_CN.ts"));
    if (!file.open(QIODevice::ReadOnly))
        return out;
    QXmlStreamReader xml(&file);
    QString source;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (xml.name() == QLatin1String("source"))
            source = xml.readElementText();
        else if (xml.name() == QLatin1String("translation"))
            out.insert(source, xml.readElementText());
    }
    return out;
}

}  // namespace

void setLanguage(const QString &name)
{
    if (name.startsWith(QLatin1String("zh"), Qt::CaseInsensitive))
        s_language = Language::Chinese;
    else if (name.startsWith(QLatin1String("en"), Qt::CaseInsensitive))
        s_language = Language::English;
    else
        s_language = systemLanguage();
}

QString i18n(const char *english)
{
    if (!s_language)
        s_language = systemLanguage();
    return i18n(english, *s_language);
}

QString i18n(const char *english, Language language)
{
    const QString text = QString::fromUtf8(english);
    if (language == Language::English)
        return text;
    static const QHash<QString, QString> chinese = readChinese();
    return chinese.value(text, text);
}

}  // namespace pd
