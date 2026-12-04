#include "DocumentTypes.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace {
QString escapedTitle(const QString& title)
{
    return title.toHtmlEscaped();
}

QStringList& pluginFileTypes()
{
    static QStringList extensions;
    return extensions;
}
}

namespace DocumentTypes {

bool isEditable(DocumentWorkspace::Type type)
{
    return type == DocumentWorkspace::Type::Markdown
        || type == DocumentWorkspace::Type::Html
        || type == DocumentWorkspace::Type::Text
        || type == DocumentWorkspace::Type::Json
        || type == DocumentWorkspace::Type::Xml;
}

bool isMarkdown(DocumentWorkspace::Type type)
{
    return type == DocumentWorkspace::Type::Markdown;
}

bool isHtml(DocumentWorkspace::Type type)
{
    return type == DocumentWorkspace::Type::Html;
}

bool isText(DocumentWorkspace::Type type)
{
    return type == DocumentWorkspace::Type::Text;
}

bool isJson(DocumentWorkspace::Type type)
{
    return type == DocumentWorkspace::Type::Json;
}

bool isXml(DocumentWorkspace::Type type)
{
    return type == DocumentWorkspace::Type::Xml;
}

bool isStructuredSource(DocumentWorkspace::Type type)
{
    return isJson(type) || isXml(type);
}

bool isPdf(DocumentWorkspace::Type type)
{
    return type == DocumentWorkspace::Type::Pdf;
}

bool isImage(DocumentWorkspace::Type type)
{
    return type == DocumentWorkspace::Type::Image;
}

bool isVideo(DocumentWorkspace::Type type)
{
    return type == DocumentWorkspace::Type::Video;
}

bool isReadOnlyFile(DocumentWorkspace::Type type)
{
    return isPdf(type) || isImage(type) || isVideo(type)
        || type == DocumentWorkspace::Type::OfficeDocument
        || type == DocumentWorkspace::Type::PluginDocument;
}

bool usesWebEngineBrowser(DocumentWorkspace::Type type)
{
    return isHtml(type) || isPdf(type)
        || type == DocumentWorkspace::Type::OfficeDocument
        || type == DocumentWorkspace::Type::PluginDocument;
}

QString id(DocumentWorkspace::Type type)
{
    switch (type) {
    case DocumentWorkspace::Type::Html:
        return QStringLiteral("html");
    case DocumentWorkspace::Type::Text:
        return QStringLiteral("text");
    case DocumentWorkspace::Type::Json:
        return QStringLiteral("json");
    case DocumentWorkspace::Type::Xml:
        return QStringLiteral("xml");
    case DocumentWorkspace::Type::Pdf:
        return QStringLiteral("pdf");
    case DocumentWorkspace::Type::Image:
        return QStringLiteral("image");
    case DocumentWorkspace::Type::Video:
        return QStringLiteral("video");
    case DocumentWorkspace::Type::AiConversation:
        return QStringLiteral("ai");
    case DocumentWorkspace::Type::AiExtensions:
        return QStringLiteral("ai-extensions");
    case DocumentWorkspace::Type::WebExtension:
        return QStringLiteral("web-extension");
    case DocumentWorkspace::Type::OfficeDocument:
        return QStringLiteral("office-document");
    case DocumentWorkspace::Type::PluginDocument:
        return QStringLiteral("plugin-document");
    case DocumentWorkspace::Type::RelationshipGraph:
        return QStringLiteral("relationship-graph");
    case DocumentWorkspace::Type::Settings:
        return QStringLiteral("settings");
    case DocumentWorkspace::Type::Markdown:
    default:
        return QStringLiteral("markdown");
    }
}

QString extension(DocumentWorkspace::Type type)
{
    switch (type) {
    case DocumentWorkspace::Type::Html:
        return QStringLiteral(".html");
    case DocumentWorkspace::Type::Text:
        return QStringLiteral(".txt");
    case DocumentWorkspace::Type::Json:
        return QStringLiteral(".json");
    case DocumentWorkspace::Type::Xml:
        return QStringLiteral(".xml");
    case DocumentWorkspace::Type::Pdf:
        return QStringLiteral(".pdf");
    case DocumentWorkspace::Type::Image:
        return QStringLiteral(".png");
    case DocumentWorkspace::Type::Video:
        return QStringLiteral(".mp4");
    case DocumentWorkspace::Type::RelationshipGraph:
    case DocumentWorkspace::Type::AiExtensions:
    case DocumentWorkspace::Type::WebExtension:
    case DocumentWorkspace::Type::OfficeDocument:
    case DocumentWorkspace::Type::PluginDocument:
    case DocumentWorkspace::Type::Settings:
        return QString();
    case DocumentWorkspace::Type::Markdown:
    default:
        return QStringLiteral(".md");
    }
}

QString label(DocumentWorkspace::Type type)
{
    switch (type) {
    case DocumentWorkspace::Type::Html:
        return QStringLiteral("HTML 页面");
    case DocumentWorkspace::Type::Text:
        return QStringLiteral("纯文本");
    case DocumentWorkspace::Type::Json:
        return QStringLiteral("JSON 文档");
    case DocumentWorkspace::Type::Xml:
        return QStringLiteral("XML 文档");
    case DocumentWorkspace::Type::Pdf:
        return QStringLiteral("PDF 文档");
    case DocumentWorkspace::Type::Image:
        return QStringLiteral("图片");
    case DocumentWorkspace::Type::Video:
        return QStringLiteral("视频");
    case DocumentWorkspace::Type::AiConversation:
        return QStringLiteral("AI 对话");
    case DocumentWorkspace::Type::AiExtensions:
        return QStringLiteral("扩展中心");
    case DocumentWorkspace::Type::WebExtension:
        return QStringLiteral("插件页面");
    case DocumentWorkspace::Type::OfficeDocument:
        return QStringLiteral("Office 文档");
    case DocumentWorkspace::Type::PluginDocument:
        return QStringLiteral("插件文档");
    case DocumentWorkspace::Type::RelationshipGraph:
        return QStringLiteral("关系图谱");
    case DocumentWorkspace::Type::Settings:
        return QStringLiteral("程序设置");
    case DocumentWorkspace::Type::Markdown:
    default:
        return QStringLiteral("Markdown 笔记");
    }
}

QString defaultContent(DocumentWorkspace::Type type,
                       const QString& title)
{
    const QString safeTitle =
        title.isEmpty() ? QStringLiteral("新笔记") : title;
    if (type == DocumentWorkspace::Type::Pdf
        || type == DocumentWorkspace::Type::Image
        || type == DocumentWorkspace::Type::Video
        || type == DocumentWorkspace::Type::AiExtensions
        || type == DocumentWorkspace::Type::WebExtension
        || type == DocumentWorkspace::Type::OfficeDocument
        || type == DocumentWorkspace::Type::PluginDocument
        || type == DocumentWorkspace::Type::RelationshipGraph
        || type == DocumentWorkspace::Type::Settings) {
        return QString();
    }
    if (type == DocumentWorkspace::Type::Html) {
        return QStringLiteral(
            "<!doctype html>\n"
            "<html lang=\"zh-CN\">\n"
            "<head>\n"
            "  <meta charset=\"utf-8\">\n"
            "  <meta name=\"viewport\" "
            "content=\"width=device-width, initial-scale=1\">\n"
            "  <title>%1</title>\n"
            "  <style>\n"
            "    body {\n"
            "      max-width: 900px;\n"
            "      margin: 40px auto;\n"
            "      padding: 0 24px;\n"
            "      background: #ffffff;\n"
            "      color: #1f2937;\n"
            "      font-family: system-ui, sans-serif;\n"
            "      line-height: 1.65;\n"
            "    }\n"
            "  </style>\n"
            "</head>\n"
            "<body>\n"
            "  <h1>%1</h1>\n"
            "  <p>开始编写 HTML。</p>\n"
            "</body>\n"
            "</html>\n")
            .arg(escapedTitle(safeTitle));
    }
    if (type == DocumentWorkspace::Type::Json) {
        QJsonObject object;
        object.insert(QStringLiteral("title"), safeTitle);
        return QString::fromUtf8(
            QJsonDocument(object).toJson(QJsonDocument::Indented));
    }
    if (type == DocumentWorkspace::Type::Xml) {
        return QStringLiteral(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<document>\n"
            "  <title>%1</title>\n"
            "</document>\n")
            .arg(escapedTitle(safeTitle));
    }
    if (type == DocumentWorkspace::Type::Text) {
        return safeTitle + QStringLiteral("\n\n");
    }
    return QStringLiteral("# %1\n\n").arg(safeTitle);
}

QString fileFilter()
{
    QString filter = QStringLiteral(
        "所有支持的文档 (*.md *.markdown *.mdown *.html *.htm "
        "*.txt *.text *.json *.xml *.docx *.xlsx *.csv "
        "*.pdf *.png *.jpg *.jpeg *.gif *.webp *.bmp "
        "*.svg *.mp4 *.m4v *.mov *.webm *.avi *.mkv *.wmv);;"
        "Markdown (*.md *.markdown *.mdown);;"
        "HTML (*.html *.htm);;"
        "JSON (*.json);;"
        "XML (*.xml);;"
        "Office 文档 (*.docx *.xlsx *.csv);;"
        "PDF (*.pdf);;"
        "图片 (*.png *.jpg *.jpeg *.gif *.webp *.bmp *.svg);;"
        "视频 (*.mp4 *.m4v *.mov *.webm *.avi *.mkv *.wmv);;"
        "纯文本 (*.txt);;"
        "所有文件 (*)");
    if (!pluginFileTypes().isEmpty()) {
        QString patterns;
        for (const QString& suffix : pluginFileTypes()) {
            patterns += QStringLiteral(" *.%1").arg(suffix);
        }
        filter.replace(
            QStringLiteral(" *.pdf "),
            patterns + QStringLiteral(" *.pdf "));
    }
    return filter;
}

QString normalizedFileName(const QString& name,
                           DocumentWorkspace::Type type)
{
    QString value = name.trimmed();
    if (value.isEmpty()) {
        value = QStringLiteral("新笔记");
    }
    const QString suffix = QFileInfo(value).suffix().toLower();
    if (isSupportedExtension(value)) {
        value.chop(suffix.size() + 1);
    }
    return value + extension(type);
}

DocumentWorkspace::Type fromId(
    const QString& value,
    DocumentWorkspace::Type fallback)
{
    if (value == QStringLiteral("html")) {
        return DocumentWorkspace::Type::Html;
    }
    if (value == QStringLiteral("text")
        || value == QStringLiteral("txt")) {
        return DocumentWorkspace::Type::Text;
    }
    if (value == QStringLiteral("json")) {
        return DocumentWorkspace::Type::Json;
    }
    if (value == QStringLiteral("xml")) {
        return DocumentWorkspace::Type::Xml;
    }
    if (value == QStringLiteral("pdf")) {
        return DocumentWorkspace::Type::Pdf;
    }
    if (value == QStringLiteral("image")
        || value == QStringLiteral("img")) {
        return DocumentWorkspace::Type::Image;
    }
    if (value == QStringLiteral("video")) {
        return DocumentWorkspace::Type::Video;
    }
    if (value == QStringLiteral("relationship-graph")
        || value == QStringLiteral("graph")) {
        return DocumentWorkspace::Type::RelationshipGraph;
    }
    if (value == QStringLiteral("ai-extensions")
        || value == QStringLiteral("skills")) {
        return DocumentWorkspace::Type::AiExtensions;
    }
    if (value == QStringLiteral("web-extension")) {
        return DocumentWorkspace::Type::WebExtension;
    }
    if (value == QStringLiteral("office-document")) {
        return DocumentWorkspace::Type::OfficeDocument;
    }
    if (value == QStringLiteral("plugin-document")) {
        return DocumentWorkspace::Type::PluginDocument;
    }
    if (value == QStringLiteral("settings")) {
        return DocumentWorkspace::Type::Settings;
    }
    if (value == QStringLiteral("markdown")
        || value == QStringLiteral("md")) {
        return DocumentWorkspace::Type::Markdown;
    }
    return fallback;
}

DocumentWorkspace::Type fromPath(
    const QString& path,
    DocumentWorkspace::Type fallback)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("html")
        || suffix == QStringLiteral("htm")) {
        return DocumentWorkspace::Type::Html;
    }
    if (suffix == QStringLiteral("txt")
        || suffix == QStringLiteral("text")) {
        return DocumentWorkspace::Type::Text;
    }
    if (suffix == QStringLiteral("json")) {
        return DocumentWorkspace::Type::Json;
    }
    if (suffix == QStringLiteral("xml")) {
        return DocumentWorkspace::Type::Xml;
    }
    if (suffix == QStringLiteral("pdf")) {
        return DocumentWorkspace::Type::Pdf;
    }
    if (suffix == QStringLiteral("docx")
        || suffix == QStringLiteral("xlsx")
        || suffix == QStringLiteral("csv")) {
        return DocumentWorkspace::Type::OfficeDocument;
    }
    if (isPluginFileType(suffix)) {
        return DocumentWorkspace::Type::PluginDocument;
    }
    if (suffix == QStringLiteral("png")
        || suffix == QStringLiteral("jpg")
        || suffix == QStringLiteral("jpeg")
        || suffix == QStringLiteral("gif")
        || suffix == QStringLiteral("webp")
        || suffix == QStringLiteral("bmp")
        || suffix == QStringLiteral("svg")) {
        return DocumentWorkspace::Type::Image;
    }
    if (suffix == QStringLiteral("mp4")
        || suffix == QStringLiteral("m4v")
        || suffix == QStringLiteral("mov")
        || suffix == QStringLiteral("webm")
        || suffix == QStringLiteral("avi")
        || suffix == QStringLiteral("mkv")
        || suffix == QStringLiteral("wmv")) {
        return DocumentWorkspace::Type::Video;
    }
    if (suffix == QStringLiteral("md")
        || suffix == QStringLiteral("markdown")
        || suffix == QStringLiteral("mdown")) {
        return DocumentWorkspace::Type::Markdown;
    }
    return fallback;
}

