// SPDX-FileCopyrightText: 2026 EvangeYu
// SPDX-License-Identifier: MIT
#include "platform/mac/mac_launch.h"

#include <QXmlStreamWriter>

namespace pd::mac {

QString bundleOf(const QString &executable)
{
    const qsizetype at = executable.lastIndexOf(QLatin1String(".app/Contents/MacOS/"));
    return at <= 0 || executable.at(at - 1) == QLatin1Char('/') ? QString() : executable.left(at + 4);
}

QByteArray launchAgent(const QString &label, const QString &executable)
{
    QByteArray out;
    QXmlStreamWriter xml(&out);
    xml.setAutoFormatting(true);
    const auto text = [&xml](const char *key, const QString &value) {
        xml.writeTextElement(QStringLiteral("key"), QLatin1String(key));
        xml.writeTextElement(QStringLiteral("string"), value);
    };
    xml.writeStartDocument();
    xml.writeDTD(QStringLiteral("<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                                "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"));
    xml.writeStartElement(QStringLiteral("plist"));
    xml.writeAttribute(QStringLiteral("version"), QStringLiteral("1.0"));
    xml.writeStartElement(QStringLiteral("dict"));
    text("Label", label);
    xml.writeTextElement(QStringLiteral("key"), QStringLiteral("ProgramArguments"));
    xml.writeStartElement(QStringLiteral("array"));
    xml.writeTextElement(QStringLiteral("string"), executable);
    xml.writeTextElement(QStringLiteral("string"), QStringLiteral("background"));
    xml.writeEndElement();
    xml.writeTextElement(QStringLiteral("key"), QStringLiteral("RunAtLoad"));
    xml.writeEmptyElement(QStringLiteral("true"));
    text("LimitLoadToSessionType", QStringLiteral("Aqua"));  // only where there is a desktop
    text("ProcessType", QStringLiteral("Interactive"));      // not slowed down like a background job
    text("AssociatedBundleIdentifiers", label);              // the name shown under Login Items
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndDocument();
    return out;
}

}  // namespace pd::mac
