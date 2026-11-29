#include "QmlSyntaxHighlighter.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

namespace {
enum class TokenKind {
    Plain,
    Comment,
    String,
    Number,
    Keyword,
    Type,
    Function,
    Macro,
    Tag,
    Attribute
};

struct LanguageProfile {
    QStringList lineComments;
    QSet<QString> keywords;
    QSet<QString> types;
    bool hashIsComment = false;
    bool sqlComments = false;
    bool markup = false;
};

QSet<QString> wordsSet(const QStringList& values)
{
    QSet<QString> result;
    for (const QString& value : values) {
        result.insert(value);
    }
    return result;
}

QStringList splitWords(const QString& value)
{
    return value.split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

const LanguageProfile& profileFor(const QString& language)
{
    static const LanguageProfile cFamily = [] {
        LanguageProfile profile;
        profile.lineComments = QStringList{QStringLiteral("//")};
        profile.keywords = wordsSet(splitWords(QStringLiteral(
            "alignas alignof asm auto break case catch class const constexpr "
            "continue default delete do else enum explicit export extern "
            "false final for friend goto if import inline interface module "
            "namespace new noexcept nullptr operator override private "
            "protected public readonly register requires return sealed signal "
            "slot static struct switch template this throw true try typedef "
            "typeid typename union using virtual volatile while with yield "
            "async await def elif except finally from global lambda nonlocal "
            "pass raise del assert and or not is in let mut pub crate fn impl "
            "trait where match loop ref move unsafe dyn self super use as "
            "package func defer go chan select range var type map interface "
            "extends implements instanceof abstract synchronized native "
            "transient throws property required component pragma "
            "pragmaComponentBehavior")));
        profile.types = wordsSet(splitWords(QStringLiteral(
            "bool byte char double float int long short signed unsigned void "
            "wchar_t string QString QByteArray QObject QVariant QVector "
            "QList QMap QHash size_t auto number boolean any unknown never "
            "str u8 u16 u32 u64 i8 i16 i32 i64 f32 f64 usize isize String "
            "Vec Option Result Box Rc Arc")));
        return profile;
    }();
    static const LanguageProfile python = [] {
        LanguageProfile profile;
        profile.lineComments = QStringList{QStringLiteral("#")};
        profile.hashIsComment = true;
        profile.keywords = wordsSet(splitWords(QStringLiteral(
            "and as assert async await break class continue def del elif else "
            "except False finally for from global if import in is lambda None "
            "nonlocal not or pass raise return True try while with yield match "
            "case self cls")));
        profile.types = wordsSet(splitWords(QStringLiteral(
            "bool bytes dict float frozenset int list object set str tuple "
            "type complex range Exception ValueError TypeError")));
        return profile;
    }();
    static const LanguageProfile shell = [] {
        LanguageProfile profile;
        profile.lineComments = QStringList{QStringLiteral("#")};
        profile.hashIsComment = true;
        profile.keywords = wordsSet(splitWords(QStringLiteral(
            "if then else elif fi for while do done case esac function in "
            "select until time coproc return exit export local readonly "
            "declare typeset unset shift source alias echo cd pwd test")));
        profile.types = wordsSet(splitWords(QStringLiteral(
            "true false")));
        return profile;
    }();
    static const LanguageProfile sql = [] {
        LanguageProfile profile;
        profile.sqlComments = true;
        profile.keywords = wordsSet(splitWords(QStringLiteral(
            "add all alter and any as asc begin between by case check column "
            "commit constraint create cross database default delete desc "
            "distinct drop else end escape exists foreign from full group "
            "having if in index inner insert into is join key left like limit "
            "not null offset on or order outer primary references right rollback "
            "row select set table then top transaction union unique update "
            "values view when where with")));
        profile.types = wordsSet(splitWords(QStringLiteral(
            "bigint binary bit boolean char date datetime decimal double float "
            "integer interval json numeric real smallint text time timestamp "
            "varchar")));
        return profile;
    }();
    static const LanguageProfile json = [] {
        LanguageProfile profile;
        profile.keywords = wordsSet(
            {QStringLiteral("true"), QStringLiteral("false"),
             QStringLiteral("null")});
        return profile;
    }();
    static const LanguageProfile css = [] {
        LanguageProfile profile;
        profile.keywords = wordsSet(splitWords(QStringLiteral(
            "important inherit initial unset none auto flex grid block inline "
            "relative absolute fixed sticky solid dashed hidden visible")));
        return profile;
    }();
    static const LanguageProfile markup = [] {
        LanguageProfile profile;
        profile.markup = true;
        profile.keywords = wordsSet(splitWords(QStringLiteral(
            "doctype html head body script style template slot div span "
            "ApplicationWindow Item Rectangle Text TextEdit TextArea Image "
            "MouseArea Column Row Grid Layout Repeater ListView Loader "
            "Component Connections Timer Behavior PropertyChanges State "
            "Transition NumberAnimation ColorAnimation SequentialAnimation "
            "ShaderEffect Gradient Button Label TextField ScrollView")));
        return profile;
    }();
    static const LanguageProfile cmake = [] {
        LanguageProfile profile;
        profile.lineComments = QStringList{QStringLiteral("#")};
        profile.hashIsComment = true;
        profile.keywords = wordsSet(splitWords(QStringLiteral(
            "if else elseif endif foreach endforeach function endfunction "
            "macro endmacro set unset list string file option add_library "
            "add_executable target_link_libraries target_include_directories "
            "target_compile_definitions target_compile_options install "
            "find_package project cmake_minimum_required include return")));
        return profile;
    }();
    static const LanguageProfile plain;

    if (language == QStringLiteral("python")
        || language == QStringLiteral("py")) {
        return python;
    }
    if (language == QStringLiteral("bash")
        || language == QStringLiteral("sh")
        || language == QStringLiteral("shell")
        || language == QStringLiteral("zsh")
        || language == QStringLiteral("powershell")
        || language == QStringLiteral("ps1")
        || language == QStringLiteral("bat")
        || language == QStringLiteral("cmd")) {
        return shell;
    }
    if (language == QStringLiteral("sql")) {
        return sql;
    }
    if (language == QStringLiteral("json")
        || language == QStringLiteral("jsonc")) {
        return json;
    }
    if (language == QStringLiteral("css")
        || language == QStringLiteral("scss")
        || language == QStringLiteral("less")) {
        return css;
    }
    if (language == QStringLiteral("html")
        || language == QStringLiteral("xml")
        || language == QStringLiteral("svg")
        || language == QStringLiteral("xhtml")
        || language == QStringLiteral("qml")) {
        return markup;
    }
    if (language == QStringLiteral("cmake")) {
        return cmake;
    }
    if (language.isEmpty() || language == QStringLiteral("text")
        || language == QStringLiteral("plaintext")
        || language == QStringLiteral("txt")) {
        return plain;
    }
    return cFamily;
}

QString escapedText(const QString& value)
{
    QString escaped = value.toHtmlEscaped();
    escaped.replace(QLatin1Char('\t'), QStringLiteral("&nbsp;&nbsp;&nbsp;&nbsp;"));
    escaped.replace(QLatin1Char(' '), QStringLiteral("&nbsp;"));
    return escaped;
}

QString coloredText(const QString& value, const QString& color,
                    bool italic = false, bool bold = false)
{
    QString style = QStringLiteral("color:%1;").arg(color);
    if (italic) {
        style += QStringLiteral("font-style:italic;");
    }
    if (bold) {
        style += QStringLiteral("font-weight:700;");
    }
    return QStringLiteral("<span style=\"%1\">%2</span>")
        .arg(style, escapedText(value));
}

TokenKind classifyWord(const QString& word,
                       const LanguageProfile& profile,
                       const QString& language)
{
    if (profile.keywords.contains(word)) {
        return profile.markup ? TokenKind::Tag : TokenKind::Keyword;
    }
    if (profile.types.contains(word)) {
        return TokenKind::Type;
    }
    if (profile.markup) {
        return TokenKind::Plain;
    }
    if ((language == QStringLiteral("cmake")
         && word.startsWith(QStringLiteral("qt_")))
        || profile.types.contains(word)
        || word.startsWith(QStringLiteral("Q"))) {
        return TokenKind::Type;
    }
    return TokenKind::Plain;
}

QString colorFor(TokenKind kind, const QmlSyntaxHighlighter::Palette& palette)
{
    switch (kind) {
    case TokenKind::Comment:
        return palette.comment;
    case TokenKind::String:
        return palette.string;
    case TokenKind::Number:
        return palette.number;
    case TokenKind::Keyword:
    case TokenKind::Macro:
    case TokenKind::Tag:
        return palette.keyword;
    case TokenKind::Type:
        return palette.type;
    case TokenKind::Function:
        return palette.function;
    case TokenKind::Attribute:
        return palette.type;
    case TokenKind::Plain:
    default:
        return palette.foreground;
    }
}

QString highlightedLine(const QString& rawLine, const QString& language,
                        const LanguageProfile& profile,
                        const QmlSyntaxHighlighter::Palette& palette,
                        bool& inBlockComment)
{
    QString html;
    int cursor = 0;
    while (cursor < rawLine.size()) {
        if (inBlockComment) {
            const int end = rawLine.indexOf(QStringLiteral("*/"), cursor);
            if (end < 0) {
                html += coloredText(rawLine.mid(cursor),
                                    palette.comment, true);
                return html;
            }
            html += coloredText(rawLine.mid(cursor, end + 2 - cursor),
                                palette.comment, true);
            cursor = end + 2;
            inBlockComment = false;
            continue;
        }

        if (rawLine.mid(cursor).startsWith(QStringLiteral("/*"))) {
            const int end = rawLine.indexOf(QStringLiteral("*/"), cursor + 2);
            if (end < 0) {
                html += coloredText(rawLine.mid(cursor),
                                    palette.comment, true);
                inBlockComment = true;
                return html;
            }
            html += coloredText(rawLine.mid(cursor, end + 2 - cursor),
                                palette.comment, true);
            cursor = end + 2;
            continue;
        }

        if (rawLine.mid(cursor).startsWith(QStringLiteral("<!--"))) {
            const int end = rawLine.indexOf(QStringLiteral("-->"), cursor + 4);
            if (end < 0) {
                html += coloredText(rawLine.mid(cursor),
                                    palette.comment, true);
                inBlockComment = true;
                return html;
            }
            html += coloredText(rawLine.mid(cursor, end + 3 - cursor),
                                palette.comment, true);
            cursor = end + 3;
            continue;
        }

        bool matchedComment = false;
        for (const QString& marker : profile.lineComments) {
            if (rawLine.mid(cursor).startsWith(marker)) {
                html += coloredText(rawLine.mid(cursor),
                                    palette.comment, true);
                return html;
            }
        }
        if (profile.sqlComments
            && rawLine.mid(cursor).startsWith(QStringLiteral("--"))) {
            matchedComment = true;
        }
        if (matchedComment) {
            html += coloredText(rawLine.mid(cursor),
                                palette.comment, true);
            return html;
        }

        const QChar current = rawLine.at(cursor);
        if (current == QLatin1Char('"') || current == QLatin1Char('\'')
            || current == QLatin1Char('`')) {
            const QChar quote = current;
            int end = cursor + 1;
            bool escaped = false;
            while (end < rawLine.size()) {
                const QChar value = rawLine.at(end);
                if (escaped) {
                    escaped = false;
                } else if (value == QLatin1Char('\\')) {
                    escaped = true;
                } else if (value == quote) {
                    ++end;
                    break;
                }
                ++end;
            }
            html += coloredText(rawLine.mid(cursor, end - cursor),
                                palette.string);
            cursor = end;
            continue;
        }

        if (current.isDigit()) {
            static const QRegularExpression number(
                QStringLiteral("^(?:0[xX][0-9A-Fa-f]+|"
                               "(?:\\d+(?:\\.\\d*)?|\\.\\d+)"
                               "(?:[eE][+-]?\\d+)?)"));
            const auto match = number.match(rawLine.mid(cursor));
            if (match.hasMatch()) {
                html += coloredText(match.captured(), palette.number);
                cursor += match.capturedLength();
                continue;
            }
        }

        if (current.isLetter() || current == QLatin1Char('_')
            || current == QLatin1Char('$')) {
            int end = cursor + 1;
            while (end < rawLine.size()
                   && (rawLine.at(end).isLetterOrNumber()
                       || rawLine.at(end) == QLatin1Char('_')
                       || rawLine.at(end) == QLatin1Char('-'))) {
                ++end;
            }
            const QString word = rawLine.mid(cursor, end - cursor);
            TokenKind kind = classifyWord(word, profile, language);
            if (end < rawLine.size()
                && rawLine.at(end) == QLatin1Char('(')) {
                kind = TokenKind::Function;
            }
            html += coloredText(word, colorFor(kind, palette),
                kind == TokenKind::Attribute,
                kind == TokenKind::Tag || kind == TokenKind::Function);
            cursor = end;
            continue;
        }

        if (current == QLatin1Char('<') && profile.markup) {
            static const QRegularExpression tag(
                QStringLiteral("^</?\\s*([A-Za-z][A-Za-z0-9:_-]*)"));
            const auto match = tag.match(rawLine.mid(cursor));
            if (match.hasMatch()) {
                const int prefixLength = match.capturedLength()
                    - match.captured(1).size();
                html += escapedText(
                    rawLine.mid(cursor, prefixLength));
                html += coloredText(match.captured(1), palette.keyword,
                                    false, true);
                cursor += match.capturedLength();
                continue;
            }
        }

        if (current == QLatin1Char('@') && language == QStringLiteral("python")) {
            int end = cursor + 1;
            while (end < rawLine.size()
                   && (rawLine.at(end).isLetterOrNumber()
                       || rawLine.at(end) == QLatin1Char('_')
                       || rawLine.at(end) == QLatin1Char('.'))) {
                ++end;
            }
            html += coloredText(rawLine.mid(cursor, end - cursor),
                                palette.function);
            cursor = end;
            continue;
        }

        if (current == QLatin1Char('#')) {
            if (profile.hashIsComment) {
                html += coloredText(rawLine.mid(cursor),
                                    palette.comment, true);
                return html;
            }
            int end = cursor + 1;
            while (end < rawLine.size()
                   && (rawLine.at(end).isLetterOrNumber()
                       || rawLine.at(end) == QLatin1Char('_'))) {
                ++end;
            }
            html += coloredText(rawLine.mid(cursor, end - cursor),
                                palette.keyword);
            cursor = end;
            continue;
        }

        html += escapedText(rawLine.mid(cursor, 1));
        ++cursor;
    }
    return html;
}
}

namespace QmlSyntaxHighlighter {

QString normalizeLanguage(const QString& language)
{
    QString value = language.trimmed().toLower();
    value.remove(QRegularExpression(QStringLiteral("[{}].*$")));
    const int separator = value.indexOf(QRegularExpression(
        QStringLiteral("[\\s,]")));
    if (separator >= 0) {
        value = value.left(separator);
    }
    static const QHash<QString, QString> aliases = {
        {QStringLiteral("c++"), QStringLiteral("cpp")},
        {QStringLiteral("cxx"), QStringLiteral("cpp")},
        {QStringLiteral("hpp"), QStringLiteral("cpp")},
        {QStringLiteral("cc"), QStringLiteral("cpp")},
        {QStringLiteral("js"), QStringLiteral("javascript")},
        {QStringLiteral("jsx"), QStringLiteral("javascript")},
        {QStringLiteral("ts"), QStringLiteral("typescript")},
        {QStringLiteral("tsx"), QStringLiteral("typescript")},
        {QStringLiteral("cs"), QStringLiteral("csharp")},
        {QStringLiteral("rs"), QStringLiteral("rust")},
        {QStringLiteral("py"), QStringLiteral("python")},
        {QStringLiteral("sh"), QStringLiteral("bash")},
        {QStringLiteral("zsh"), QStringLiteral("bash")},
        {QStringLiteral("ps1"), QStringLiteral("powershell")},
        {QStringLiteral("yml"), QStringLiteral("yaml")},
        {QStringLiteral("htm"), QStringLiteral("html")},
        {QStringLiteral("shellscript"), QStringLiteral("bash")}
    };
    return aliases.value(value, value);
}

QString displayLanguage(const QString& language)
{
    const QString normalized = normalizeLanguage(language);
    if (normalized.isEmpty()) {
        return QStringLiteral("code");
    }
    static const QHash<QString, QString> labels = {
        {QStringLiteral("cpp"), QStringLiteral("C++")},
        {QStringLiteral("javascript"), QStringLiteral("JavaScript")},
        {QStringLiteral("typescript"), QStringLiteral("TypeScript")},
        {QStringLiteral("csharp"), QStringLiteral("C#")},
        {QStringLiteral("qml"), QStringLiteral("QML")},
        {QStringLiteral("powershell"), QStringLiteral("PowerShell")}
    };
    return labels.value(normalized, normalized.toUpper());
}

QString highlight(const QString& code, const QString& language,
                  const Palette& palette)
{
    const QString normalized = normalizeLanguage(language);
    const LanguageProfile& profile = profileFor(normalized);
    QStringList highlightedLines;
    const QStringList lines = code.split(QLatin1Char('\n'));
    highlightedLines.reserve(lines.size());
    bool inBlockComment = false;
    for (const QString& line : lines) {
        highlightedLines.append(highlightedLine(
            line, normalized, profile, palette, inBlockComment));
    }
    return highlightedLines.join(QStringLiteral("<br>"));
}

} // namespace QmlSyntaxHighlighter