bool isSupportedPath(const QString& path)
{
    const QFileInfo info(path);
    return info.isFile() && isSupportedExtension(path);
}

bool isSupportedExtension(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QStringLiteral("md")
        || suffix == QStringLiteral("markdown")
        || suffix == QStringLiteral("mdown")
        || suffix == QStringLiteral("html")
        || suffix == QStringLiteral("htm")
        || suffix == QStringLiteral("txt")
        || suffix == QStringLiteral("text")
        || suffix == QStringLiteral("json")
        || suffix == QStringLiteral("xml")
        || suffix == QStringLiteral("docx")
        || suffix == QStringLiteral("xlsx")
        || suffix == QStringLiteral("csv")
        || isPluginFileType(suffix)
        || suffix == QStringLiteral("pdf")
        || suffix == QStringLiteral("png")
        || suffix == QStringLiteral("jpg")
        || suffix == QStringLiteral("jpeg")
        || suffix == QStringLiteral("gif")
        || suffix == QStringLiteral("webp")
        || suffix == QStringLiteral("bmp")
        || suffix == QStringLiteral("svg")
        || suffix == QStringLiteral("mp4")
        || suffix == QStringLiteral("m4v")
        || suffix == QStringLiteral("mov")
        || suffix == QStringLiteral("webm")
        || suffix == QStringLiteral("avi")
        || suffix == QStringLiteral("mkv")
        || suffix == QStringLiteral("wmv");
}

void registerPluginFileTypes(const QStringList& extensions)
{
    pluginFileTypes().clear();
    for (QString extension : extensions) {
        extension = extension.trimmed().toLower();
        if (extension.startsWith(QLatin1Char('.'))) {
            extension.remove(0, 1);
        }
        if (!extension.isEmpty()
            && !pluginFileTypes().contains(extension)) {
            pluginFileTypes().append(extension);
        }
    }
}

bool isPluginFileType(const QString& extension)
{
    QString suffix = extension.trimmed().toLower();
    if (suffix.startsWith(QLatin1Char('.'))) {
        suffix.remove(0, 1);
    }
    return pluginFileTypes().contains(suffix);
}

} // namespace DocumentTypes
