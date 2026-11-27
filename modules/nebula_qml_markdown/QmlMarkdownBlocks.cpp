#include "QmlMarkdownBlocks.h"

#include "nebula/markdown/MarkdownRenderer.h"
#include "nebula/theme/widget/DesignThemeManager.h"

#include <QRegularExpression>
#include <QSet>
#include <QStringList>

namespace {
QString themeColor(const QString& token, const QString& fallback)
{
    return DesignThemeManager::instance()->color(token, QColor(fallback))
        .name(QColor::HexRgb);
}

QString esc(const QString& text)
{
    return text.toHtmlEscaped();
}

QString inlineHtml(const QString& markdown)
{
    QString html = MarkdownRenderer::toHtml(markdown);
    const QString mono = DesignThemeManager::instance()->stringValue(
        QStringLiteral("typography.familyMono"), QStringLiteral("Consolas"));
    const QString codeBackground = themeColor(
        QStringLiteral("appCodeSurface"), QStringLiteral("#0B0F14"));
    const QString codeText = themeColor(
        QStringLiteral("appCodeText"), QStringLiteral("#D8E1EF"));
    const QString accent = themeColor(
        QStringLiteral("appAccent"), QStringLiteral("#84B4FF"));
    const QString title = themeColor(
        QStringLiteral("appText"), QStringLiteral("#E8EDF5"));
    html.replace(QStringLiteral("<code>"),
        QStringLiteral("<code style=\"font-family:'%1';background-color:%2;"
                       "color:%3;\">")
            .arg(mono, codeBackground, codeText));
    html.replace(QStringLiteral("<a "),
        QStringLiteral("<a style=\"color:%1;text-decoration:none;\" ")
            .arg(accent));
    html.replace(QStringLiteral("<strong>"),
                 QStringLiteral("<strong style=\"color:%1;\">").arg(title));
    html.replace(QStringLiteral("<em>"),
                 QStringLiteral("<em style=\"color:%1;\">").arg(accent));
    return html;
}

bool isBlockStart(const QString& line)
{
    const QString trimmed = line.trimmed();
    return trimmed.isEmpty()
        || trimmed.startsWith(QLatin1Char('#'))
        || trimmed.startsWith(QStringLiteral("```"))
        || trimmed.startsWith(QStringLiteral("~~~"))
        || trimmed.startsWith(QStringLiteral(">"))
        || trimmed.startsWith(QStringLiteral("|"))
        || QRegularExpression(QStringLiteral("^[-*+]\\s+"))
               .match(trimmed).hasMatch()
        || QRegularExpression(QStringLiteral("^\\d+[.)]\\s+"))
               .match(trimmed).hasMatch()
        || trimmed == QStringLiteral("---")
        || trimmed == QStringLiteral("***");
}

QString highlightedCode(const QString& code, const QString& language)
{
    static const QSet<QString> keywords = {
        QStringLiteral("alignas"), QStringLiteral("alignof"),
        QStringLiteral("auto"), QStringLiteral("bool"), QStringLiteral("break"),
        QStringLiteral("case"), QStringLiteral("catch"), QStringLiteral("class"),
        QStringLiteral("const"), QStringLiteral("constexpr"),
        QStringLiteral("continue"), QStringLiteral("default"),
        QStringLiteral("delete"), QStringLiteral("do"), QStringLiteral("else"),
        QStringLiteral("enum"), QStringLiteral("explicit"),
        QStringLiteral("export"), QStringLiteral("extern"),
        QStringLiteral("false"), QStringLiteral("for"), QStringLiteral("friend"),
        QStringLiteral("if"), QStringLiteral("import"), QStringLiteral("inline"),
        QStringLiteral("int"), QStringLiteral("namespace"),
        QStringLiteral("new"), QStringLiteral("nullptr"), QStringLiteral("on"),
        QStringLiteral("override"), QStringLiteral("private"),
        QStringLiteral("property"), QStringLiteral("protected"),
        QStringLiteral("public"), QStringLiteral("readonly"),
        QStringLiteral("return"), QStringLiteral("signal"), QStringLiteral("slot"),
        QStringLiteral("static"), QStringLiteral("struct"),
        QStringLiteral("switch"), QStringLiteral("template"),
        QStringLiteral("this"), QStringLiteral("throw"), QStringLiteral("true"),
        QStringLiteral("try"), QStringLiteral("typedef"), QStringLiteral("using"),
        QStringLiteral("virtual"), QStringLiteral("void"), QStringLiteral("while")
    };

    const QString base = themeColor(
        QStringLiteral("appCodeText"), QStringLiteral("#D8E1EF"));
    const QString accent = themeColor(
        QStringLiteral("appAccent"), QStringLiteral("#84B4FF"));
    const QString comment = themeColor(
        QStringLiteral("appTextMuted"), QStringLiteral("#929CAD"));
    const QString stringColor = themeColor(
        QStringLiteral("appSuccess"), QStringLiteral("#76D7B3"));
    const QString numberColor = themeColor(
        QStringLiteral("appError"), QStringLiteral("#FFAAA8"));

    const QRegularExpression tokenPattern(QStringLiteral(
        "//[^\\n]*|/\\*[\\s\\S]*?\\*/|\"(?:\\\\.|[^\"\\\\])*\"|"
        "'(?:\\\\.|[^'\\\\])*'|#[A-Za-z_][A-Za-z0-9_]*|"
        "\\b\\d+(?:\\.\\d+)?\\b|\\b[A-Za-z_][A-Za-z0-9_]*\\b"));
    auto highlightLine = [&](const QString& rawLine) {
        int sourceLeading = 0;
        int renderedSpaces = 0;
        while (sourceLeading < rawLine.size()
               && (rawLine.at(sourceLeading) == QLatin1Char(' ')
                   || rawLine.at(sourceLeading) == QLatin1Char('\t'))) {
            renderedSpaces += rawLine.at(sourceLeading) == QLatin1Char('\t')
                ? 4 : 1;
            ++sourceLeading;
        }
        QString lineHtml;
        for (int index = 0; index < renderedSpaces; ++index) {
            lineHtml += QStringLiteral("&nbsp;");
        }
        const QString line = rawLine.mid(sourceLeading);
        int cursor = 0;
        auto it = tokenPattern.globalMatch(line);
        while (it.hasNext()) {
            const auto match = it.next();
            lineHtml += esc(line.mid(cursor, match.capturedStart() - cursor));
            const QString token = match.captured();
            QString color = base;
            if (token.startsWith(QStringLiteral("//"))
                || token.startsWith(QStringLiteral("/*"))) {
                color = comment;
            } else if (token.startsWith(QLatin1Char('"'))
                       || token.startsWith(QLatin1Char('\''))) {
                color = stringColor;
            } else if (token.startsWith(QLatin1Char('#'))) {
                color = accent;
            } else if (token.at(0).isDigit()) {
                color = numberColor;
            } else if (keywords.contains(token)
                       || (language == QStringLiteral("cmake")
                           && token.startsWith(QStringLiteral("qt_")))) {
                color = accent;
            }
            lineHtml += QStringLiteral("<span style=\"color:%1;\">%2</span>")
                .arg(color, esc(token));
            cursor = match.capturedEnd();
        }
        lineHtml += esc(line.mid(cursor));
        return lineHtml;
    };

    QStringList renderedLines;
    const QStringList lines = code.split(QLatin1Char('\n'));
    for (const QString& line : lines) {
        renderedLines.append(highlightLine(line));
    }
    return renderedLines.join(QStringLiteral("<br>"));
}

QVariantMap paragraphBlock(const QString& markdown)
{
    QVariantMap block;
    block.insert(QStringLiteral("type"), QStringLiteral("paragraph"));
    block.insert(QStringLiteral("html"), inlineHtml(markdown));
    return block;
}
}

