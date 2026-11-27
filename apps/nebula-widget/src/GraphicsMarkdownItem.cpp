#include "GraphicsMarkdownItem.h"

#include "nebula/markdown/MarkdownRenderer.h"
#include "nebula/theme/widget/DesignThemeManager.h"

#include <QAbstractTextDocumentLayout>
#include <QDesktopServices>
#include <QFontDatabase>
#include <QGraphicsTextItem>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionGraphicsItem>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QUrl>
#include <QtMath>

namespace {
QString themeColor(const QString& name, const QColor& fallback)
{
    return DesignThemeManager::instance()->color(name, fallback)
        .name(QColor::HexArgb);
}

QString themeText(const QString& path, const QString& fallback)
{
    return DesignThemeManager::instance()->stringValue(path, fallback);
}

bool isMonospaceFamily(const QString& family)
{
    // Qt 5 对内联 code 的字体解析不总是设置 fixedPitch，需要按字体族兜底识别。
    const QString normalized = family.toLower();
    return normalized.contains(QStringLiteral("mono"))
        || normalized.contains(QStringLiteral("courier"))
        || normalized.contains(QStringLiteral("consolas"))
        || normalized.contains(QStringLiteral("cascadia"))
        || normalized.contains(QStringLiteral("menlo"))
        || normalized.contains(QStringLiteral("source code"))
        || normalized.contains(QStringLiteral("jetbrains"))
        || normalized == QStringLiteral("helvetica");
}

bool isCodeFormat(const QTextCharFormat& format)
{
    return format.fontFixedPitch()
        || isMonospaceFamily(format.fontFamily())
        || isMonospaceFamily(format.font().family());
}

/**
 * @brief QTextBrowser 的 QGraphics 等价物，仅保留选择和链接，不绘制焦点框。
 */
class SafeMarkdownTextItem : public QGraphicsTextItem
{
public:
    using QGraphicsTextItem::QGraphicsTextItem;

protected:
    void paint(QPainter* painter,
               const QStyleOptionGraphicsItem* option,
               QWidget* widget) override
    {
        if (!option) {
            QGraphicsTextItem::paint(painter, option, widget);
            return;
        }
        QStyleOptionGraphicsItem cleanOption(*option);
        cleanOption.state &= ~QStyle::State_HasFocus;
        QGraphicsTextItem::paint(painter, &cleanOption, widget);
    }
};
}

