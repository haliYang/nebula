#include "DocumentTabsController.h"
#include "DocumentTypes.h"

#include "../ai/ConversationController.h"
#include "../ui/ClosableListWidget.h"
#include "../ui/DockChrome.h"
#include "../ui/EditorThemeStyle.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDockWidget>
#include <QEvent>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QIcon>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QProxyStyle>
#include <QSignalBlocker>
#include <QStyleOptionTab>
#include <QTabBar>
#include <QToolButton>
#include <QWidgetAction>

namespace {
constexpr int kDefaultTabStripWidth = 640;
constexpr int kMinTabWidth = 100;
constexpr int kMaxTabWidth = 220;
constexpr int kTabChromeWidth = 80;
constexpr int kOverflowButtonWidth = 24;
constexpr int kOverflowButtonGap = 8;
constexpr int kTabBarHeight = 38;
constexpr int kTabTopMargin = 5;
constexpr int kTabFlare = 5;
constexpr int kTabTopRadius = 8;
constexpr int kTabLeftPadding = 12;
constexpr int kTabRightPadding = 8;
constexpr int kTabIconGap = 6;
constexpr int kTabCloseGap = 6;

class DocumentTabStyle final : public QProxyStyle
{
public:
    DocumentTabStyle()
        : QProxyStyle()
    {
        refreshTheme();
    }

    void refreshTheme()
    {
        const EditorThemeStyle style = EditorThemeStyle::loadPalette();
        m_activeFill = style.input;
        DesignThemeManager* theme = DesignThemeManager::instance();
        if (theme->hasBackgroundImage()) {
            const int panelAlpha = qBound(
                72, qRound(theme->panelOpacity() * 2.55), 235);
            m_activeFill.setAlpha(panelAlpha);
        }
        m_hoverFill = style.hover;
        m_border = style.border;
        m_text = style.text;
        m_muted = style.muted;
    }

