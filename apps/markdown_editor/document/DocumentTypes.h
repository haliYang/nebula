#pragma once

#include "DocumentWorkspace.h"

#include <QString>

namespace DocumentTypes {

bool isEditable(DocumentWorkspace::Type type);
bool isMarkdown(DocumentWorkspace::Type type);
bool isHtml(DocumentWorkspace::Type type);
bool isText(DocumentWorkspace::Type type);
bool isJson(DocumentWorkspace::Type type);
bool isXml(DocumentWorkspace::Type type);
bool isStructuredSource(DocumentWorkspace::Type type);
bool isPdf(DocumentWorkspace::Type type);
bool isImage(DocumentWorkspace::Type type);
bool isVideo(DocumentWorkspace::Type type);
bool isReadOnlyFile(DocumentWorkspace::Type type);
bool usesWebEngineBrowser(DocumentWorkspace::Type type);

QString id(DocumentWorkspace::Type type);
QString extension(DocumentWorkspace::Type type);
QString label(DocumentWorkspace::Type type);
QString defaultContent(DocumentWorkspace::Type type,
                       const QString& title);
QString fileFilter();
QString normalizedFileName(const QString& name,
                           DocumentWorkspace::Type type);

DocumentWorkspace::Type fromId(
    const QString& value,
    DocumentWorkspace::Type fallback = DocumentWorkspace::Type::Markdown);
DocumentWorkspace::Type fromPath(
    const QString& path,
    DocumentWorkspace::Type fallback = DocumentWorkspace::Type::Markdown);

bool isSupportedPath(const QString& path);
bool isSupportedExtension(const QString& path);
void registerPluginFileTypes(const QStringList& extensions);
bool isPluginFileType(const QString& extension);

} // namespace DocumentTypes
