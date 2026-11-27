#include "GraphicsMessageItem.h"

#include "nebula/markdown/MarkdownRenderer.h"
#include "nebula/markdown/MarkdownGraphicsRuntime.h"
#include "nebula/theme/widget/DesignThemeManager.h"
#include "GraphicsMarkdownItem.h"
#include "MarkdownDisplayItem.h"
#include "PluginWebEngineMarkdownItem.h"

#include <QApplication>
#include <QClipboard>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionGraphicsItem>
#include <QTimer>
#include <QtMath>

namespace {
// 统一留白以保持所有消息卡在主题、流式增长和折叠状态下视觉一致。
constexpr qreal kHorizontalPadding = 18;
constexpr qreal kTopPadding = 10;
constexpr qreal kBottomPadding = 12;
constexpr qreal kHeaderHeight = 25;
constexpr qreal kContentGap = 6;
constexpr qreal kReasoningToggleHeight = 27;

MarkdownDisplayItem* createMarkdownDisplay(QGraphicsItem* parent)
{
    if (MarkdownRenderer::activeBackend()
        == MarkdownRenderer::Backend::WebEngine) {
        if (MarkdownGraphicsRuntime::instance()->usesPlugin()) {
            return new PluginWebEngineMarkdownItem(parent);
        }
    }
    return new GraphicsMarkdownItem(parent);
}
}

GraphicsMessageItem::GraphicsMessageItem(
    ChatRole role, QGraphicsItem* parent)
    : QGraphicsObject(parent)
    , m_role(role)
    , m_contentItem(createMarkdownDisplay(this))
    , m_reasoningItem(createMarkdownDisplay(this))
    , m_relayoutTimer(new QTimer(this))
    , m_copyFeedbackTimer(new QTimer(this))
{
    setFlag(ItemSendsGeometryChanges, true);
    setAcceptHoverEvents(true);
    setCursor(Qt::ArrowCursor);
    m_contentItem->setVisible(false);
    m_reasoningItem->setVisible(false);
    connect(m_contentItem, &MarkdownDisplayItem::contentHeightChanged,
        this, &GraphicsMessageItem::scheduleRelayout);
    connect(m_reasoningItem, &MarkdownDisplayItem::contentHeightChanged,
        this, &GraphicsMessageItem::scheduleRelayout);

    // SSE 中一个 token 也可能触发一次信号。把文档重解析限制在约
    // 20 FPS，既保证视觉上连续增长，又避免长回答造成 O(n²) 解析风暴。
    m_relayoutTimer->setSingleShot(true);
    m_relayoutTimer->setInterval(50);
    connect(m_relayoutTimer, &QTimer::timeout, this, [this]() {
        layoutAt(m_width);
    });

    m_copyFeedbackTimer->setSingleShot(true);
    m_copyFeedbackTimer->setInterval(1200);
    connect(m_copyFeedbackTimer, &QTimer::timeout, this, [this]() {
        m_copyFeedback = false;
        update();
    });

    connect(DesignThemeManager::instance(),
        &DesignThemeManager::themeChanged,
        this, [this](const QString&) {
            m_contentDirty = true;
            m_reasoningDirty = true;
            scheduleRelayout();
            update();
        });
}

QRectF GraphicsMessageItem::boundingRect() const
{
    return QRectF(0, 0, m_width, m_height + 5);
}