    void drawControl(
        ControlElement element,
        const QStyleOption* option,
        QPainter* painter,
        const QWidget* widget) const override
    {
        if (widget
            && widget->property("nebulaDocumentTabBar").toBool()) {
            if (element == CE_TabBarTabShape) {
                if (const auto* tab =
                        qstyleoption_cast<const QStyleOptionTab*>(option)) {
                    drawTabShape(*tab, painter);
                    return;
                }
            }
            if (element == CE_TabBarTabLabel) {
                if (const auto* tab =
                        qstyleoption_cast<const QStyleOptionTab*>(option)) {
                    drawTabLabel(*tab, painter, widget);
                    return;
                }
            }
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }

    QRect subElementRect(
        SubElement element,
        const QStyleOption* option,
        const QWidget* widget) const override
    {
        if (widget
            && widget->property("nebulaDocumentTabBar").toBool()) {
            if (const auto* tab =
                    qstyleoption_cast<const QStyleOptionTab*>(option)) {
                if (element == SE_TabBarTabText) {
                    return tabTextRect(*tab);
                }
                if (element == SE_TabBarTabLeftButton) {
                    return tabButtonRect(*tab, true);
                }
                if (element == SE_TabBarTabRightButton) {
                    return tabButtonRect(*tab, false);
                }
            }
        }
        return QProxyStyle::subElementRect(element, option, widget);
    }

    QSize sizeFromContents(
        ContentsType type,
        const QStyleOption* option,
        const QSize& size,
        const QWidget* widget) const override
    {
        if (type == CT_TabBarTab && widget
            && widget->property(
                "nebulaDocumentTabBar").toBool()) {
            if (const auto* tab =
                    qstyleoption_cast<const QStyleOptionTab*>(option)) {
                int width = tab->fontMetrics.horizontalAdvance(tab->text)
                    + 2 * kTabFlare
                    + kTabLeftPadding
                    + kTabRightPadding;
                if (!tab->icon.isNull()) {
                    const QSize iconSize = tab->iconSize.isValid()
                        ? tab->iconSize : QSize(16, 16);
                    width += iconSize.width() + kTabIconGap;
                }
                if (!tab->rightButtonSize.isEmpty()) {
                    width += tab->rightButtonSize.width() + kTabCloseGap;
                }
                return QSize(
                    qBound(kMinTabWidth, width, kMaxTabWidth),
                    kTabBarHeight);
            }
        }
        return QProxyStyle::sizeFromContents(type, option, size, widget);
    }

    int pixelMetric(
        PixelMetric metric,
        const QStyleOption* option,
        const QWidget* widget) const override
    {
        if (widget
            && widget->property("nebulaDocumentTabBar").toBool()) {
            if (metric == PM_TabBarTabHSpace) {
                return 34;
            }
            if (metric == PM_TabBarTabVSpace) {
                return 8;
            }
            if (metric == PM_TabBarTabOverlap) {
                return 0;
            }
        }
        return QProxyStyle::pixelMetric(metric, option, widget);
    }

private:
    QRect tabBodyRect(const QStyleOptionTab& tab) const
    {
        const QRect rect = tab.rect;
        return QRect(
            rect.left() + kTabFlare,
            rect.top() + kTabTopMargin,
            qMax(0, rect.width() - 2 * kTabFlare),
            qMax(0, rect.height() - kTabTopMargin));
    }

    QRect tabButtonRect(
        const QStyleOptionTab& tab,
        bool leftSide) const
    {
        const QSize buttonSize = leftSide
            ? tab.leftButtonSize : tab.rightButtonSize;
        if (buttonSize.isEmpty()) {
            return QRect();
        }
        const QRect body = tabBodyRect(tab);
        const int x = leftSide
            ? body.left() + kTabRightPadding
            : body.right() - kTabRightPadding - buttonSize.width() + 1;
        const int y = body.top()
            + qMax(0, (body.height() - buttonSize.height()) / 2);
        return QRect(QPoint(x, y), buttonSize);
    }

    QRect tabIconRect(const QStyleOptionTab& tab) const
    {
        if (tab.icon.isNull()) {
            return QRect();
        }
        const QRect body = tabBodyRect(tab);
        const QSize iconSize = tab.iconSize.isValid()
            ? tab.iconSize : QSize(16, 16);
        int left = body.left() + kTabLeftPadding;
        const QRect leftButton = tabButtonRect(tab, true);
        if (!leftButton.isEmpty()) {
            left = leftButton.right() + 1 + kTabIconGap;
        }
        const int top = body.top()
            + qMax(0, (body.height() - iconSize.height()) / 2);
        return QRect(QPoint(left, top), iconSize);
    }

    QRect tabTextRect(const QStyleOptionTab& tab) const
    {
        const QRect body = tabBodyRect(tab);
        int left = body.left() + kTabLeftPadding;
        const QRect leftButton = tabButtonRect(tab, true);
        if (!leftButton.isEmpty()) {
            left = leftButton.right() + 1 + kTabIconGap;
        }
        if (!tab.icon.isNull()) {
            const QSize iconSize = tab.iconSize.isValid()
                ? tab.iconSize : QSize(16, 16);
            left += iconSize.width() + kTabIconGap;
        }
        int right = body.right() - kTabRightPadding;
        const QRect rightButton = tabButtonRect(tab, false);
        if (!rightButton.isEmpty()) {
            right = rightButton.left() - 1 - kTabCloseGap;
        }
        return QRect(
            left,
            body.top(),
            qMax(0, right - left + 1),
            body.height());
    }

    QPainterPath tabContour(
        qreal top,
        qreal bodyLeft,
        qreal bodyRight,
        qreal baseline) const
    {
        const qreal flare = kTabFlare;
        const qreal radius = kTabTopRadius;
        const qreal flareEnd = baseline - flare;

        QPainterPath path;
        path.moveTo(bodyLeft - flare, baseline);
        path.arcTo(
            QRectF(
                bodyLeft - 2.0 * flare,
                baseline - 2.0 * flare,
                2.0 * flare,
                2.0 * flare),
            270.0,
            90.0);
        path.lineTo(bodyLeft, top + radius);
        path.arcTo(
            QRectF(bodyLeft, top, 2.0 * radius, 2.0 * radius),
            180.0,
            -90.0);
        path.lineTo(bodyRight - radius, top);
        path.arcTo(
            QRectF(
                bodyRight - 2.0 * radius,
                top,
                2.0 * radius,
                2.0 * radius),
            90.0,
            -90.0);
        path.lineTo(bodyRight, flareEnd);
        path.arcTo(
            QRectF(
                bodyRight,
                baseline - 2.0 * flare,
                2.0 * flare,
                2.0 * flare),
            180.0,
            90.0);
        return path;
    }

    void drawTabShape(
        const QStyleOptionTab& tab,
        QPainter* painter) const
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const bool selected =
            tab.state & QStyle::State_Selected;
        if (!selected) {
            if (tab.state & QStyle::State_MouseOver) {
                const QRectF hoverRect(
                    tab.rect.left(),
                    tab.rect.top() + kTabTopMargin,
                    tab.rect.width(),
                    qMax(0, tab.rect.height() - kTabTopMargin - 1));
                if (hoverRect.isValid()) {
                    QPainterPath hover;
                    hover.addRoundedRect(
                        hoverRect,
                        kTabTopRadius,
                        kTabTopRadius);
                    painter->fillPath(hover, m_hoverFill);
                }
            }
            painter->restore();
            return;
        }

        const QRect rect = tab.rect;
        const qreal left = rect.left();
        const qreal right = rect.right() + 1.0;
        const qreal baseline = rect.bottom() - 1.0;
        const qreal fillBottom = rect.bottom() + 2.0;
        const qreal top = rect.top() + kTabTopMargin;
        const qreal bodyLeft = left + kTabFlare;
        const qreal bodyRight = right - kTabFlare;

        const QPainterPath outline = tabContour(
            top, bodyLeft, bodyRight, baseline);
        QPainterPath fill = outline;
        fill.lineTo(right, fillBottom);
        fill.lineTo(left, fillBottom);
        fill.closeSubpath();
        painter->fillPath(fill, m_activeFill);

        QPen pen(m_border, 1.0);
        pen.setCapStyle(Qt::FlatCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(outline);
        painter->restore();
    }

    void drawTabLabel(
        const QStyleOptionTab& tab,
        QPainter* painter,
        const QWidget* widget) const
    {
        const bool enabled = tab.state & QStyle::State_Enabled;
        const bool emphasized = (tab.state & QStyle::State_Selected)
            || (tab.state & QStyle::State_MouseOver);
        QColor color = emphasized ? m_text : m_muted;
        if (!enabled) {
            color.setAlpha(130);
        }

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setRenderHint(QPainter::TextAntialiasing, true);
        if (widget) {
            painter->setFont(widget->font());
        }
        painter->setPen(color);

        if (!tab.icon.isNull()) {
            const QRect slot = tabIconRect(tab);
            const QIcon::Mode mode = enabled
                ? QIcon::Normal : QIcon::Disabled;
            const QIcon::State state =
                (tab.state & QStyle::State_Selected)
                ? QIcon::On : QIcon::Off;
            const QSize iconSize = tab.iconSize.isValid()
                ? tab.iconSize : QSize(16, 16);
            const QSize actual = tab.icon.actualSize(
                iconSize, mode, state);
            const QPixmap pixmap = tab.icon.pixmap(
                iconSize, mode, state);
            if (!slot.isEmpty() && !actual.isEmpty()) {
                const QRect target(
                    slot.left() + (slot.width() - actual.width()) / 2,
                    slot.top() + (slot.height() - actual.height()) / 2,
                    actual.width(),
                    actual.height());
                painter->drawPixmap(target, pixmap);
            }
        }

        const QRect textRect = tabTextRect(tab);
        if (textRect.width() > 0) {
            painter->drawText(
                textRect,
                Qt::AlignVCenter | Qt::AlignLeft
                    | Qt::TextSingleLine | Qt::TextShowMnemonic,
                tab.text);
        }
        painter->restore();
    }

    QColor m_activeFill;
    QColor m_hoverFill;
    QColor m_border;
    QColor m_text;
    QColor m_muted;
};

class DocumentTabBar final : public QTabBar
{
public:
    explicit DocumentTabBar(QWidget* parent = nullptr)
        : QTabBar(parent)
        , m_tabStyle(new DocumentTabStyle())
    {
        m_tabStyle->setParent(this);
        setProperty("nebulaDocumentTabBar", true);
        setStyle(m_tabStyle);
    }

