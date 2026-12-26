#include "QmlMarkdownBlocks.h"

#include "QmlMarkdownFormatter.h"
#include "QmlNativeCharts.h"
#include "QmlNativeDiagrams.h"
#include "QmlNativeMath.h"
#include "QmlSyntaxHighlighter.h"

#include <QRegularExpression>
#include <QStringList>

namespace {
struct Fence {
    QChar marker;
    int length = 0;
    QString info;
};

Fence fenceAt(const QString& line)
{
    static const QRegularExpression expression(QStringLiteral(
        "^\\s{0,3}(`{3,}|~{3,})(.*)$"));
    const auto match = expression.match(line);
    if (!match.hasMatch()) {
        return {};
    }
    const QString marker = match.captured(1);
    return {marker.at(0), marker.size(), match.captured(2).trimmed()};
}

bool closesFence(const QString& line, const Fence& fence)
{
    static const QRegularExpression expression(QStringLiteral(
        "^\\s{0,3}(`{3,}|~{3,})\\s*$"));
    const auto match = expression.match(line);
    return match.hasMatch()
        && match.captured(1).at(0) == fence.marker
        && match.captured(1).size() >= fence.length;
}

QString codeLanguage(const QString& info)
{
    QString value = info;
    value.remove(QRegularExpression(QStringLiteral("\\{.*\\}")));
    value = value.trimmed().section(QLatin1Char(' '), 0, 0);
    return QmlSyntaxHighlighter::normalizeLanguage(value);
}

QStringList splitTableRow(const QString& source)
{
    QString row = source.trimmed();
    if (row.startsWith(QLatin1Char('|'))) {
        row.remove(0, 1);
    }
    if (row.endsWith(QLatin1Char('|'))
        && !row.endsWith(QStringLiteral("\\|"))) {
        row.chop(1);
    }

    QStringList cells;
    QString cell;
    bool escaped = false;
    bool inCode = false;
    for (int index = 0; index < row.size(); ++index) {
        const QChar value = row.at(index);
        if (escaped) {
            cell += value;
            escaped = false;
            continue;
        }
        if (value == QLatin1Char('\\')) {
            escaped = true;
            cell += value;
            continue;
        }
        if (value == QLatin1Char('`')) {
            inCode = !inCode;
            cell += value;
            continue;
        }
        if (value == QLatin1Char('|') && !inCode) {
            cells.append(cell.trimmed());
            cell.clear();
            continue;
        }
        cell += value;
    }
    cells.append(cell.trimmed());
    return cells;
}

bool isTableSeparator(const QString& line)
{
    const QStringList cells = splitTableRow(line);
    if (cells.size() < 2) {
        return false;
    }
    static const QRegularExpression separator(QStringLiteral(
        "^:?-{3,}:?$"));
    for (const QString& cell : cells) {
        if (!separator.match(cell.trimmed()).hasMatch()) {
            return false;
        }
    }
    return true;
}

QString alignmentFor(const QString& separator)
{
    const QString value = separator.trimmed();
    if (value.startsWith(QLatin1Char(':'))
        && value.endsWith(QLatin1Char(':'))) {
        return QStringLiteral("center");
    }
    if (value.endsWith(QLatin1Char(':'))) {
        return QStringLiteral("right");
    }
    return QStringLiteral("left");
}

bool isRule(const QString& line)
{
    static const QRegularExpression expression(QStringLiteral(
        "^\\s{0,3}(?:\\*\\s*){3,}$|"
        "^\\s{0,3}(?:-\\s*){3,}$|"
        "^\\s{0,3}(?:_\\s*){3,}$"));
    return expression.match(line).hasMatch();
}

QString quoteLine(const QString& line)
{
    QString value = line;
    value.remove(QRegularExpression(QStringLiteral("^\\s{0,3}>\\s?")));
    return value;
}

QString decodeAttribute(QString value)
{
    value.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    value.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    value.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    return value;
}

QString trimTrailingParagraphMargin(QString html)
{
    const QString margin = QStringLiteral("margin:0 0 8px 0;");
    const int index = html.lastIndexOf(margin);
    if (index >= 0) {
        html.replace(index, margin.size(), QStringLiteral("margin:0;"));
    }
    return html;
}

QVariantMap imageBlock(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options)
{
    if (options.imagePolicy
        == MarkdownRenderer::ImagePolicy::Strip) {
        return {};
    }
    const QString html = MarkdownRenderer::toHtml(markdown, options);
    static const QRegularExpression imageTag(
        QStringLiteral("<img\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    const auto image = imageTag.match(html);
    int imageCount = 0;
    auto images = imageTag.globalMatch(html);
    while (images.hasNext()) {
        images.next();
        ++imageCount;
    }
    if (!image.hasMatch() || imageCount != 1) {
        return {};
    }

    QString remainder = html;
    remainder.remove(imageTag);
    remainder.remove(QRegularExpression(
        QStringLiteral("</?p\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption));
    if (!remainder.trimmed().isEmpty()) {
        return {};
    }

    static const QRegularExpression sourceAttribute(
        QStringLiteral("\\bsrc\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression altAttribute(
        QStringLiteral("\\balt\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression titleAttribute(
        QStringLiteral("\\btitle\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption);
    const auto source = sourceAttribute.match(image.captured());
    if (!source.hasMatch()) {
        return {};
    }
    const auto alt = altAttribute.match(image.captured());
    const auto title = titleAttribute.match(image.captured());

    QVariantMap block;
    block.insert(QStringLiteral("type"), QStringLiteral("image"));
    block.insert(QStringLiteral("source"),
                 decodeAttribute(source.captured(2)));
    block.insert(QStringLiteral("alt"),
                 alt.hasMatch()
                     ? decodeAttribute(alt.captured(2)) : QString());
    block.insert(QStringLiteral("caption"),
                 title.hasMatch()
                     ? decodeAttribute(title.captured(2))
                     : (alt.hasMatch()
                            ? decodeAttribute(alt.captured(2)) : QString()));
    return block;
}

QVariantMap paragraphBlock(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options)
{
    const QVariantMap image = imageBlock(markdown, options);
    if (!image.isEmpty()) {
        return image;
    }
    QVariantMap block;
    block.insert(QStringLiteral("type"), QStringLiteral("paragraph"));
    block.insert(QStringLiteral("html"),
                 QmlMarkdownFormatter::inlineHtml(
                     markdown.trimmed(), options));
    return block;
}

QVariantMap alertBlock(
    const QString& kind,
    const QString& body,
    const MarkdownRenderer::RenderOptions& options)
{
    QString title;
    QString icon;
    if (kind == QStringLiteral("note")) {
        title = QStringLiteral("说明");
        icon = QStringLiteral("i");
    } else if (kind == QStringLiteral("tip")) {
        title = QStringLiteral("提示");
        icon = QStringLiteral("✓");
    } else if (kind == QStringLiteral("important")) {
        title = QStringLiteral("重要");
        icon = QStringLiteral("!");
    } else if (kind == QStringLiteral("warning")) {
        title = QStringLiteral("警告");
        icon = QStringLiteral("!");
    } else {
        title = QStringLiteral("注意");
        icon = QStringLiteral("×");
    }

    QVariantMap block;
    block.insert(QStringLiteral("type"), QStringLiteral("alert"));
    block.insert(QStringLiteral("alertKind"), kind);
    block.insert(QStringLiteral("title"), title);
    block.insert(QStringLiteral("icon"), icon);
    block.insert(QStringLiteral("html"),
                 trimTrailingParagraphMargin(
                     QmlMarkdownFormatter::inlineHtml(
                         body.trimmed(), options)));
    return block;
}

QString normalizeListMarker(const QString& marker)
{
    if (marker == QStringLiteral("-") || marker == QStringLiteral("*")
        || marker == QStringLiteral("+")) {
        return QStringLiteral("•");
    }
    return marker;
}
}

QVariantList QmlMarkdownBlocks::parse(const QString& markdown)
{
    return parse(markdown, MarkdownRenderer::RenderOptions());
}

QVariantList QmlMarkdownBlocks::parse(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options)
{
    QVariantList blocks;
    if (markdown.isEmpty()) {
        return blocks;
    }

    const QStringList lines = markdown.split(QLatin1Char('\n'));
    int index = 0;
    int headingIndex = 0;
    int taskIndex = 0;
    QString paragraph;

    auto flushParagraph = [&]() {
        const QString text = paragraph.trimmed();
        if (!text.isEmpty()) {
            blocks.append(paragraphBlock(text, options));
        }
        paragraph.clear();
    };
    auto appendMathBlock = [&](const QString& formula) {
        QVariantMap block;
        block.insert(QStringLiteral("type"), QStringLiteral("math"));
        block.insert(QStringLiteral("formula"), formula);
        block.insert(
            QStringLiteral("formulaDisplay"),
            QmlMarkdownFormatter::mathText(formula));
        const QVariantMap native = QmlNativeMath::render(formula);
        if (!native.isEmpty()) {
            block.insert(
                QStringLiteral("formulaSvgLight"),
                native.value(QStringLiteral("svgLightBase64")));
            block.insert(
                QStringLiteral("formulaSvgDark"),
                native.value(QStringLiteral("svgDarkBase64")));
            block.insert(
                QStringLiteral("formulaWidth"),
                native.value(QStringLiteral("width")));
            block.insert(
                QStringLiteral("formulaHeight"),
                native.value(QStringLiteral("height")));
        }
        blocks.append(block);
    };

    while (index < lines.size()) {
        const QString line = lines.at(index);
        const QString trimmed = line.trimmed();

        if (trimmed.isEmpty()) {
            flushParagraph();
            ++index;
            continue;
        }

        const Fence fence = fenceAt(line);
        if (fence.length > 0) {
            flushParagraph();
            const QString language = codeLanguage(fence.info);
            ++index;
            QStringList codeLines;
            while (index < lines.size()
                   && !closesFence(lines.at(index), fence)) {
                codeLines.append(lines.at(index));
                ++index;
            }
            if (index < lines.size()) {
                ++index;
            }
            const QString code = codeLines.join(QLatin1Char('\n'));
            QVariantMap block =
                QmlNativeDiagrams::parse(language, code);
            if (block.isEmpty()) {
                block = QmlNativeCharts::parse(language, code);
            }
            if (!block.isEmpty()) {
                block.insert(QStringLiteral("language"), language);
                block.insert(
                    QStringLiteral("languageLabel"),
                    block.value(QStringLiteral("type")).toString()
                            == QStringLiteral("chart")
                        ? QStringLiteral("ECharts 原生")
                        : (block.value(QStringLiteral("diagramType"))
                                   .toString()
                               == QStringLiteral("mindmap")
                               ? QStringLiteral("原生思维导图")
                               : QStringLiteral("原生流程图")));
                block.insert(QStringLiteral("code"), code);
                block.insert(
                    QStringLiteral("lineCount"), codeLines.size());
                blocks.append(block);
                continue;
            }
            block.insert(QStringLiteral("type"), QStringLiteral("code"));
            block.insert(QStringLiteral("language"), language);
            block.insert(QStringLiteral("languageLabel"),
                         QmlSyntaxHighlighter::displayLanguage(language));
            block.insert(QStringLiteral("code"), code);
            block.insert(QStringLiteral("lineCount"), codeLines.size());
            block.insert(QStringLiteral("html"),
                         QmlMarkdownFormatter::highlightedCode(
                             code, language));
            blocks.append(block);
            continue;
        }

        if (trimmed == QStringLiteral("$$")) {
            flushParagraph();
            ++index;
            QStringList formulaLines;
            while (index < lines.size()
                   && lines.at(index).trimmed() != QStringLiteral("$$")) {
                formulaLines.append(lines.at(index));
                ++index;
            }
            if (index < lines.size()) {
                ++index;
            }
            appendMathBlock(
                formulaLines.join(QLatin1Char('\n')).trimmed());
            continue;
        }

        static const QRegularExpression inlineDisplayMath(
            QStringLiteral("^\\$\\$(.+?)\\$\\$$"));
        const auto displayMath = inlineDisplayMath.match(trimmed);
        if (displayMath.hasMatch()) {
            flushParagraph();
            appendMathBlock(displayMath.captured(1).trimmed());
            ++index;
            continue;
        }

        if (trimmed == QStringLiteral("\\[")) {
            flushParagraph();
            ++index;
            QStringList formulaLines;
            while (index < lines.size()
                   && lines.at(index).trimmed() != QStringLiteral("\\]")) {
                formulaLines.append(lines.at(index));
                ++index;
            }
            if (index < lines.size()) {
                ++index;
            }
            appendMathBlock(
                formulaLines.join(QLatin1Char('\n')).trimmed());
            continue;
        }

        static const QRegularExpression atxHeading(QStringLiteral(
            "^\\s{0,3}(#{1,6})\\s+(.*?)(?:\\s+#+)?\\s*$"));
        const auto headingMatch = atxHeading.match(line);
        if (headingMatch.hasMatch()) {
            flushParagraph();
            QVariantMap block;
            block.insert(QStringLiteral("type"), QStringLiteral("heading"));
            block.insert(QStringLiteral("headingIndex"), headingIndex++);
            block.insert(QStringLiteral("level"),
                         headingMatch.captured(1).size());
            block.insert(QStringLiteral("html"),
                         QmlMarkdownFormatter::inlineHtml(
                             headingMatch.captured(2).trimmed(),
                             options));
            blocks.append(block);
            ++index;
            continue;
        }

        if (index + 1 < lines.size()
            && !trimmed.startsWith(QLatin1Char('>'))
            && !trimmed.startsWith(QLatin1Char('|'))) {
            const QString underline = lines.at(index + 1).trimmed();
            if (QRegularExpression(QStringLiteral("^={3,}$"))
                    .match(underline).hasMatch()
                || QRegularExpression(QStringLiteral("^-{3,}$"))
                       .match(underline).hasMatch()) {
                flushParagraph();
                QVariantMap block;
                block.insert(QStringLiteral("type"),
                             QStringLiteral("heading"));
                block.insert(QStringLiteral("headingIndex"),
                             headingIndex++);
                block.insert(QStringLiteral("level"),
                             underline.startsWith(QLatin1Char('=')) ? 1 : 2);
                block.insert(QStringLiteral("html"),
                             QmlMarkdownFormatter::inlineHtml(
                                 trimmed, options));
                blocks.append(block);
                index += 2;
                continue;
            }
        }

        if (QRegularExpression(QStringLiteral("^\\s{0,3}>"))
                .match(line).hasMatch()) {
            flushParagraph();
            QStringList quote;
            while (index < lines.size()
                   && QRegularExpression(QStringLiteral("^\\s{0,3}>"))
                          .match(lines.at(index)).hasMatch()) {
                quote.append(quoteLine(lines.at(index)));
                ++index;
            }
            while (!quote.isEmpty() && quote.first().trimmed().isEmpty()) {
                quote.removeFirst();
            }
            while (!quote.isEmpty() && quote.last().trimmed().isEmpty()) {
                quote.removeLast();
            }
            if (!quote.isEmpty()) {
                static const QRegularExpression alertMarker(
                    QStringLiteral(
                        "^\\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\\]"
                        "\\s*(.*)$"),
                    QRegularExpression::CaseInsensitiveOption);
                const auto alert = alertMarker.match(quote.first().trimmed());
                if (alert.hasMatch()) {
                    const QString kind = alert.captured(1).toLower();
                    QStringList body;
                    if (!alert.captured(2).trimmed().isEmpty()) {
                        body.append(alert.captured(2));
                    }
                    body.append(quote.mid(1));
                    blocks.append(alertBlock(
                        kind, body.join(QLatin1Char('\n')), options));
                } else {
                    QVariantMap block;
                    block.insert(QStringLiteral("type"),
                                 QStringLiteral("quote"));
                    block.insert(QStringLiteral("html"),
                                 trimTrailingParagraphMargin(
                                     QmlMarkdownFormatter::inlineHtml(
                                         quote.join(QLatin1Char('\n')),
                                         options)));
                    blocks.append(block);
                }
            }
            continue;
        }

        if (trimmed.contains(QLatin1Char('|'))
            && index + 1 < lines.size()
            && isTableSeparator(lines.at(index + 1))) {
            flushParagraph();
            QStringList headerCells = splitTableRow(line);
            const QStringList separators =
                splitTableRow(lines.at(index + 1));
            while (headerCells.size() < separators.size()) {
                headerCells.append(QString());
            }

            QVariantList headers;
            QVariantList aligns;
            for (int column = 0; column < separators.size(); ++column) {
                headers.append(QmlMarkdownFormatter::inlineHtml(
                    headerCells.at(column), options));
                aligns.append(alignmentFor(separators.at(column)));
            }
            index += 2;

            QVariantList rows;
            int rowIndex = 0;
            while (index < lines.size()
                   && lines.at(index).trimmed().contains(QLatin1Char('|'))
                   && !lines.at(index).trimmed().isEmpty()) {
                QStringList cells = splitTableRow(lines.at(index));
                while (cells.size() < separators.size()) {
                    cells.append(QString());
                }
                while (cells.size() > separators.size()) {
                    cells.removeLast();
                }
                QVariantList cellHtml;
                for (const QString& cell : cells) {
                    cellHtml.append(
                        QmlMarkdownFormatter::inlineHtml(cell, options));
                }
                QVariantMap row;
                row.insert(QStringLiteral("cells"), cellHtml);
                row.insert(QStringLiteral("index"), rowIndex++);
                rows.append(row);
                ++index;
            }

            QVariantMap block;
            block.insert(QStringLiteral("type"), QStringLiteral("table"));
            block.insert(QStringLiteral("headers"), headers);
            block.insert(QStringLiteral("aligns"), aligns);
            block.insert(QStringLiteral("rows"), rows);
            block.insert(QStringLiteral("columns"), separators.size());
            blocks.append(block);
            continue;
        }

        static const QRegularExpression listItemPattern(QStringLiteral(
            "^(\\s*)([-+*]|\\d+[.)])\\s+(.*)$"));
        const auto firstItem = listItemPattern.match(line);
        if (firstItem.hasMatch()) {
            flushParagraph();
            QVariantList items;
            const QString firstMarker = firstItem.captured(2);
            const bool ordered = firstMarker.at(0).isDigit();

            while (index < lines.size()) {
                const QString itemLine = lines.at(index);
                const auto item = listItemPattern.match(itemLine);
                if (!item.hasMatch()) {
                    if (itemLine.trimmed().isEmpty()) {
                        break;
                    }
                    if (!itemLine.startsWith(QLatin1Char(' '))
                        && !itemLine.startsWith(QLatin1Char('\t'))) {
                        break;
                    }
                    if (!items.isEmpty()) {
                        QVariantMap previous = items.last().toMap();
                        previous.insert(
                            QStringLiteral("html"),
                            previous.value(QStringLiteral("html")).toString()
                                + QStringLiteral("<br>")
                                + QmlMarkdownFormatter::inlineHtml(
                                    itemLine.trimmed(), options));
                        items[items.size() - 1] = previous;
                    }
                    ++index;
                    continue;
                }

                QString content = item.captured(3);
                QString marker = item.captured(2);
                const int indent = item.captured(1).size();
                bool checked = false;
                bool task = false;
                static const QRegularExpression taskMarker(
                    QStringLiteral("^\\[([ xX])\\]\\s+(.*)$"));
                const auto taskMatch = taskMarker.match(content);
                if (taskMatch.hasMatch()) {
                    task = true;
                    checked = taskMatch.captured(1)
                        .compare(QStringLiteral(" ")) != 0;
                    marker = checked ? QStringLiteral("☑")
                                     : QStringLiteral("☐");
                    content = taskMatch.captured(2);
                } else {
                    marker = normalizeListMarker(marker);
                }

                QVariantMap itemData;
                itemData.insert(QStringLiteral("level"),
                                qMax(0, indent / 2));
                itemData.insert(QStringLiteral("marker"), marker);
                itemData.insert(QStringLiteral("checked"), checked);
                itemData.insert(QStringLiteral("task"), task);
                if (task) {
                    itemData.insert(QStringLiteral("taskIndex"),
                                    taskIndex++);
                }
                itemData.insert(QStringLiteral("html"),
                                QmlMarkdownFormatter::inlineHtml(
                                    content, options));
                items.append(itemData);
                ++index;
            }

            QVariantMap block;
            block.insert(QStringLiteral("type"), QStringLiteral("list"));
            block.insert(QStringLiteral("ordered"), ordered);
            block.insert(QStringLiteral("items"), items);
            blocks.append(block);
            continue;
        }

        if (isRule(line)) {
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