void GraphicsMessageItem::paint(
    QPainter* painter,
    const QStyleOptionGraphicsItem* option,
    QWidget* widget)
{
    Q_UNUSED(option)
    Q_UNUSED(widget)
    painter->setRenderHint(QPainter::Antialiasing);

    // 背景、边框和身份色全部从语义令牌读取，因此主题切换无需重建 item。
    const QColor surface = surfaceColor();
    const QColor border = m_error
        ? themeColor(QStringLiteral("appError"),
                     QColor(QStringLiteral("#FFAAA8")))
        : m_role == ChatRole::User
            ? themeColor(QStringLiteral("appUserBorder"),
                         QColor(QStringLiteral("#2D4058")))
            : themeColor(QStringLiteral("appBorder"),
                         QColor(QStringLiteral("#2A323D")));
    const QColor muted = themeColor(
        QStringLiteral("appTextMuted"), QColor(QStringLiteral("#929CAD")));
    const QColor text = themeColor(
        QStringLiteral("appText"), QColor(QStringLiteral("#E8EDF5")));

    // Codex 风格把助手回答直接排在主画布上，只有用户消息和错误使用实体卡片。
    const QRectF cardRect(1, 1, m_width - 2, m_height - 2);
    const bool hasSurface = m_role == ChatRole::User || m_error;
    if (hasSurface) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(0, 0, 0, 18));
        painter->drawRoundedRect(cardRect.translated(0, 2), 14, 14);
        painter->setBrush(surface);
        painter->setPen(QPen(border, 1));
        painter->drawRoundedRect(cardRect, 14, 14);
    }

    const QFont identityFont =
        font(QStringLiteral("typography.sizeSmall"), 9, QFont::DemiBold);
    painter->setFont(identityFont);
    painter->setPen(m_role == ChatRole::User ? text : muted);
    const QString identity =
        m_role == ChatRole::User ? QStringLiteral("你") : QStringLiteral("NEBULA");
    painter->drawText(
        QRectF(kHorizontalPadding, kTopPadding, 100, 20),
        Qt::AlignLeft | Qt::AlignVCenter, identity);

    if (m_streaming) {
        const qreal statusX =
            kHorizontalPadding + QFontMetricsF(identityFont).horizontalAdvance(identity) + 10;
        painter->setFont(font(QStringLiteral("typography.sizeSmall"), 9));
        painter->setPen(muted);
        painter->drawText(
            QRectF(statusX, kTopPadding, 160, 20),
            Qt::AlignLeft | Qt::AlignVCenter, m_statusText);
    }

    // 操作区使用父 item 坐标命中，不创建额外 QWidget/QGraphicsProxyWidget。
    updateActionRects();
    painter->setFont(font(QStringLiteral("typography.sizeSmall"), 9));
    if (m_copyRect.isValid()) {
        painter->setPen(m_hoverTarget == HoverTarget::Copy ? text : muted);
        painter->drawText(m_copyRect, Qt::AlignCenter,
            m_copyFeedback ? QStringLiteral("已复制") : QStringLiteral("复制"));
    }
    if (m_retryRect.isValid()) {
        painter->setPen(m_hoverTarget == HoverTarget::Retry ? text : muted);
        painter->drawText(m_retryRect, Qt::AlignCenter,
                          QStringLiteral("重新生成"));
    }

    if (!m_reasoning.isEmpty()) {
        const QRectF panelRect(
            kHorizontalPadding,
            m_reasoningY,
            m_width - 2 * kHorizontalPadding,
            m_reasoningHeight);
        painter->setPen(QPen(
            themeColor(QStringLiteral("appBorder"),
                       QColor(QStringLiteral("#2A323D"))),
            1));
        painter->setBrush(reasoningSurfaceColor());
        painter->drawRoundedRect(panelRect, 8, 8);

        m_reasoningToggleRect = QRectF(
            panelRect.left() + 10, panelRect.top(), 92, kReasoningToggleHeight);
        painter->setFont(font(QStringLiteral("typography.sizeSmall"), 9));
        painter->setPen(
            m_hoverTarget == HoverTarget::Reasoning ? text : muted);
        painter->drawText(
            m_reasoningToggleRect,
            Qt::AlignLeft | Qt::AlignVCenter,
            QStringLiteral("%1 思考过程").arg(
                m_reasoningExpanded ? QStringLiteral("▾") : QStringLiteral("▸")));
    }
}

void GraphicsMessageItem::setContent(const QString& markdown)
{
    if (m_content == markdown) {
        return;
    }
    m_content = markdown;
    markContentDirty();
}

void GraphicsMessageItem::appendContent(const QString& text)
{
    if (text.isEmpty()) {
        return;
    }
    m_content += text;
    markContentDirty();
}

void GraphicsMessageItem::setReasoning(const QString& markdown)
{
    if (m_reasoning == markdown) {
        return;
    }
    m_reasoning = markdown;
    if (!m_reasoning.isEmpty() && !m_reasoningWasExpanded) {
        m_reasoningExpanded = true;
        m_reasoningWasExpanded = true;
    }
    m_reasoningDirty = true;
    scheduleRelayout();
}

