#include "GraphicsChatView.h"

#include "nebula/theme/widget/DesignThemeManager.h"
#include "GraphicsMessageItem.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFontMetricsF>
#include <QGraphicsScene>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QMenu>
#include <QPointer>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTimer>

#include <functional>

namespace {
// 内容区比输入框略窄，给滚动条和卡片阴影留出视觉空间。
// 消息正文与底部输入框使用相同最大宽度，整体比此前更紧凑。
constexpr qreal kMaxConversationWidth = 936;

QFont themedFont(const QString& sizeToken, int fallback, int weight = -1)
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    QString value = theme->stringValue(
        sizeToken, QString::number(fallback) + QStringLiteral("pt"));
    value.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool ok = false;
    const int pointSize = value.trimmed().toInt(&ok);
    QFont font(theme->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI")));
    font.setPointSize(ok ? pointSize : fallback);
    if (weight >= 0) {
        font.setWeight(weight);
    }
    return font;
}
}

class GraphicsEmptyStateItem : public QGraphicsObject
{
public:
    using SuggestionHandler = std::function<void(const QString&)>;

    explicit GraphicsEmptyStateItem(
        SuggestionHandler handler, QGraphicsItem* parent = nullptr)
        : QGraphicsObject(parent)
        , m_suggestionHandler(std::move(handler))
        , m_titles{
              QStringLiteral("解释一段代码并指出风险"),
              QStringLiteral("设计一个可测试的模块"),
              QStringLiteral("审查当前改动")}
        , m_prompts{
              QStringLiteral("请逐段解释下面这段代码，并指出潜在的 bug、"
                             "性能问题和更稳妥的改法：\n\n"),
              QStringLiteral("请帮我设计一个可测试的 Qt/C++ 模块。"
                             "请先提出需要确认的约束，再给出接口与实现建议。"),
              QStringLiteral("请审查我接下来贴出的改动，优先指出正确性、"
                             "并发、错误处理和兼容性问题。")}
    {
        setAcceptHoverEvents(true);
        connect(DesignThemeManager::instance(),
            &DesignThemeManager::themeChanged,
            this, [this](const QString&) { update(); });
    }

    void setItemWidth(qreal width)
    {
        if (qFuzzyCompare(width, m_width)) {
            return;
        }
        prepareGeometryChange();
        m_width = width;
        updateButtonRects();
        update();
    }

    QRectF boundingRect() const override
    {
        return QRectF(0, 0, m_width, m_height);
    }

    void paint(QPainter* painter,
               const QStyleOptionGraphicsItem* option,
               QWidget* widget) override
    {
        Q_UNUSED(option)
        Q_UNUSED(widget)
        painter->setRenderHint(QPainter::Antialiasing);
        DesignThemeManager* theme = DesignThemeManager::instance();
        const QColor text = theme->color(QStringLiteral("appText"));
        const QColor muted =
            theme->color(QStringLiteral("appTextMuted"));
        const QColor border =
            theme->color(QStringLiteral("appBorder"));

        // 空状态完全由场景绘制，避免覆盖层 Widget 与 QGraphics 背景割裂。
        painter->setPen(Qt::NoPen);
        painter->setBrush(theme->color(QStringLiteral("appText")));
        painter->drawRoundedRect(
            QRectF(m_width / 2 - 23, 58, 46, 46), 12, 12);
        painter->setFont(themedFont(
            QStringLiteral("typography.sizeLogo"), 17, QFont::DemiBold));
        painter->setPen(theme->color(QStringLiteral("appAccentText")));
        painter->drawText(
            QRectF(m_width / 2 - 23, 58, 46, 46),
            Qt::AlignCenter, theme->brandGlyph());

        painter->setFont(themedFont(
            QStringLiteral("typography.sizeEmptyTitle"), 21, QFont::DemiBold));
        painter->setPen(text);
        painter->drawText(
            QRectF(20, 124, m_width - 40, 42),
            Qt::AlignHCenter | Qt::AlignTop,
            QStringLiteral("今天想构建什么？"));

        painter->setFont(themedFont(
            QStringLiteral("typography.sizeBody"), 10));
        painter->setPen(muted);
        painter->drawText(
            QRectF(40, 176, m_width - 80, 42),
            Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
            QStringLiteral("描述目标、贴出代码，或者从下面的任务开始。"));

        updateButtonRects();
        painter->setFont(themedFont(
            QStringLiteral("typography.sizeBody"), 10));
        for (int index = 0; index < m_buttonRects.size(); ++index) {
            const QRectF rect = m_buttonRects.at(index);
            const bool hovered = index == m_hoveredButton;
            painter->setBrush(hovered
                ? theme->color(QStringLiteral("appHover"))
                : theme->color(QStringLiteral("appSurface")));
            painter->setPen(QPen(
                hovered ? theme->color(QStringLiteral("appBorderStrong"))
                        : border,
                1));
            painter->drawRoundedRect(rect, 9, 9);
            painter->setPen(hovered
                ? text : theme->color(QStringLiteral("appTextMuted")));
            painter->drawText(
                rect.adjusted(14, 0, -14, 0),
                Qt::AlignLeft | Qt::AlignVCenter,
                m_titles.at(index));
        }
    }

protected:
    void hoverMoveEvent(QGraphicsSceneHoverEvent* event) override
    {
        int hovered = -1;
        for (int index = 0; index < m_buttonRects.size(); ++index) {
            if (m_buttonRects.at(index).contains(event->pos())) {
                hovered = index;
                break;
            }
        }
        if (hovered != m_hoveredButton) {
            m_hoveredButton = hovered;
            setCursor(hovered >= 0
                ? Qt::PointingHandCursor : Qt::ArrowCursor);
            update();
        }
    }

    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override
    {
        Q_UNUSED(event)
        m_hoveredButton = -1;
        setCursor(Qt::ArrowCursor);
        update();
    }