    void refreshTheme()
    {
        m_tabStyle->refreshTheme();
        update();
    }

private:
    DocumentTabStyle* m_tabStyle = nullptr;
};

QIcon themedIcon(const QString& name, int size)
{
    return Nebula::Icons::icon(
        name, size,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8"))));
}

QIcon unsavedIndicatorIcon(int size)
{
    const QColor color = DesignThemeManager::instance()->color(
        QStringLiteral("appAccent"),
        QColor(QStringLiteral("#84B4FF")));
    auto makePixmap = [size](qreal ratio, const QColor& fill) {
        const int pixels = qMax(1, qRound(size * ratio));
        QPixmap pixmap(pixels, pixels);
        pixmap.setDevicePixelRatio(ratio);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        const qreal diameter = size * 0.56;
        const qreal inset = (size - diameter) / 2.0;
        painter.drawEllipse(
            QRectF(inset, inset, diameter, diameter));
        painter.end();
        return pixmap;
    };

    QIcon icon;
    for (qreal ratio : {1.0, 1.25, 1.5, 2.0}) {
        icon.addPixmap(
            makePixmap(ratio, color), QIcon::Normal);
    }
    QColor disabled = color;
    disabled.setAlphaF(color.alphaF() * 0.42);
    icon.addPixmap(
        makePixmap(1.0, disabled), QIcon::Disabled);
    return icon;
}

struct OverflowTabMenuButtons {
    QToolButton* select = nullptr;
    QToolButton* close = nullptr;
};

OverflowTabMenuButtons addOverflowTabAction(
    QMenu& menu,
    const QIcon& icon,
    const QString& title,
    const QIcon& closeIcon,
    bool current)
{
    auto* action = new QWidgetAction(&menu);
    action->setObjectName(QStringLiteral("TabOverflowItemAction"));
    action->setText(title);
    action->setIcon(icon);
    action->setCheckable(true);
    action->setChecked(current);

    auto* row = new QWidget(&menu);
    row->setObjectName(QStringLiteral("TabOverflowMenuItem"));
    row->setFixedWidth(330);
    row->setFixedHeight(32);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(2, 1, 2, 1);
    layout->setSpacing(2);

    auto* selectButton = new QToolButton(row);
    selectButton->setObjectName(
        QStringLiteral("TabOverflowSelectButton"));
    selectButton->setAutoRaise(true);
    selectButton->setCheckable(true);
    selectButton->setChecked(current);
    selectButton->setIcon(icon);
    selectButton->setIconSize(QSize(16, 16));
    selectButton->setText(title);
    selectButton->setToolTip(title);
    selectButton->setAccessibleName(title);
    selectButton->setToolButtonStyle(
        Qt::ToolButtonTextBesideIcon);
    selectButton->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Fixed);
    selectButton->setFixedHeight(28);

    auto* closeButton = new QToolButton(row);
    closeButton->setObjectName(
        QStringLiteral("TabOverflowCloseButton"));
    closeButton->setAutoRaise(true);
    closeButton->setIcon(closeIcon);
    closeButton->setIconSize(QSize(12, 12));
    closeButton->setFixedSize(28, 28);
    closeButton->setToolTip(QCoreApplication::translate(
        "DocumentTabsController", "关闭标签页"));
    QString accessibleTitle = title;
    if (accessibleTitle.endsWith(QStringLiteral(" *"))) {
        accessibleTitle.chop(2);
    }
    closeButton->setAccessibleName(
        QCoreApplication::translate(
            "DocumentTabsController", "关闭 %1").arg(accessibleTitle));

    layout->addWidget(selectButton, 1);
    layout->addWidget(closeButton);
    action->setDefaultWidget(row);
    menu.addAction(action);
    return {selectButton, closeButton};
}

class DocumentTabCloseButton final : public QToolButton
{
public:
    explicit DocumentTabCloseButton(QWidget* parent = nullptr)
        : QToolButton(parent)
    {
        setAutoRaise(true);
        setIconSize(QSize(12, 12));
        setProperty("nebulaTabDirty", false);
    }

    void setState(
        bool dirty,
        const QIcon& closeIcon,
        const QIcon& unsavedIcon,
        const QString& closeToolTip,
        const QString& unsavedToolTip)
    {
        m_dirty = dirty;
        m_closeIcon = closeIcon;
        m_unsavedIcon = unsavedIcon;
        m_closeToolTip = closeToolTip;
        m_unsavedToolTip = unsavedToolTip;
        setProperty("nebulaTabDirty", dirty);
        applyAppearance();
    }

    void setDirty(bool dirty)
    {
        if (m_dirty == dirty) {
            return;
        }
        m_dirty = dirty;
        setProperty("nebulaTabDirty", dirty);
        applyAppearance();
    }

    void setIcons(
        const QIcon& closeIcon,
        const QIcon& unsavedIcon)
    {
        m_closeIcon = closeIcon;
        m_unsavedIcon = unsavedIcon;
        applyAppearance();
    }

protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::Enter) {
            m_hovered = true;
            applyAppearance();
        } else if (event->type() == QEvent::Leave) {
            m_hovered = false;
            applyAppearance();
        }
        return QToolButton::event(event);
    }

private:
    void applyAppearance()
    {
        const bool showUnsavedIndicator = m_dirty && !m_hovered;
        setIcon(showUnsavedIndicator
                    ? m_unsavedIcon : m_closeIcon);
        const QString text = showUnsavedIndicator
            ? m_unsavedToolTip : m_closeToolTip;
        setToolTip(text);
        setAccessibleName(text);
    }

    QIcon m_closeIcon;
    QIcon m_unsavedIcon;
    QString m_closeToolTip;
    QString m_unsavedToolTip;
    bool m_dirty = false;
    bool m_hovered = false;
};

QWidgetAction* addDangerAction(
    QMenu& menu, const QString& text,
    const QString& objectName, const QIcon& icon)
{
    auto* action = new QWidgetAction(&menu);
    action->setObjectName(objectName);
    action->setText(text);
    action->setIcon(icon);
    auto* button = new QToolButton(&menu);
    button->setObjectName(QStringLiteral("TabDangerMenuItem"));
    button->setAutoRaise(true);
    button->setText(text);
    button->setIcon(icon);
    button->setIconSize(QSize(16, 16));
    button->setToolButtonStyle(
        Qt::ToolButtonTextBesideIcon);
    button->setMinimumHeight(30);
    button->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Fixed);
    action->setDefaultWidget(button);
    menu.addAction(action);
    QObject::connect(
        button, &QToolButton::clicked,
        &menu, [&menu, action] {
            menu.close();
            action->trigger();
        });
    return action;
}
} // namespace

QTabBar* DocumentTabsController::createTabBar(
    QWidget* parent, const QString& objectName)
{
    auto* tabBar = new DocumentTabBar(parent);
    tabBar->setObjectName(objectName);
    return tabBar;
}

QToolButton* DocumentTabsController::createTabCloseButton(
    QWidget* parent, bool dirty)
{
    auto* button = new DocumentTabCloseButton(parent);
    button->setObjectName(QStringLiteral("TabCloseButton"));
    button->setState(
        dirty,
        themedIcon(
            QStringLiteral("ic_fluent_dismiss_12_regular"), 12),
        unsavedIndicatorIcon(12),
        tr("关闭标签页"),
        tr("有未保存的修改"));
    return button;
}

void DocumentTabsController::updateTabCloseButton(
    QToolButton* button, bool dirty)
{
    auto* closeButton =
        static_cast<DocumentTabCloseButton*>(button);
    if (!closeButton) {
        return;
    }
    closeButton->setIcons(
        themedIcon(
            QStringLiteral("ic_fluent_dismiss_12_regular"), 12),
        unsavedIndicatorIcon(12));
    closeButton->setDirty(dirty);
}