void GraphicsMessageItem::appendReasoning(const QString& text)
{
    if (text.isEmpty()) {
        return;
    }
    m_reasoning += text;
    if (!m_reasoningWasExpanded) {
        m_reasoningExpanded = true;
        m_reasoningWasExpanded = true;
    }
    m_reasoningDirty = true;
    scheduleRelayout();
}

void GraphicsMessageItem::setStreaming(bool streaming)
{
    m_streaming = streaming;
    if (streaming) {
        m_statusText = m_reasoning.isEmpty()
            ? QStringLiteral("正在思考")
            : QStringLiteral("正在组织回答");
    }
    update();
}

void GraphicsMessageItem::setError(const QString& message)
{
    m_error = true;
    if (!message.isEmpty()) {
        if (m_content.trimmed().isEmpty()) {
            m_content = message;
        } else {
            m_content += QStringLiteral("\n\n请求中断：") + message;
        }
    }
    markContentDirty();
}

void GraphicsMessageItem::setRetryVisible(bool visible)
{
    m_retryVisible = visible && m_role == ChatRole::Assistant;
    update();
}

QString GraphicsMessageItem::content() const
{
    return m_content;
}

QString GraphicsMessageItem::reasoning() const
{
    return m_reasoning;
}

ChatRole GraphicsMessageItem::role() const
{
    return m_role;
}

qreal GraphicsMessageItem::layoutAt(qreal width)
{
    const qreal nextWidth = qMax<qreal>(320, width);
    const bool widthChanged = !qFuzzyCompare(nextWidth, m_width);
    // QGraphicsItem 的 boundingRect 变化前必须通知场景重新记录索引。
    if (widthChanged) {
        prepareGeometryChange();
        m_width = nextWidth;
        m_widthDirty = true;
    }
    const qreal textWidth =
        qMax<qreal>(160, m_width - 2 * kHorizontalPadding);
    // WebEngine 不使用透明页面：正文区跟随卡片表面，思考区跟随其独立
    // 面板表面，从绘制源头保证两者没有一像素的底色差异。
    m_contentItem->setSurfaceColor(surfaceColor());
    m_reasoningItem->setSurfaceColor(reasoningSurfaceColor());
    if (m_contentDirty || m_widthDirty) {
        m_contentItem->setMarkdown(m_content, textWidth, false);
        m_contentItem->setVisible(!m_content.isEmpty());
        m_contentDirty = false;
        m_widthDirty = false;
    }
    if (m_reasoningDirty) {
        m_reasoningItem->setMarkdown(m_reasoning, textWidth - 20, true);
        m_reasoningDirty = false;
    }

    // 深度思考模式下，思考过程固定排在最终回答之前。即使回答先到达，
    // 这里也始终先为思考面板预留位置，回答随后排在其下方。
    qreal nextY = kTopPadding + kHeaderHeight;
    m_reasoningY = nextY;
    if (m_reasoning.isEmpty()) {
        m_reasoningHeight = 0;
        m_reasoningItem->setVisible(false);
    } else {
        m_reasoningHeight = kReasoningToggleHeight
            + (m_reasoningExpanded
                   ? qCeil(m_reasoningItem->contentHeight()) + 10
                   : 0);
        m_reasoningItem->setVisible(m_reasoningExpanded);
        m_reasoningItem->setPos(
            kHorizontalPadding + 10,
            m_reasoningY + kReasoningToggleHeight - 2);
        nextY += m_reasoningHeight + kContentGap;
    }

    m_contentY = nextY;
    m_contentHeight = m_content.isEmpty()
        ? 0 : qCeil(m_contentItem->contentHeight());
    if (m_contentHeight > 0) {
        m_contentItem->setPos(kHorizontalPadding, m_contentY);
        nextY += m_contentHeight;
    }

    const qreal newHeight = nextY + kBottomPadding;
    if (!qFuzzyCompare(newHeight, m_height)) {
        if (!widthChanged) {
            prepareGeometryChange();
        }
        m_height = newHeight;
        emit heightChanged();
    }
    update();
    return m_height;
}

