#pragma once

#include <QString>
#include <QVector>

namespace MarkdownOutline {

struct Entry {
    int line = 0;
    int level = 1;
    int index = 0;
    QString text;

    bool operator==(const Entry& other) const
    {
        return line == other.line
            && level == other.level
            && index == other.index
            && text == other.text;
    }
};

QVector<Entry> parse(
    const QString& markdown, const QString& unnamedHeading);

} // namespace MarkdownOutline
