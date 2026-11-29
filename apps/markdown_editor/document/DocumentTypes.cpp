#include "DocumentTypes.h"

#include <QFileInfo>

namespace {
QString escapedTitle(const QString& title)
{
    return title.toHtmlEscaped();
}
}

namespace DocumentTypes {

bool isEditable(DocumentWorkspace::Type type)
{
    return type == DocumentWorkspace::Type::Markdown
        || type == DocumentWorkspace::Type::Html
        || type == DocumentWorkspace::Type::Text;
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

QString id(DocumentWorkspace::Type type)
{
    switch (type) {
    case DocumentWorkspace::Type::Html:
        return QStringLiteral("html");
    case DocumentWorkspace::Type::Text:
        return QStringLiteral("text");
    case DocumentWorkspace::Type::AiConversation:
        return QStringLiteral("ai");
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
    if (type == DocumentWorkspace::Type::Text) {
        return safeTitle + QStringLiteral("\n\n");
    }
    return QStringLiteral("# %1\n\n").arg(safeTitle);
}

QString fileFilter()
{
    return QStringLiteral(
        "Markdown (*.md *.markdown *.mdown);;"
        "HTML (*.html *.htm);;"
        "纯文本 (*.txt);;"
        "所有文件 (*)");
}

QString normalizedFileName(const QString& name,
                           DocumentWorkspace::Type type)
{
    QString value = name.trimmed();
    if (value.isEmpty()) {
        value = QStringLiteral("新笔记");
    }
    const QString suffix =
        QFileInfo(value).suffix().toLower();
    if (suffix == QStringLiteral("md")
        || suffix == QStringLiteral("markdown")
        || suffix == QStringLiteral("mdown")
        || suffix == QStringLiteral("html")
        || suffix == QStringLiteral("htm")
        || suffix == QStringLiteral("txt")) {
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
    if (!info.isFile()) {
        return false;
    }
    const QString suffix = info.suffix().toLower();
    return suffix == QStringLiteral("md")
        || suffix == QStringLiteral("markdown")
        || suffix == QStringLiteral("mdown")
        || suffix == QStringLiteral("html")
        || suffix == QStringLiteral("htm")
        || suffix == QStringLiteral("txt")
        || suffix == QStringLiteral("text");
}

} // namespace DocumentTypes