void GraphicsMessageItem::hoverMoveEvent(QGraphicsSceneHoverEvent* event)
{
    updateActionRects();
    HoverTarget target = HoverTarget::None;
    if (m_copyRect.contains(event->pos())) {
        target = HoverTarget::Copy;
    } else if (m_retryRect.isValid() && m_retryRect.contains(event->pos())) {
        target = HoverTarget::Retry;
    } else if (m_reasoningToggleRect.isValid()
               && m_reasoningToggleRect.contains(event->pos())) {
        target = HoverTarget::Reasoning;
    }
    setHoverTarget(target);
    QGraphicsObject::hoverMoveEvent(event);
}

void GraphicsMessageItem::hoverLeaveEvent(QGraphicsSceneHoverEvent* event)
{
    setHoverTarget(HoverTarget::None);
    QGraphicsObject::hoverLeaveEvent(event);
}

void GraphicsMessageItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    // 点击优先级：复制、重试、思考折叠；未命中时再交给文本选择逻辑。
    updateActionRects();
    if (m_copyRect.contains(event->pos())) {
        QApplication::clipboard()->setText(
            m_content.isEmpty() ? m_reasoning : m_content);
        m_copyFeedback = true;
        m_copyFeedbackTimer->start();
        update();
        event->accept();
        return;
    }
    if (m_retryRect.isValid() && m_retryRect.contains(event->pos())) {
        emit retryRequested();
        event->accept();
        return;
    }
    if (m_reasoningToggleRect.isValid()
        && m_reasoningToggleRect.contains(event->pos())) {
        m_reasoningExpanded = !m_reasoningExpanded;
        scheduleRelayout();
        event->accept();
        return;
    }
    QGraphicsObject::mousePressEvent(event);
}

void GraphicsMessageItem::scheduleRelayout()
{
    if (!m_relayoutTimer->isActive()) {
        m_relayoutTimer->start();
    }
}

QFont GraphicsMessageItem::font(
    const QString& sizeToken, int fallback, int weight) const
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    QString size = theme->stringValue(sizeToken, QString::number(fallback)
        + QStringLiteral("pt"));
    size.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool ok = false;
    const int pointSize = size.trimmed().toInt(&ok);
    QFont font(theme->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI")));
    font.setPointSize(ok ? pointSize : fallback);
    if (weight >= 0) {
        font.setWeight(weight);
    }
    return font;
}

QColor GraphicsMessageItem::themeColor(
    const QString& token, const QColor& fallback) const
{
    return DesignThemeManager::instance()->color(token, fallback);
}

QColor GraphicsMessageItem::surfaceColor() const
{
    if (m_error) {
        return themeColor(QStringLiteral("appErrorSurface"),
                          QColor(QStringLiteral("#29191B")));
    }
    if (m_role == ChatRole::User) {
        return themeColor(QStringLiteral("appUserSurface"),
                          QColor(QStringLiteral("#1B2635")));
    }
    // 助手正文跟随主画布，避免回复区出现一圈额外卡片边界；
    // WebEngine 页面也使用同一表面色，因此不会产生白底差。
    return themeColor(QStringLiteral("appBackground"),
                      QColor(QStringLiteral("#FFFFFF")));
}

QColor GraphicsMessageItem::reasoningSurfaceColor() const
{
    return themeColor(QStringLiteral("appCodeSurface"),
                      QColor(QStringLiteral("#0B0F14")));
}

QRectF GraphicsMessageItem::actionRect(
    const QString& text, qreal right) const
{
    const QFont actionFont =
        font(QStringLiteral("typography.sizeSmall"), 9);
    const QFontMetricsF metrics(actionFont);
    const qreal width = metrics.horizontalAdvance(text) + 14;
    return QRectF(right - width, kTopPadding, width, 20);
}

void GraphicsMessageItem::updateActionRects()
{
    m_copyRect = actionRect(
        m_copyFeedback ? QStringLiteral("已复制") : QStringLiteral("复制"),
        m_width - kHorizontalPadding);
    m_retryRect = m_retryVisible
        ? actionRect(QStringLiteral("重新生成"),
                     m_copyRect.left() - 10)
        : QRectF();
}

void GraphicsMessageItem::markContentDirty()
{
    m_contentDirty = true;
    scheduleRelayout();
}

void GraphicsMessageItem::setHoverTarget(HoverTarget target)
{
    if (m_hoverTarget == target) {
        return;
    }
    m_hoverTarget = target;
    setCursor(target == HoverTarget::None
        ? Qt::ArrowCursor : Qt::PointingHandCursor);
    update();
}



