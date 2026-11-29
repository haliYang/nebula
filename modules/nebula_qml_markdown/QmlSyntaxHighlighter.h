#pragma once

#include <QString>

/**
 * @brief QML RichText 使用的轻量代码高亮器。
 *
 * QML 方案不加载 highlight.js。这里用主题色和语言关键字生成可由
 * TextEdit.RichText 直接绘制的 HTML，同时保留空白、换行和选择能力。
 */
namespace QmlSyntaxHighlighter {

struct Palette {
    QString foreground;
    QString keyword;
    QString type;
    QString string;
    QString number;
    QString comment;
    QString function;
};

QString normalizeLanguage(const QString& language);
QString displayLanguage(const QString& language);
QString highlight(const QString& code, const QString& language,
                  const Palette& palette);

} // namespace QmlSyntaxHighlighter