    void mousePressEvent(QGraphicsSceneMouseEvent* event) override
    {
        // 快捷任务是普通绘制矩形，点击后仅填充输入区，不直接发起请求。
        for (int index = 0; index < m_buttonRects.size(); ++index) {
            if (m_buttonRects.at(index).contains(event->pos())) {
                if (m_suggestionHandler) {
                    m_suggestionHandler(m_prompts.at(index));
                }
                event->accept();
                return;
            }
        }
        QGraphicsObject::mousePressEvent(event);
    }

private:
    void updateButtonRects()
    {
        const qreal buttonWidth = qMin<qreal>(320, m_width - 80);
        const qreal x = (m_width - buttonWidth) / 2;
        m_buttonRects.clear();
        for (int index = 0; index < m_titles.size(); ++index) {
            m_buttonRects.append(QRectF(
                x, 238 + index * 53, buttonWidth, 42));
        }
    }

    qreal m_width = 560;
    const qreal m_height = 430;
    SuggestionHandler m_suggestionHandler;
    const QStringList m_titles;
    const QStringList m_prompts;
    QVector<QRectF> m_buttonRects;
    int m_hoveredButton = -1;
};

GraphicsChatView::GraphicsChatView(QWidget* parent)
    : QGraphicsView(parent)
    , m_scene(new QGraphicsScene(this))
    , m_emptyState(nullptr)
    , m_layoutTimer(new QTimer(this))
{
    setObjectName(QStringLiteral("chatView"));
    setScene(m_scene);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setAttribute(Qt::WA_TranslucentBackground, true);
    viewport()->setAutoFillBackground(false);
    setAlignment(Qt::AlignLeft | Qt::AlignTop);
    setRenderHints(QPainter::Antialiasing
                   | QPainter::TextAntialiasing
                   | QPainter::SmoothPixmapTransform);
    // 消息卡高度变化时只重绘受影响矩形，长会话中比 FullViewportUpdate 更稳定。
    setViewportUpdateMode(QGraphicsView::BoundingRectViewportUpdate);
    setOptimizationFlag(QGraphicsView::DontSavePainterState, true);

    m_emptyState = new GraphicsEmptyStateItem(
        [this](const QString& prompt) {
            emit suggestionChosen(prompt);
        });
    m_emptyState->setFlag(QGraphicsItem::ItemIsSelectable, false);
    m_scene->addItem(m_emptyState);

    m_layoutTimer->setSingleShot(true);
    m_layoutTimer->setInterval(0);
    connect(m_layoutTimer, &QTimer::timeout,
        this, &GraphicsChatView::layoutItems);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this,
        [this](int value) {
            if (m_autoScrolling) {
                return;
            }
            m_following =
                verticalScrollBar()->maximum() - value < 90;
        });
    connect(DesignThemeManager::instance(),
        &DesignThemeManager::themeChanged,
        this, [this](const QString&) { applyTheme(); });
    applyTheme();
    scheduleLayout();
}

GraphicsMessageItem* GraphicsChatView::addMessage(
    ChatRole role, const QString& content)
{
    auto* item = new GraphicsMessageItem(role);
    m_scene->addItem(item);
    item->setContent(content);
    m_messages.append(item);
    m_emptyState->hide();
    connect(item, &GraphicsMessageItem::heightChanged,
        this, &GraphicsChatView::scheduleLayout);
    connect(item, &GraphicsMessageItem::retryRequested,
        this, &GraphicsChatView::retryRequested);
    scheduleLayout();
    return item;
}

