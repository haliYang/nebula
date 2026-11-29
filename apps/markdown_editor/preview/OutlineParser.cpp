#include "OutlineParser.h"

#include <QRegularExpression>
#include <QStringList>

namespace {
QString plainHeadingText(QString text)
{
    static const QRegularExpression link(
        QStringLiteral("!?\\[([^\\]]*)\\]\\([^\\)]*\\)"));
    static const QRegularExpression decoration(
        QStringLiteral("(\\*\\*|__|~~|`)"));
    text.replace(link, QStringLiteral("\\1"));
    text.remove(decoration);
    text.replace(QLatin1Char('*'), QString());
    text.replace(QLatin1Char('_'), QString());
    return text.simplified();
}
} // namespace

QVector<MarkdownOutline::Entry> MarkdownOutline::parse(
    const QString& markdown, const QString& unnamedHeading)
{
    const QStringList lines =
        markdown.split(QLatin1Char('\n'));
    const QRegularExpression headingPattern(
        QStringLiteral("^\\s{0,3}(#{1,6})\\s+(.+?)\\s*#*\\s*$"));
    const QRegularExpression setextPattern(
        QStringLiteral("^\\s{0,3}(=+|-+)\\s*$"));

    QVector<Entry> entries;
    bool insideFence = false;
    QChar fenceCharacter;
    for (int lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
        const QString line = lines.at(lineIndex);
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("```"))
            || trimmed.startsWith(QStringLiteral("~~~"))) {
            const QChar marker = trimmed.at(0);
            if (!insideFence) {
                insideFence = true;
                fenceCharacter = marker;
            } else if (marker == fenceCharacter) {
                insideFence = false;
            }
            continue;
        }
        if (insideFence) {
            continue;
        }

        Entry entry;
        entry.line = lineIndex;
        entry.index = entries.size();
        const QRegularExpressionMatch match =
            headingPattern.match(line);
        if (match.hasMatch()) {
            entry.level = match.captured(1).size();
            entry.text = plainHeadingText(match.captured(2));
        } else if (lineIndex + 1 < lines.size()
                   && !trimmed.isEmpty()) {
            const QRegularExpressionMatch setext =
                setextPattern.match(lines.at(lineIndex + 1));
            if (setext.hasMatch()) {
                entry.level =
                    setext.captured(1).startsWith(QLatin1Char('='))
                    ? 1 : 2;
                entry.text = plainHeadingText(trimmed);
            }
        }
        if (entry.text.isEmpty()) {
            if (match.hasMatch()) {
                entry.text = unnamedHeading;
            } else {
                continue;
            }
        }
        entries.append(entry);
    }
    return entries;
}