QVariantList QmlMarkdownBlocks::parse(const QString& markdown)
{
    QVariantList blocks;
    const QStringList lines = markdown.split(QLatin1Char('\n'));
    int index = 0;
    QString paragraph;

    auto flushParagraph = [&]() {
        const QString text = paragraph.trimmed();
        if (!text.isEmpty()) {
            blocks.append(paragraphBlock(text));
        }
        paragraph.clear();
    };

    while (index < lines.size()) {
        const QString line = lines.at(index);
        const QString trimmed = line.trimmed();

        if (trimmed.isEmpty()) {
            flushParagraph();
            ++index;
            continue;
        }

        if (trimmed.startsWith(QStringLiteral("```"))
            || trimmed.startsWith(QStringLiteral("~~~"))) {
            flushParagraph();
            const QString fence = trimmed.left(3);
            const QString language =
                trimmed.mid(3).trimmed().section(QLatin1Char(' '), 0, 0);
            ++index;
            QStringList codeLines;
            while (index < lines.size()
                   && !lines.at(index).trimmed().startsWith(fence)) {
                codeLines.append(lines.at(index));
                ++index;
            }
            if (index < lines.size()) {
                ++index;
            }
            QVariantMap block;
            block.insert(QStringLiteral("type"), QStringLiteral("code"));
            block.insert(QStringLiteral("language"), language);
            const QString code = codeLines.join(QLatin1Char('\n'));
            block.insert(QStringLiteral("code"), code);
            block.insert(QStringLiteral("html"),
                         highlightedCode(code, language.toLower()));
            blocks.append(block);
            continue;
        }

        if (trimmed.startsWith(QLatin1Char('#'))
            && trimmed.contains(QLatin1Char(' '))) {
            flushParagraph();
            int level = 0;
            while (level < trimmed.size()
                   && trimmed.at(level) == QLatin1Char('#')) {
                ++level;
            }
            QVariantMap block;
            block.insert(QStringLiteral("type"), QStringLiteral("heading"));
            block.insert(QStringLiteral("level"), qMin(level, 4));
            block.insert(QStringLiteral("html"),
                         inlineHtml(trimmed.mid(level).trimmed()));
            blocks.append(block);
            ++index;
            continue;
        }

        if (trimmed.startsWith(QLatin1Char('>'))) {
            flushParagraph();
            QStringList quote;
            while (index < lines.size()
                   && lines.at(index).trimmed().startsWith(QLatin1Char('>'))) {
                QString value = lines.at(index).trimmed().mid(1);
                if (value.startsWith(QLatin1Char(' '))) {
                    value.remove(0, 1);
                }
                quote.append(value);
                ++index;
            }
            QVariantMap block;
            block.insert(QStringLiteral("type"), QStringLiteral("quote"));
            block.insert(QStringLiteral("html"),
                         inlineHtml(quote.join(QLatin1Char('\n'))));
            blocks.append(block);
            continue;
        }

        const bool tableSeparator = index + 1 < lines.size()
            && trimmed.startsWith(QLatin1Char('|'))
            && QRegularExpression(QStringLiteral(
                "^\\|?\\s*:?-{3,}:?\\s*(\\|\\s*:?-{3,}:?\\s*)+\\|?$"))
                .match(lines.at(index + 1).trimmed()).hasMatch();
        if (tableSeparator) {
            flushParagraph();
            auto cells = [](const QString& row) {
                QString value = row.trimmed();
                if (value.startsWith(QLatin1Char('|'))) {
                    value.remove(0, 1);
                }
                if (value.endsWith(QLatin1Char('|'))) {
                    value.chop(1);
                }
                QStringList parts = value.split(QLatin1Char('|'));
                QVariantList result;
                for (QString part : parts) {
                    result.append(inlineHtml(part.trimmed()));
                }
                return result;
            };
            QVariantList headers = cells(trimmed);
            ++index;
            ++index;
            QVariantList rows;
            int rowIndex = 0;
            while (index < lines.size()
                   && lines.at(index).trimmed().startsWith(QLatin1Char('|'))) {
                QVariantMap row;
                row.insert(QStringLiteral("cells"),
                           cells(lines.at(index).trimmed()));
                row.insert(QStringLiteral("index"), rowIndex++);
                rows.append(row);
                ++index;
            }
            QVariantMap block;
            block.insert(QStringLiteral("type"), QStringLiteral("table"));
            block.insert(QStringLiteral("headers"), headers);
            block.insert(QStringLiteral("rows"), rows);
            block.insert(QStringLiteral("columns"), headers.size());
            blocks.append(block);
            continue;
        }

        const bool listLine =
            QRegularExpression(QStringLiteral("^[-*+]\\s+"))
                .match(trimmed).hasMatch()
            || QRegularExpression(QStringLiteral("^\\d+[.)]\\s+"))
                .match(trimmed).hasMatch();
        if (listLine) {
            flushParagraph();
            QStringList listLines;
            while (index < lines.size()) {
                const QString item = lines.at(index).trimmed();
                const bool itemIsList =
                    QRegularExpression(QStringLiteral("^[-*+]\\s+"))
                        .match(item).hasMatch()
                    || QRegularExpression(QStringLiteral("^\\d+[.)]\\s+"))
                        .match(item).hasMatch();
                if (!itemIsList
                    && !lines.at(index).startsWith(QStringLiteral("  "))) {
                    break;
                }
                listLines.append(lines.at(index));
                ++index;
            }
            QVariantMap block;
            block.insert(QStringLiteral("type"), QStringLiteral("list"));
            block.insert(QStringLiteral("html"),
                         inlineHtml(listLines.join(QLatin1Char('\n'))));
            blocks.append(block);
            continue;
        }

        if (trimmed == QStringLiteral("---")
            || trimmed == QStringLiteral("***")) {
            flushParagraph();
            QVariantMap block;
            block.insert(QStringLiteral("type"), QStringLiteral("rule"));
            blocks.append(block);
            ++index;
            continue;
        }

        if (!paragraph.isEmpty()) {
            paragraph += QLatin1Char('\n');
        }
        paragraph += line;
        ++index;
    }
    flushParagraph();
    return blocks;
}