QIcon DocumentTabsController::tabIcon(
    const DocumentWorkspace::Tab& tab)
{
    const QString iconName =
        tab.type == DocumentWorkspace::Type::AiConversation
            ? QStringLiteral("ic_fluent_sparkle_20_regular")
            : (tab.type == DocumentWorkspace::Type::Settings
                   ? QStringLiteral("ic_fluent_settings_20_regular")
                   : (tab.type
                              == DocumentWorkspace::Type::AiExtensions
                          ? QStringLiteral(
                                "ic_fluent_puzzle_piece_20_regular")
                   : (tab.type
                              == DocumentWorkspace::Type::RelationshipGraph
                          ? QStringLiteral(
                                "ic_fluent_flowchart_20_regular")
                   : (tab.type == DocumentWorkspace::Type::Markdown
                          ? QStringLiteral(
                                "ic_fluent_document_markdown_20_regular")
                   : (tab.type == DocumentWorkspace::Type::Image
                          ? QStringLiteral(
                                "ic_fluent_image_20_regular")
                          : QStringLiteral(
                                "ic_fluent_document_20_regular"))))));
    return themedIcon(iconName, 14);
}

void DocumentTabsController::refreshTabBarTheme(
    QTabBar* tabBar)
{
    if (!tabBar
        || !tabBar->property("nebulaDocumentTabBar").toBool()) {
        return;
    }
    static_cast<DocumentTabBar*>(tabBar)->refreshTheme();
}

DocumentTabsController::DocumentTabsController(
    DocumentWorkspace* workspace,
    ConversationController* conversations,
    QMainWindow* window,
    QWidget* tabParent,
    QObject* parent)
    : QObject(parent)
    , m_workspace(workspace)
    , m_conversations(conversations)
    , m_window(window)
    , m_tabStrip(new QWidget(tabParent))
    , m_tabs(new DocumentTabBar(m_tabStrip))
    , m_newTabButton(new QToolButton(m_tabStrip))
    , m_overflowButton(new QToolButton(m_tabStrip))
    , m_overflowMenu(new QMenu(m_overflowButton))
    , m_dock(new QDockWidget(tr("打开的标签"), window))
    , m_list(new ClosableListWidget(m_dock))
{
    setObjectName(QStringLiteral("DocumentTabsController"));
    m_tabStrip->setObjectName(
        QStringLiteral("DocumentTabStrip"));
    m_tabStrip->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Preferred);
    auto* tabStripLayout = new QHBoxLayout(m_tabStrip);
    tabStripLayout->setContentsMargins(0, 0, 0, 0);
    tabStripLayout->setSpacing(8);
    tabStripLayout->addWidget(m_tabs);
    tabStripLayout->addWidget(m_overflowButton);

    m_tabs->setObjectName(QStringLiteral("DocumentTabs"));
    m_tabs->setDrawBase(false);
    m_tabs->setDocumentMode(true);
    m_tabs->setExpanding(false);
    m_tabs->setMovable(true);
    m_tabs->setTabsClosable(false);
    m_tabs->setUsesScrollButtons(false);
    m_tabs->setElideMode(Qt::ElideRight);
    m_tabs->setIconSize(QSize(14, 14));
    m_tabs->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tabs->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Preferred);

    m_newTabButton->setObjectName(
        QStringLiteral("DocumentTabsNewButton"));
    m_newTabButton->setAutoRaise(true);
    m_newTabButton->setFixedSize(34, 34);
    m_newTabButton->setIconSize(QSize(16, 16));
    m_newTabButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_newTabButton->setToolTip(tr("新建标签页"));
    m_newTabButton->setAccessibleName(tr("新建标签页"));
    connect(
        m_newTabButton, &QToolButton::clicked,
        this, &DocumentTabsController::newTabRequested);

    m_overflowButton->setObjectName(
        QStringLiteral("DocumentTabsOverflowButton"));
    m_overflowButton->setAutoRaise(true);
    m_overflowButton->setFixedSize(24, 30);
    m_overflowButton->setIconSize(QSize(14, 14));
    m_overflowButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_overflowButton->setPopupMode(
        QToolButton::InstantPopup);
    m_overflowButton->setToolTip(tr("显示全部标签页"));
    m_overflowButton->setAccessibleName(tr("显示全部标签页"));
    m_overflowButton->setMenu(m_overflowMenu);
    m_overflowButton->hide();

    m_overflowMenu->setObjectName(
        QStringLiteral("DocumentTabsOverflowMenu"));

    m_dock->setObjectName(QStringLiteral("OpenDocumentsDock"));
    m_dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_dock->setFeatures(
        QDockWidget::DockWidgetClosable
        | QDockWidget::DockWidgetMovable
        | QDockWidget::DockWidgetFloatable);
    m_dock->setMinimumWidth(190);
    hideDockTitleBar(m_dock);
    m_list->setObjectName(QStringLiteral("OpenDocumentsList"));
    m_list->setIconSize(QSize(14, 14));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setUniformItemSizes(true);
    m_list->setSpacing(0);
    m_list->setCloseHandler([this](int row) {
        emit closeRequested(row);
    });
    m_list->setAlwaysShowClose(true);
    m_list->setContextMenuHandler(
        [this](int row, const QPoint& globalPosition) {
            showOpenDocumentsContextMenu(row, globalPosition);
        });
    m_dock->setWidget(m_list);
    window->addDockWidget(Qt::RightDockWidgetArea, m_dock);

    connect(m_tabs, &QTabBar::currentChanged, this, [this](int index) {
        if (!m_rebuildingTabs && index >= 0) {
            const int workspaceIndex =
                workspaceIndexForVisible(index);
            if (workspaceIndex >= 0) {
                emit activateRequested(workspaceIndex);
            }
        }
    });
    connect(m_tabs, &QTabBar::tabMoved, this, [this](int from, int to) {
        const int workspaceFrom =
            workspaceIndexForVisible(from);
        const int workspaceTo =
            workspaceIndexForVisible(to);
        if (workspaceFrom < 0 || workspaceTo < 0) {
            return;
        }
        m_workspace->move(workspaceFrom, workspaceTo);
        rebuildVisibleTabs(m_workspace->currentIndex());
        refreshOpenDocuments();
        emit reordered();
    });
    connect(m_tabs, &QTabBar::customContextMenuRequested,
            this, &DocumentTabsController::showTabContextMenu);
    connect(m_list, &QListWidget::currentRowChanged,
            this, [this](int row) {
                if (!m_refreshing && row >= 0
                    && row < m_workspace->count()) {
                    selectTab(row);
                }
            });
    connect(m_dock, &QDockWidget::visibilityChanged,
            this, &DocumentTabsController::visibilityChanged);
    connect(m_overflowMenu, &QMenu::aboutToShow,
            this, &DocumentTabsController::rebuildOverflowMenu);
    refreshIcons();
}

QTabBar* DocumentTabsController::tabBar() const
{
    return m_tabs;
}