void GraphicsChatView::clearMessages()
{
    // item 从场景移除后即可析构，避免延迟删除期间 still 参与场景命中测试。
    for (GraphicsMessageItem* item : m_messages) {
        m_scene->removeItem(item);
        delete item;
    }
    m_messages.clear();
    m_emptyState->show();
    m_following = true;
    scheduleLayout();
}

void GraphicsChatView::setEmptyStateVisible(bool visible)
{
    m_emptyState->setVisible(visible);
    scheduleLayout();
}

void GraphicsChatView::scrollToBottom()
{
    // 延迟到布局事件完成后再取 maximum，否则新增消息的高度尚未计入。
    m_autoScrolling = true;
    QTimer::singleShot(0, this, [this]() {
        verticalScrollBar()->setValue(verticalScrollBar()->maximum());
        m_autoScrolling = false;
    });
}

void GraphicsChatView::setFollowingOutput(bool follow)
{
    m_following = follow;
}

void GraphicsChatView::resizeEvent(QResizeEvent* event)
{
    const bool wasFollowing = m_following;
    QGraphicsView::resizeEvent(event);
    scheduleLayout();
    if (wasFollowing) {
        QTimer::singleShot(0, this, [this]() {
            m_following = true;
            scrollToBottom();
        });
    }
}

void GraphicsChatView::contextMenuEvent(QContextMenuEvent* event)
{
    // QGraphicsTextItem 的默认上下文菜单在部分 Qt 5 组合下会访问无效的
    // 文本控制对象。这里统一拦截，并沿 parentItem 查找到消息卡片。
    QGraphicsItem* hitItem = itemAt(event->pos());
    GraphicsMessageItem* message = nullptr;
    for (QGraphicsItem* item = hitItem; item; item = item->parentItem()) {
        message = dynamic_cast<GraphicsMessageItem*>(item);
        if (message) {
            break;
        }
    }
    if (!message) {
        event->ignore();
        return;
    }

    auto* menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    QAction* copyAction = menu->addAction(
        message->role() == ChatRole::User
            ? QStringLiteral("复制消息") : QStringLiteral("复制回答"));
    const QPointer<GraphicsMessageItem> safeMessage(message);
    connect(copyAction, &QAction::triggered, menu, [safeMessage]() {
        if (!safeMessage) {
            return;
        }
        QString text = safeMessage->content();
        if (text.isEmpty()) {
            text = safeMessage->reasoning();
        }
        QApplication::clipboard()->setText(text);
    });
    menu->popup(event->globalPos());
    event->accept();
}

void GraphicsChatView::scheduleLayout()
{
    if (!m_layoutTimer->isActive()) {
        m_layoutTimer->start();
    }
}

void GraphicsChatView::layoutItems()
{
    const qreal viewportWidth = qMax(320, viewport()->width());
    const qreal viewportHeight = qMax(240, viewport()->height());
    // 外层 messageColumn 已负责 900px 居中与留白，场景内部不再重复缩进。
    const qreal horizontalMargin = 0;
    const qreal columnWidth = qMin<qreal>(
        kMaxConversationWidth,
        qMax<qreal>(300, viewportWidth - horizontalMargin * 2));
    const qreal columnX = (viewportWidth - columnWidth) / 2;
    qreal y = 24;

    // 所有卡片共享一个居中的最大宽度列；用户消息在列内右对齐。
    for (GraphicsMessageItem* item : m_messages) {
        qreal width = item->role() == ChatRole::User
            ? qMin<qreal>(620, columnWidth * 0.8)
            : columnWidth;
        width = qMax<qreal>(300, width);
        const qreal height = item->layoutAt(width);
        const qreal x = item->role() == ChatRole::User
            ? columnX + columnWidth - width
            : columnX;
        item->setPos(x, y);
        y += height + 22;
    }

    if (m_emptyState->isVisible()) {
        const qreal emptyWidth =
            qMin<qreal>(620, columnWidth);
        m_emptyState->setItemWidth(qMax<qreal>(420, emptyWidth));
        m_emptyState->setPos(
            columnX + (columnWidth
                - m_emptyState->boundingRect().width()) / 2,
            35);
        y = qMax<qreal>(y, 470);
    }

    const qreal sceneHeight =
        qMax(viewportHeight, y + 28);
    m_scene->setSceneRect(0, 0, viewportWidth, sceneHeight);
    if (m_following) {
        scrollToBottom();
    }
}

void GraphicsChatView::applyTheme()
{
    // 画布底色由外层圆角 conversationPane 负责。QGraphicsView 始终保持
    // 透明，既不会遮住背景图片，也不会把左上圆角重新涂成直角。
    setBackgroundBrush(Qt::NoBrush);
    viewport()->setAutoFillBackground(false);
    viewport()->update();
}




