#include "StructuredSourceFormatter.h"

#include "DocumentTypes.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QPair>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace {
QPair<int, int> lineAndColumn(
    const QString& source, int byteOffset)
{
    const QByteArray bytes = source.toUtf8();
    const QByteArray prefix =
        bytes.left(qBound(0, byteOffset, bytes.size()));
    const int line = prefix.count('\n') + 1;
    const int lastNewline = prefix.lastIndexOf('\n');
    const int column = prefix.size() - lastNewline;
    return {line, column};
}
}

StructuredSourceAnalysis StructuredSourceFormatter::analyze(
    DocumentWorkspace::Type type, const QString& source)
{
    if (DocumentTypes::isJson(type)) {
        return analyzeJson(source);
    }
    if (DocumentTypes::isXml(type)) {
        return analyzeXml(source);
    }
    return {};
}

StructuredSourceAnalysis StructuredSourceFormatter::analyzeJson(
    const QString& source)
{
    StructuredSourceAnalysis result;
    QJsonParseError error;
    const QJsonDocument document =
        QJsonDocument::fromJson(source.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError) {
        const QPair<int, int> position =
            lineAndColumn(source, error.offset);
        result.preview = source;
        result.diagnostic =
            QStringLiteral("JSON 解析错误：第 %1 行，第 %2 列：%3")
                .arg(position.first)
                .arg(position.second)
                .arg(error.errorString());
        return result;
    }
    result.valid = true;
    result.preview = QString::fromUtf8(
        document.toJson(QJsonDocument::Indented));
    result.diagnostic = QStringLiteral("语法有效");
    return result;
}

StructuredSourceAnalysis StructuredSourceFormatter::analyzeXml(
    const QString& source)
{
    StructuredSourceAnalysis result;
    QXmlStreamReader reader(source);
    QString formatted;
    QXmlStreamWriter writer(&formatted);
    writer.setAutoFormatting(true);
    writer.setAutoFormattingIndent(2);

    bool started = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!started && reader.tokenType() == QXmlStreamReader::StartDocument) {
            writer.writeStartDocument(
                reader.documentVersion().toString());
            started = true;
        }
        switch (reader.tokenType()) {
        case QXmlStreamReader::StartElement:
            writer.writeStartElement(
                reader.qualifiedName().toString());
            writer.writeAttributes(reader.attributes());
            break;
        case QXmlStreamReader::EndElement:
            writer.writeEndElement();
            break;
        case QXmlStreamReader::Characters:
            writer.writeCharacters(reader.text().toString());
            break;
        case QXmlStreamReader::Comment:
            writer.writeComment(reader.text().toString());
            break;
        case QXmlStreamReader::ProcessingInstruction:
            writer.writeProcessingInstruction(
                reader.processingInstructionTarget().toString(),
                reader.processingInstructionData().toString());
            break;
        case QXmlStreamReader::DTD:
            writer.writeDTD(reader.text().toString());
            break;
        case QXmlStreamReader::EntityReference:
            writer.writeEntityReference(reader.name().toString());
            break;
        case QXmlStreamReader::EndDocument:
            writer.writeEndDocument();
            break;
        default:
            break;
        }
    }

    if (reader.hasError()) {
        result.preview = source;
        result.diagnostic =
            QStringLiteral("XML 解析错误：第 %1 行，第 %2 列：%3")
                .arg(reader.lineNumber())
                .arg(reader.columnNumber())
                .arg(reader.errorString());
        return result;
    }
    result.valid = true;
    result.preview = formatted;
    result.diagnostic = QStringLiteral("语法有效");
    return result;
}