QWidget* DocumentTabsController::tabStrip() const
{
    return m_tabStrip;
}

QToolButton* DocumentTabsController::newTabButton() const
{
    return m_newTabButton;
}

QToolButton* DocumentTabsController::overflowButton() const
{
    return m_overflowButton;
}

void DocumentTabsController::setAvailableWidth(int width)
{
    width = qMax(0, width);
    if (m_availableWidth == width) {
        return;
    }
    m_availableWidth = width;
    rebuildVisibleTabs();
}

void DocumentTabsController::setHiddenTabIds(
    const QSet<quint64>& tabIds)
{
    if (m_hiddenTabIds == tabIds) {
        return;
    }
    m_hiddenTabIds = tabIds;
    rebuildVisibleTabs();
}

QDockWidget* DocumentTabsController::openDocumentsDock() const
{
    return m_dock;
}

void DocumentTabsController::addTab(int index)
{
    Q_UNUSED(index)
    rebuildVisibleTabs();
}

void DocumentTabsController::removeTab(int index)
{
    Q_UNUSED(index)
    rebuildVisibleTabs();
}

void DocumentTabsController::updateTab(int index)
{
    const DocumentWorkspace::Tab* tab = m_workspace->at(index);
    if (!tab || index < 0 || index >= m_workspace->count()) {
        return;
    }
    const int visibleIndex =
        visibleIndexForWorkspace(index);
    if (visibleIndex < 0
        && index == m_workspace->currentIndex()) {
        rebuildVisibleTabs(index);
        return;
    }
    if (visibleIndex < 0) {
        refreshOpenDocuments();
        return;
    }
    const QString title = tab->title.isEmpty()
        ? tr("未命名.md") : tab->title;
    m_tabs->setTabText(
        visibleIndex,
        tab->dirty ? title + QStringLiteral(" *") : title);
    m_tabs->setTabToolTip(
        visibleIndex, tabToolTip(*tab));
    if (tab->closeButton) {
        static_cast<DocumentTabCloseButton*>(
            tab->closeButton.data())->setDirty(tab->dirty);
    }
    refreshOpenDocuments();
}

void DocumentTabsController::refreshTabs()
{
    rebuildVisibleTabs();
}

int DocumentTabsController::visibleIndexForWorkspace(
    int index) const
{
    return m_visibleWorkspaceIndices.indexOf(index);
}

int DocumentTabsController::workspaceIndexForVisible(
    int index) const
{
    return index >= 0 && index < m_visibleWorkspaceIndices.size()
        ? m_visibleWorkspaceIndices.at(index) : -1;
}

void DocumentTabsController::rebuildVisibleTabs(int preferredIndex)
{
    if (m_rebuildingTabs) {
        return;
    }
    m_rebuildingTabs = true;

    const QIcon closeIcon = themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12);
    const QIcon unsavedIcon = unsavedIndicatorIcon(12);
    const int workspaceCount = m_workspace->count();
    QVector<int> availableIndices;
    availableIndices.reserve(workspaceCount);
    for (int index = 0; index < workspaceCount; ++index) {
        const DocumentWorkspace::Tab* tab = m_workspace->at(index);
        if (tab && !m_hiddenTabIds.contains(tab->id)) {
            availableIndices.append(index);
        }
    }
    int activeIndex = preferredIndex >= 0
        ? preferredIndex : m_workspace->currentIndex();
    if (!availableIndices.contains(activeIndex)) {
        activeIndex = availableIndices.isEmpty()
            ? -1 : availableIndices.first();
    }
    if (availableIndices.isEmpty()) {
        const QSignalBlocker blocker(m_tabs);
        while (m_tabs->count() > 0) {
            m_tabs->removeTab(m_tabs->count() - 1);
        }
        m_visibleWorkspaceIndices.clear();
        m_overflowButton->hide();
        m_tabs->setFixedWidth(0);
        m_tabStrip->setFixedWidth(0);
        m_rebuildingTabs = false;
        refreshIcons();
        return;
    }

    QVector<int> tabWidths;
    tabWidths.reserve(workspaceCount);
    int totalTabWidth = 0;
    const QFontMetrics metrics(m_tabs->font());
    for (int index = 0; index < workspaceCount; ++index) {
        const DocumentWorkspace::Tab* tab = m_workspace->at(index);
        if (!tab || m_hiddenTabIds.contains(tab->id)) {
            tabWidths.append(0);
            continue;
        }
        const QString title = tab && !tab->title.isEmpty()
            ? tab->title : tr("未命名.md");
        const int width = qBound(
            kMinTabWidth,
            metrics.horizontalAdvance(title + QStringLiteral(" *"))
                + kTabChromeWidth,
            kMaxTabWidth);
        tabWidths.append(width);
        totalTabWidth += width;
    }

    const int stripLimit =
        m_availableWidth > 0 ? m_availableWidth
                             : kDefaultTabStripWidth;
    const bool needsOverflow =
        availableIndices.size() > 1 && totalTabWidth > stripLimit;
    QVector<int> visibleIndices;
    if (!needsOverflow) {
        visibleIndices = availableIndices;
    } else {
        const int tabBudget = qMax(
            0,
            stripLimit - kOverflowButtonGap
                - kOverflowButtonWidth);
        visibleIndices.append(activeIndex);
        int usedWidth = tabWidths.at(activeIndex);

        for (int index = activeIndex - 1; index >= 0; --index) {
            if (!availableIndices.contains(index)) {
                continue;
            }
            if (usedWidth + tabWidths.at(index) > tabBudget) {
                break;
            }
            usedWidth += tabWidths.at(index);
            visibleIndices.prepend(index);
        }
        for (int index = activeIndex + 1;
             index < workspaceCount; ++index) {
            if (!availableIndices.contains(index)) {
                continue;
            }
            if (usedWidth + tabWidths.at(index) > tabBudget) {
                break;
            }
            usedWidth += tabWidths.at(index);
            visibleIndices.append(index);
        }
    }

    for (int index = 0; index < workspaceCount; ++index) {
        if (DocumentWorkspace::Tab* tab = m_workspace->at(index)) {
            tab->closeButton = nullptr;
        }
    }

    {
        const QSignalBlocker blocker(m_tabs);
        while (m_tabs->count() > 0) {
            m_tabs->removeTab(m_tabs->count() - 1);
        }
        m_visibleWorkspaceIndices = visibleIndices;
        for (int workspaceIndex : visibleIndices) {
            DocumentWorkspace::Tab* tab =
                m_workspace->at(workspaceIndex);
            if (!tab) {
                continue;
            }
            const int visibleIndex = m_tabs->addTab(tab->title);
            auto* closeButton = new DocumentTabCloseButton(m_tabs);
            closeButton->setObjectName(
                QStringLiteral("TabCloseButton"));
            closeButton->setState(
                tab->dirty, closeIcon, unsavedIcon,
                tr("关闭标签页"), tr("有未保存的修改"));
            m_tabs->setTabButton(
                visibleIndex, QTabBar::RightSide,
                closeButton);
            tab->closeButton = closeButton;
            connect(closeButton, &QToolButton::clicked,
                    this, [this, tab] {
                const int currentIndex =
                    m_workspace->indexOf(tab);
                if (currentIndex >= 0) {
                    emit closeRequested(currentIndex);
                }
            });
        }
        m_tabs->setCurrentIndex(
            visibleIndexForWorkspace(activeIndex));
    }

    const bool hasOverflow =
        visibleIndices.size() < availableIndices.size();
    m_overflowButton->setVisible(hasOverflow);
    const int overflowCost = hasOverflow
        ? kOverflowButtonGap + kOverflowButtonWidth
        : 0;
    int tabWidth = qMax(0, m_tabs->sizeHint().width());
    for (int index = 0; index < m_tabs->count(); ++index) {
        tabWidth = qMax(
            tabWidth,
            m_tabs->tabRect(index).right() + 9);
    }
    if (m_availableWidth > 0) {
        tabWidth = qMin(
            tabWidth,
            qMax(0, m_availableWidth - overflowCost));
    }
    m_tabs->setFixedWidth(tabWidth);
    m_tabStrip->setFixedWidth(
        m_availableWidth > 0
            ? qMin(
                  tabWidth + overflowCost,
                  m_availableWidth)
            : tabWidth + overflowCost);

    m_rebuildingTabs = false;
    refreshIcons();
}