GraphicsMarkdownItem::GraphicsMarkdownItem(QGraphicsItem* parent)
    : MarkdownDisplayItem(parent)
    , m_textItem(new SafeMarkdownTextItem(this))
{
    m_textItem->setTextInteractionFlags(
        Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    m_textItem->setOpenExternalLinks(false);
    m_textItem->document()->setDocumentMargin(1);
    m_textItem->document()->setDefaultFont(
        QFont(themeText(QStringLiteral("typography.familySans"),
                        QStringLiteral("Microsoft YaHei UI"))));
    connect(m_textItem, &QGraphicsTextItem::linkActivated, this,
        [](const QString& link) {
            const QUrl url(link);
            if (url.scheme() == QStringLiteral("http")
                || url.scheme() == QStringLiteral("https")) {
                QDesktopServices::openUrl(url);
            }
        });
    connect(DesignThemeManager::instance(),
        &DesignThemeManager::themeChanged,
        this, [this](const QString&) { applyTheme(); });
}

QRectF GraphicsMarkdownItem::boundingRect() const
{
    return QRectF(0, 0, m_width, m_height);
}

void GraphicsMarkdownItem::paint(
    QPainter* painter,
    const QStyleOptionGraphicsItem* option,
    QWidget* widget)
{
    Q_UNUSED(option)
    Q_UNUSED(widget)
    if (m_codeBackgroundRects.isEmpty()) {
        return;
    }

    // QTextDocument 会按文本行绘制块背景，行高产生的间隙会露出主画布。
    // 在子文本 item 之前铺一层连续代码底色，保证代码区域视觉上是一块完整表面。
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(DesignThemeManager::instance()->color(
        QStringLiteral("appCodeSurface"),
        QColor(QStringLiteral("#F5F5F3"))));
    for (const QRectF& rect : m_codeBackgroundRects) {
        painter->drawRoundedRect(rect, 8, 8);
    }
}

void GraphicsMarkdownItem::setMarkdown(
    const QString& markdown, qreal width, bool muted)
{
    m_markdown = markdown;
    m_muted = muted;
    const qreal nextWidth = qMax<qreal>(80, width);
    if (!qFuzzyCompare(m_width, nextWidth)) {
        prepareGeometryChange();
        m_width = nextWidth;
    }
    applyTheme();
}

qreal GraphicsMarkdownItem::contentHeight() const
{
    return m_height;
}

QString GraphicsMarkdownItem::plainText() const
{
    return m_textItem->toPlainText();
}

void GraphicsMarkdownItem::applyTheme()
{
    if (!m_textItem) {
        return;
    }

    DesignThemeManager* theme = DesignThemeManager::instance();
    const QString text = themeColor(
        m_muted ? QStringLiteral("appTextMuted") : QStringLiteral("appText"),
        QColor(QStringLiteral("#E8EDF5")));
    const QString title = themeColor(
        QStringLiteral("appText"), QColor(QStringLiteral("#F7F9FC")));
    const QString accent = themeColor(
        QStringLiteral("appAccent"), QColor(QStringLiteral("#8AB4FF")));
    const QString codeBackground = themeColor(
        QStringLiteral("appCodeSurface"), QColor(QStringLiteral("#0B0F14")));
    const QString codeText = themeColor(
        QStringLiteral("appCodeText"), QColor(QStringLiteral("#D8E1EF")));
    const QString muted = themeColor(
        QStringLiteral("appTextMuted"), QColor(QStringLiteral("#AEB8C8")));
    const QString border = themeColor(
        QStringLiteral("appBorderStrong"), QColor(QStringLiteral("#3C4655")));
    const QString family = themeText(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
    const QString monospace = themeText(
        QStringLiteral("typography.familyMono"),
        QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
    const QString bodySize = themeText(
        QStringLiteral("typography.sizeBody"), QStringLiteral("10pt"));
    const QString codeSize = themeText(
        QStringLiteral("typography.sizeCode"), QStringLiteral("10pt"));
    const QString titleSize = themeText(
        QStringLiteral("typography.sizeTitle"), QStringLiteral("14pt"));
    const QString emptyTitleSize = themeText(
        QStringLiteral("typography.sizeEmptyTitle"), QStringLiteral("21pt"));

    QTextDocument* document = m_textItem->document();
    document->setDefaultFont(QFont(family));
    QString markdownCss = QStringLiteral(
        "body { color: @TEXT@; font-size: @BODY_SIZE@; line-height: 1.55;"
        " font-family: '@FAMILY@'; }"
        "p { margin: 3px 0 9px 0; }"
        "h1, h2, h3 { color: @TITLE@; margin-top: 16px; margin-bottom: 8px;"
        " font-family: '@FAMILY@'; }"
        "h1 { font-size: @EMPTY_TITLE_SIZE@; }"
        " h2 { font-size: @TITLE_SIZE@; } h3 { font-size: @BODY_SIZE@; }"
        "pre { background-color: @CODE_BG@; color: @CODE_TEXT@; padding: 12px;"
        " margin: 9px 0; font-family: '@MONO@'; font-size: @CODE_SIZE@;"
        " line-height: 1.55; }"
        "code { background-color: @CODE_BG@; color: @CODE_TEXT@;"
        " font-family: '@MONO@'; font-size: @CODE_SIZE@; }"
        "a { color: @ACCENT@; text-decoration: none; }"
        "blockquote { color: @MUTED@; border-left: 3px solid @BORDER@;"
        " margin-left: 0; padding-left: 12px; }"
        "table { border-collapse: collapse; margin: 10px 0; }"
        "th, td { border: 1px solid @BORDER@; padding: 6px 9px; }"
        "th { color: @TITLE@; background-color: @CODE_BG@; font-weight: 600; }"
        "del { color: @MUTED@; }"
        "li { margin: 4px 0; }"
        "hr { color: @BORDER@; }");
    markdownCss.replace(QStringLiteral("@TEXT@"), text);
    markdownCss.replace(QStringLiteral("@BODY_SIZE@"), bodySize);
    markdownCss.replace(QStringLiteral("@FAMILY@"), family);
    markdownCss.replace(QStringLiteral("@TITLE@"), title);
    markdownCss.replace(QStringLiteral("@EMPTY_TITLE_SIZE@"), emptyTitleSize);
    markdownCss.replace(QStringLiteral("@TITLE_SIZE@"), titleSize);
    markdownCss.replace(QStringLiteral("@CODE_BG@"), codeBackground);
    markdownCss.replace(QStringLiteral("@CODE_TEXT@"), codeText);
    markdownCss.replace(QStringLiteral("@MONO@"), monospace);
    markdownCss.replace(QStringLiteral("@CODE_SIZE@"), codeSize);
    markdownCss.replace(QStringLiteral("@ACCENT@"), accent);
    markdownCss.replace(QStringLiteral("@MUTED@"), muted);
    markdownCss.replace(QStringLiteral("@BORDER@"), border);
    document->setDefaultStyleSheet(markdownCss);

    m_textItem->setDefaultTextColor(theme->color(
        m_muted ? QStringLiteral("appTextMuted") : QStringLiteral("appText")));
    m_textItem->setTextWidth(m_width);

    // QtMarkdown 保留原来的 QTextDocument::setMarkdown 行为；Md4c 先转成
    // HTML 再交给 QTextDocument。两者共享外部主题与链接策略。
    if (MarkdownRenderer::activeBackend()
        == MarkdownRenderer::Backend::QtMarkdown) {
        MarkdownRenderer::renderQtMarkdown(document, m_markdown);
    } else {
        document->setHtml(MarkdownRenderer::toHtml(m_markdown));
    }

    styleCodeBlocks(document);
    const qreal newHeight = qCeil(document->size().height());
    if (!qFuzzyCompare(newHeight, m_height)) {
        prepareGeometryChange();
        m_height = qMax<qreal>(0, newHeight);
        emit contentHeightChanged();
    }
    m_textItem->setPos(0, 0);
    m_textItem->show();
}

void GraphicsMarkdownItem::styleCodeBlocks(QTextDocument* document)
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    QFont fixedFont =
        QFontDatabase::systemFont(QFontDatabase::FixedFont);
    fixedFont.setFamily(themeText(
        QStringLiteral("typography.familyMono"), fixedFont.family()));
    QString codeSize = themeText(
        QStringLiteral("typography.sizeCode"), QStringLiteral("10pt"));
    codeSize.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool codeSizeOk = false;
    const qreal codePointSize = codeSize.trimmed().toDouble(&codeSizeOk);
    if (codeSizeOk && codePointSize > 0) {
        fixedFont.setPointSizeF(codePointSize);
    }
    const QColor codeBackground = theme->color(
        QStringLiteral("appCodeSurface"), QColor(QStringLiteral("#0B0F14")));
    const QColor codeText = theme->color(
        QStringLiteral("appCodeText"), QColor(QStringLiteral("#D8E1EF")));

    // 先扫描每个 block 是否全部由代码字体组成，再统一应用字符和 block
    // 背景，避免普通段落中的 inline code 导致整段被涂色。
    QVector<QTextBlock> blocks;
    QVector<bool> codeBlocks;
    QVector<bool> visibleBlocks;
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        blocks.append(block);
        bool visible = false;
        bool onlyCode = true;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid() || fragment.text().trimmed().isEmpty()) {
                continue;
            }
            visible = true;
            if (!isCodeFormat(fragment.charFormat())) {
                onlyCode = false;
            }
        }
        visibleBlocks.append(visible);
        codeBlocks.append(visible && onlyCode);
    }
    for (int index = 0; index < blocks.size(); ++index) {
        if (visibleBlocks[index]) {
            continue;
        }
        const bool previousCode = index > 0 && codeBlocks[index - 1];
        const bool nextCode =
            index + 1 < codeBlocks.size() && codeBlocks[index + 1];
        if (previousCode || nextCode) {
            codeBlocks[index] = true;
        }
    }

    // 将相邻代码 block 合并为连续背景区域；WebEngine 以外的所有文本后端
    // 都复用这份几何，从而不会在不同 DPI 下出现一行灰、一行白的断层。
    m_codeBackgroundRects.clear();
    int groupStart = -1;
    const QAbstractTextDocumentLayout* layout = document->documentLayout();
    auto appendGroup = [this, layout, &blocks, &codeBlocks, &groupStart](
                           int endIndex) {
        if (groupStart < 0 || !layout) {
            return;
        }
        const QRectF first = layout->blockBoundingRect(blocks.at(groupStart));
        const QRectF last = layout->blockBoundingRect(blocks.at(endIndex));
        m_codeBackgroundRects.append(QRectF(
            0, qMax<qreal>(0, first.top() - 2), m_width,
            qMax<qreal>(8, last.bottom() - first.top() + 4)));
        groupStart = -1;
    };
    for (int index = 0; index < codeBlocks.size(); ++index) {
        if (codeBlocks.at(index)) {
            if (groupStart < 0) {
                groupStart = index;
            }
        } else {
            appendGroup(index - 1);
        }
    }
    appendGroup(codeBlocks.size() - 1);

    QTextCursor cursor(document);
    for (int index = 0; index < blocks.size(); ++index) {
        const QTextBlock block = blocks[index];
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid() || !isCodeFormat(fragment.charFormat())) {
                continue;
            }
            QTextCursor fragmentCursor(document);
            fragmentCursor.setPosition(fragment.position());
            fragmentCursor.setPosition(
                fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
            QTextCharFormat format;
            format.setFontFamily(fixedFont.family());
            format.setFontFixedPitch(true);
            if (codeSizeOk && codePointSize > 0) {
                format.setFontPointSize(codePointSize);
            }
            format.setForeground(codeText);
            format.setBackground(codeBackground);
            fragmentCursor.mergeCharFormat(format);
        }
        if (!codeBlocks[index]) {
            continue;
        }
        QTextBlockFormat blockFormat = block.blockFormat();
        blockFormat.setBackground(codeBackground);
        blockFormat.setLeftMargin(12);
        blockFormat.setRightMargin(12);
        const bool previousCode = index > 0 && codeBlocks[index - 1];
        const bool nextCode =
            index + 1 < codeBlocks.size() && codeBlocks[index + 1];
        blockFormat.setTopMargin(previousCode ? 0 : 7);
        blockFormat.setBottomMargin(nextCode ? 0 : 7);
        cursor.setPosition(block.position());
        cursor.setBlockFormat(blockFormat);
    }
}