void DocumentTabsController::refreshIcons()
{
    static_cast<DocumentTabBar*>(m_tabs)->refreshTheme();
    const QIcon markdownIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);
    const QIcon documentIcon = themedIcon(
        QStringLiteral("ic_fluent_document_20_regular"), 14);
    const QIcon imageIcon = themedIcon(
        QStringLiteral("ic_fluent_image_20_regular"), 14);
    m_newTabButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_add_20_regular"), 16));
    const QIcon aiIcon = themedIcon(
        QStringLiteral("ic_fluent_sparkle_20_regular"), 14);
    const QIcon graphIcon = themedIcon(
        QStringLiteral("ic_fluent_flowchart_20_regular"), 14);
    const QIcon extensionsIcon = themedIcon(
        QStringLiteral("ic_fluent_puzzle_piece_20_regular"), 14);
    const QIcon settingsIcon = themedIcon(
        QStringLiteral("ic_fluent_settings_20_regular"), 14);
    const QIcon closeIcon = themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12);
    const QIcon unsavedIcon = unsavedIndicatorIcon(12);
    m_list->setCloseIcon(closeIcon);
    auto iconForTab = [&](const DocumentWorkspace::Tab& tab) {
        return
            tab.type == DocumentWorkspace::Type::AiConversation
                ? aiIcon
                : (tab.type == DocumentWorkspace::Type::Settings
                       ? settingsIcon
                       : (tab.type
                                  == DocumentWorkspace::Type::AiExtensions
                              ? extensionsIcon
                       : (tab.type
                                  == DocumentWorkspace::Type::RelationshipGraph
                              ? graphIcon
                       : (tab.type
                                  == DocumentWorkspace::Type::Markdown
                              ? markdownIcon
                              : (tab.type
                                         == DocumentWorkspace::Type::Image
                                     ? imageIcon : documentIcon)))));
    };
    for (int visibleIndex = 0;
         visibleIndex < m_visibleWorkspaceIndices.size();
         ++visibleIndex) {
        const int workspaceIndex =
            m_visibleWorkspaceIndices.at(visibleIndex);
        DocumentWorkspace::Tab* tab =
            m_workspace->at(workspaceIndex);
        if (!tab) {
            continue;
        }
        m_tabs->setTabIcon(
            visibleIndex, iconForTab(*tab));
        const QString title = tab->title.isEmpty()
            ? tr("未命名.md") : tab->title;
        m_tabs->setTabText(
            visibleIndex,
            tab->dirty ? title + QStringLiteral(" *") : title);
        m_tabs->setTabToolTip(
            visibleIndex, tabToolTip(*tab));
        if (tab->closeButton) {
            auto* closeButton =
                static_cast<DocumentTabCloseButton*>(
                    tab->closeButton.data());
            closeButton->setIcons(closeIcon, unsavedIcon);
            closeButton->setDirty(tab->dirty);
        }
    }
    if (m_visibleWorkspaceIndices.isEmpty()) {
        m_overflowButton->hide();
        m_tabs->setFixedWidth(0);
        m_tabStrip->setFixedWidth(0);
        refreshOpenDocuments();
        return;
    }
    m_overflowButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_chevron_down_20_regular"), 14));
    int tabWidth = qMax(0, m_tabs->sizeHint().width());
    for (int index = 0; index < m_tabs->count(); ++index) {
        tabWidth = qMax(
            tabWidth,
            m_tabs->tabRect(index).right() + 9);
    }
    m_tabs->setFixedWidth(tabWidth);
    const bool hasOverflow =
        m_visibleWorkspaceIndices.size()
        < m_workspace->count() - m_hiddenTabIds.size();
    const int overflowCost = hasOverflow
        ? kOverflowButtonGap + kOverflowButtonWidth
        : 0;
    if (m_availableWidth > 0) {
        tabWidth = qMin(
            tabWidth,
            qMax(0, m_availableWidth - overflowCost));
    }
    m_tabStrip->setFixedWidth(
        m_availableWidth > 0
            ? qMin(
                  tabWidth + overflowCost,
                  m_availableWidth)
            : tabWidth + overflowCost);
    refreshOpenDocuments();
}

void DocumentTabsController::rebuildOverflowMenu()
{
    m_overflowMenu->clear();
    const QIcon markdownIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);
    const QIcon documentIcon = themedIcon(
        QStringLiteral("ic_fluent_document_20_regular"), 14);
    const QIcon imageIcon = themedIcon(
        QStringLiteral("ic_fluent_image_20_regular"), 14);
    const QIcon aiIcon = themedIcon(
        QStringLiteral("ic_fluent_sparkle_20_regular"), 14);
    const QIcon graphIcon = themedIcon(
        QStringLiteral("ic_fluent_flowchart_20_regular"), 14);
    const QIcon extensionsIcon = themedIcon(
        QStringLiteral("ic_fluent_puzzle_piece_20_regular"), 14);
    const QIcon settingsIcon = themedIcon(
        QStringLiteral("ic_fluent_settings_20_regular"), 14);
    const QIcon closeIcon = themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12);
    for (int index = 0; index < m_workspace->count(); ++index) {
        const DocumentWorkspace::Tab* tab =
            m_workspace->at(index);
        if (!tab) {
            continue;
        }
        const QIcon icon =
            tab->type == DocumentWorkspace::Type::AiConversation
            ? aiIcon
            : (tab->type == DocumentWorkspace::Type::Settings
                   ? settingsIcon
                   : (tab->type
                              == DocumentWorkspace::Type::AiExtensions
                          ? extensionsIcon
                   : (tab->type
                              == DocumentWorkspace::Type::RelationshipGraph
                          ? graphIcon
                   : (tab->type == DocumentWorkspace::Type::Markdown
                          ? markdownIcon
                          : (tab->type == DocumentWorkspace::Type::Image
                                 ? imageIcon : documentIcon)))));
        const QString title = tab->title.isEmpty()
            ? tr("未命名.md") : tab->title;
        const QString displayTitle =
            tab->dirty ? title + QStringLiteral(" *") : title;
        const OverflowTabMenuButtons buttons = addOverflowTabAction(
            *m_overflowMenu,
            icon,
            displayTitle,
            closeIcon,
            index == m_workspace->currentIndex());
        buttons.select->setProperty("nebulaTabIndex", index);
        buttons.close->setProperty("nebulaTabIndex", index);
        QAction* action =
            m_overflowMenu->actions().constLast();
        connect(action, &QAction::triggered, this,
                [this, index] { selectTab(index); });
        connect(
            buttons.select, &QToolButton::clicked,
            m_overflowMenu, [this, action] {
                m_overflowMenu->close();
                action->trigger();
            });
        connect(
            buttons.close, &QToolButton::clicked,
            this, [this, index] {
                m_overflowMenu->close();
                emit closeRequested(index);
            });
    }
}

void DocumentTabsController::refreshOpenDocuments()
{
    if (m_refreshing) {
        return;
    }
    m_refreshing = true;
    const QSignalBlocker blocker(m_list);
    m_list->clear();
    const QIcon markdownIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);
    const QIcon documentIcon = themedIcon(
        QStringLiteral("ic_fluent_document_20_regular"), 14);
    const QIcon imageIcon = themedIcon(
        QStringLiteral("ic_fluent_image_20_regular"), 14);
    const QIcon aiIcon = themedIcon(
        QStringLiteral("ic_fluent_sparkle_20_regular"), 14);
    const QIcon graphIcon = themedIcon(
        QStringLiteral("ic_fluent_flowchart_20_regular"), 14);
    const QIcon extensionsIcon = themedIcon(
        QStringLiteral("ic_fluent_puzzle_piece_20_regular"), 14);
    const QIcon settingsIcon = themedIcon(
        QStringLiteral("ic_fluent_settings_20_regular"), 14);
    for (int index = 0; index < m_workspace->count(); ++index) {
        const DocumentWorkspace::Tab* tab =
            m_workspace->at(index);
        const bool ai = tab->type
            == DocumentWorkspace::Type::AiConversation;
        const bool settings = tab->type
            == DocumentWorkspace::Type::Settings;
        const bool graph = tab->type
            == DocumentWorkspace::Type::RelationshipGraph;
        const bool extensions = tab->type
            == DocumentWorkspace::Type::AiExtensions;
        auto* item = new QListWidgetItem(
            settings ? settingsIcon
                     : (extensions ? extensionsIcon
                           : (graph ? graphIcon
                           : (ai ? aiIcon
                           : (tab->type
                                      == DocumentWorkspace::Type::Markdown
                                  ? markdownIcon
                                  : (tab->type
                                             == DocumentWorkspace::Type::Image
                                         ? imageIcon : documentIcon))))),
            tab->dirty
                ? tab->title + QStringLiteral(" *")
                : tab->title,
            m_list);
        item->setToolTip(tabToolTip(*tab));
    }
    m_list->setCurrentRow(m_workspace->currentIndex());
    m_refreshing = false;
}

void DocumentTabsController::selectTab(int index, bool notify)
{
    if (index < 0 || index >= m_workspace->count()) {
        return;
    }
    int visibleIndex = visibleIndexForWorkspace(index);
    if (visibleIndex < 0) {
        rebuildVisibleTabs(index);
        visibleIndex = visibleIndexForWorkspace(index);
    }
    if (visibleIndex < 0) {
        return;
    }
    {
        const QSignalBlocker blocker(m_tabs);
        m_tabs->setCurrentIndex(visibleIndex);
    }
    if (notify) {
        emit activateRequested(index);
    }
}

void DocumentTabsController::setOpenDocumentsVisible(bool visible)
{
    m_dock->setVisible(visible);
}

QString DocumentTabsController::tabToolTip(
    const DocumentWorkspace::Tab& tab) const
{
    const QString title = tab.title.isEmpty()
        ? tr("未命名.md") : tab.title;
    if (tab.type == DocumentWorkspace::Type::AiConversation) {
        const Conversation* conversation =
            m_conversations->findById(tab.conversationId);
        return conversation && !conversation->title.isEmpty()
            ? tr("NEBULA AI 对话\n%1").arg(conversation->title)
            : tr("NEBULA AI 对话");
    }
    if (tab.type == DocumentWorkspace::Type::Settings) {
        return tr("程序设置");
    }
    if (tab.type == DocumentWorkspace::Type::RelationshipGraph) {
        return tr("当前笔记两跳关系图谱");
    }
    if (tab.type == DocumentWorkspace::Type::AiExtensions) {
        return tr("管理 Skills 与 MCP 扩展");
    }
    if (DocumentTypes::isEditable(tab.type)) {
        return (tab.filePath.isEmpty()
                    ? tr("%1\n%2\n尚未保存")
                          .arg(title, DocumentTypes::label(tab.type))
                    : tr("%1\n%2")
                          .arg(QDir::toNativeSeparators(tab.filePath),
                               DocumentTypes::label(tab.type)));
    }
    if (DocumentTypes::isReadOnlyFile(tab.type)) {
        return tab.filePath.isEmpty()
            ? tr("%1\n%2\n尚未打开").arg(
                  title, DocumentTypes::label(tab.type))
            : tr("%1\n%2").arg(
                  QDir::toNativeSeparators(tab.filePath),
                  DocumentTypes::label(tab.type));
    }
    return tab.filePath.isEmpty()
        ? tr("%1\n尚未保存").arg(title)
        : QDir::toNativeSeparators(tab.filePath);
}

void DocumentTabsController::showTabContextMenu(
    const QPoint& position)
{
    const int index = targetTabAt(position);
    if (index < 0) {
        return;
    }
    selectTab(index);
    QMenu menu(m_tabs);
    populateTabContextMenu(menu, index);
    menu.exec(m_tabs->mapToGlobal(position));
}

void DocumentTabsController::populateTabContextMenu(
    QMenu& menu, int index)
{
    if (index < 0 || index >= m_workspace->count()) {
        return;
    }
    const DocumentWorkspace::Tab* tab = m_workspace->at(index);
    const QString path =
        tab && (DocumentTypes::isEditable(tab->type)
                || DocumentTypes::isReadOnlyFile(tab->type))
        ? tab->filePath : QString();
    QAction* close = menu.addAction(tr("关闭标签页"));
    QAction* closeAll = menu.addAction(tr("关闭所有标签页"));
    QAction* closeOthers = menu.addAction(tr("关闭其他标签页"));
    QAction* closeLeft = menu.addAction(tr("关闭左侧标签页"));
    QAction* closeRight = menu.addAction(tr("关闭右侧标签页"));
    const int visibleIndex =
        visibleIndexForWorkspace(index);
    closeLeft->setEnabled(visibleIndex > 0);
    closeRight->setEnabled(
        visibleIndex >= 0
        && visibleIndex + 1
            < m_visibleWorkspaceIndices.size());
    closeOthers->setEnabled(
        m_visibleWorkspaceIndices.size() > 1);
    const bool editable =
        tab && DocumentTypes::isEditable(tab->type);
    QAction* moveOther =
        menu.addAction(tr("移动到另一侧视图"));
    moveOther->setObjectName(QStringLiteral("TabMoveToOtherViewAction"));
    moveOther->setEnabled(editable);
    menu.addSeparator();
    QAction* saveAs = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_save_edit_20_regular"), 16),
        tr("另存为..."));
    QAction* exportHtml = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_document_20_regular"), 16),
        tr("导出 HTML..."));
    QAction* exportPdf = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_print_20_regular"), 16),
        tr("导出 PDF..."));
    QAction* exportWord = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_document_20_regular"), 16),
        tr("导出 Word..."));
    saveAs->setObjectName(QStringLiteral("TabSaveAsAction"));
    exportHtml->setObjectName(
        QStringLiteral("TabExportHtmlAction"));
    exportPdf->setObjectName(
        QStringLiteral("TabExportPdfAction"));
    exportWord->setObjectName(
        QStringLiteral("TabExportWordAction"));
    saveAs->setEnabled(editable);
    exportHtml->setEnabled(editable);
    exportPdf->setEnabled(editable);
    exportWord->setEnabled(editable);
    menu.addSeparator();
    QAction* copyPath = menu.addAction(tr("复制路径"));
    QAction* openPath = menu.addAction(tr("打开所在路径"));
    copyPath->setEnabled(!path.isEmpty());
    openPath->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));
    menu.addSeparator();
    QAction* rename = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_rename_20_regular"), 16),
        tr("重命名"));
    rename->setObjectName(QStringLiteral("TabRenameFileAction"));
    rename->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));
    menu.addSeparator();
    QWidgetAction* deleteFile = addDangerAction(
        menu, tr("删除文件"),
        QStringLiteral("TabDeleteFileAction"),
        Nebula::Icons::icon(
            QStringLiteral("ic_fluent_delete_20_regular"),
            16, QColor(QStringLiteral("#F05B62"))));
    deleteFile->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));
    deleteFile->defaultWidget()->setEnabled(
        deleteFile->isEnabled());
    connect(close, &QAction::triggered, this,
            [this, index] { emit closeRequested(index); });
    connect(closeAll, &QAction::triggered,
            this, &DocumentTabsController::closeAllRequested);
    connect(closeOthers, &QAction::triggered, this,
            [this, index] { emit closeOthersRequested(index); });
    connect(closeLeft, &QAction::triggered, this,
            [this, index] { emit closeLeftRequested(index); });
    connect(closeRight, &QAction::triggered, this,
            [this, index] { emit closeRightRequested(index); });
    connect(moveOther, &QAction::triggered, this,
            [this, index] { emit moveToOtherViewRequested(index); });
    connect(saveAs, &QAction::triggered, this,
            [this, index] { emit saveAsRequested(index); });
    connect(exportHtml, &QAction::triggered, this,
            [this, index] { emit exportHtmlRequested(index); });
    connect(exportPdf, &QAction::triggered, this,
            [this, index] { emit exportPdfRequested(index); });
    connect(exportWord, &QAction::triggered, this,
            [this, index] { emit exportWordRequested(index); });
    connect(copyPath, &QAction::triggered, this,
            [path] {
                QApplication::clipboard()->setText(
                    QDir::toNativeSeparators(path));
            });
    connect(openPath, &QAction::triggered, this,
            [this, path] { emit openPathRequested(path); });
    connect(rename, &QAction::triggered, this,
            [this, index] { emit renameFileRequested(index); });
    connect(deleteFile, &QAction::triggered, this,
            [this, index] { emit deleteFileRequested(index); });
}

void DocumentTabsController::showOpenDocumentsContextMenu(
    int row, const QPoint& globalPosition)
{
    if (row < 0 || row >= m_workspace->count()) {
        return;
    }
    selectTab(row);
    const DocumentWorkspace::Tab* tab = m_workspace->at(row);
    const QString path =
        tab && (DocumentTypes::isEditable(tab->type)
                || DocumentTypes::isReadOnlyFile(tab->type))
        ? tab->filePath : QString();
    QMenu menu(m_list);
    QAction* close = menu.addAction(tr("关闭"));
    QAction* closeAll = menu.addAction(tr("关闭全部"));
    QAction* closeOthers = menu.addAction(tr("关闭其他"));
    QAction* closeAbove = menu.addAction(tr("关闭上方"));
    QAction* closeBelow = menu.addAction(tr("关闭下方"));
    closeAbove->setEnabled(row > 0);
    closeBelow->setEnabled(row + 1 < m_workspace->count());
    closeOthers->setEnabled(m_workspace->count() > 1);
    menu.addSeparator();
    QAction* openPath = menu.addAction(tr("打开所在路径"));
    openPath->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));
    connect(close, &QAction::triggered, this,
            [this, row] { emit closeRequested(row); });
    connect(closeAll, &QAction::triggered,
            this, &DocumentTabsController::closeAllRequested);
    connect(closeOthers, &QAction::triggered, this,
            [this, row] { emit closeOthersRequested(row); });
    connect(closeAbove, &QAction::triggered, this,
            [this, row] { emit closeLeftRequested(row); });
    connect(closeBelow, &QAction::triggered, this,
            [this, row] { emit closeRightRequested(row); });
    connect(openPath, &QAction::triggered, this,
            [this, path] { emit openPathRequested(path); });
    menu.exec(globalPosition);
}

int DocumentTabsController::targetTabAt(
    const QPoint& position) const
{
    if (m_workspace->isEmpty()) {
        return -1;
    }
    const int visibleIndex = m_tabs->tabAt(position);
    int index = workspaceIndexForVisible(visibleIndex);
    if (index < 0) {
        index = m_workspace->currentIndex();
    }
    return index >= 0 && index < m_workspace->count()
        ? index : -1;
}
