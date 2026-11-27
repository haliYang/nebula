#include "MainWindow.h"

#include "nebula/chat/ChatTypes.h"
#include "nebula/conversation/ConversationStore.h"
#include "nebula/icons/IconCatalog.h"
#include "nebula/markdown/MarkdownRenderer.h"
#include "nebula/markdown/MarkdownRuntime.h"
#include "nebula/provider/ProviderRuntime.h"
#include "QmlChatFeedAdapter.h"
#include "nebula/theme/widget/DesignThemeManager.h"
#include "nebula/theme/widget/Theme.h"
#include "BackgroundWidget.h"
#include "GraphicsChatView.h"
#include "GraphicsMessageItem.h"
#include "nebula/settings/widget/SettingsDialog.h"

#include <QApplication>
#include <QAbstractButton>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QMessageBox>
#include <QMenu>
#include <QPainter>
#include <QPaintEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QQmlContext>
#include <QQuickWidget>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWindow>
#include <QSvgRenderer>
#include <QStyle>

#include <algorithm>
#include <cmath>
#include <functional>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
// 历史列表的显示数据与业务对象分离，避免 delegate 依赖完整 Conversation。
enum HistoryDataRole {
    HistoryTitleRole = Qt::UserRole + 1,
    HistorySubtitleRole
};

QString sidebarSubtitle(const Conversation& conversation)
{
    const QDateTime local = conversation.updatedAt.toLocalTime();
    const QDate today = QDate::currentDate();
    const QString time = local.date() == today
        ? local.time().toString(QStringLiteral("HH:mm"))
        : local.date().toString(QStringLiteral("MM-dd"));
    return QStringLiteral("%1  ·  %2").arg(
        conversation.model.isEmpty() ? QStringLiteral("未设置模型")
                                     : conversation.model,
        time);
}

QIcon createSendIcon(const QColor& color)
{
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawLine(QPointF(24, 35), QPointF(24, 13));
    painter.drawLine(QPointF(24, 13), QPointF(14, 23));
    painter.drawLine(QPointF(24, 13), QPointF(34, 23));
    return QIcon(pixmap);
}

QIcon createSpinnerIcon(const QColor& color, int phase)
{
    // 用 8 个亮度不同的点模拟旋转进度；只更新 48x48 图标，不触发整窗动画。
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    for (int index = 0; index < 8; ++index) {
        const int distance = (index - phase + 8) % 8;
        QColor dotColor = color;
        dotColor.setAlpha(55 + (7 - distance) * 28);
        painter.setBrush(dotColor);
        constexpr qreal kPi = 3.14159265358979323846;
        const qreal angle = index * kPi / 4.0;
        const QPointF center(
            24 + std::cos(angle) * 11.0,
            24 + std::sin(angle) * 11.0);
        const qreal radius = distance == 0 ? 2.5 : 2.0;
        painter.drawEllipse(center, radius, radius);
    }
    return QIcon(pixmap);
}

QIcon tintedSvgIcon(const QString& resourcePath, const QColor& color)
{
    QSvgRenderer renderer(resourcePath);
    if (!renderer.isValid()) {
        return QIcon();
    }

    // 以 2x 像素生成图标，避免高 DPI 屏幕上的细线发虚；绘制完成后再用
    // SourceIn 把 SVG 中的黑色描边统一替换成当前主题色。
    QPixmap pixmap(40, 40);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter, QRectF(4, 4, 32, 32));
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), color);
    painter.end();
    pixmap.setDevicePixelRatio(2.0);
    return QIcon(pixmap);
}

/**
 * @brief 无边框窗口的可拖动标题栏。
 *
 * 按钮和菜单会自行消费鼠标事件；只有菜单之间的空白区域才启动系统拖动，
 * 双击空白区域则切换最大化/还原状态。
 */
class CodexWindowTitleBar final : public QFrame
{
public:
    explicit CodexWindowTitleBar(QWidget* parent = nullptr)
        : QFrame(parent)
    {
        setObjectName(QStringLiteral("windowChrome"));
    }

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && !childAt(event->pos())) {
            if (QWindow* window = this->window()->windowHandle()) {
                window->startSystemMove();
                event->accept();
                return;
            }
        }
        QFrame::mousePressEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && !childAt(event->pos())) {
            QWidget* topLevel = window();
            if (topLevel->isMaximized()) {
                topLevel->showNormal();
            } else {
                topLevel->showMaximized();
            }
            event->accept();
            return;
        }
        QFrame::mouseDoubleClickEvent(event);
    }
};

class WindowBorderOverlay final : public QWidget
{
public:
    explicit WindowBorderOverlay(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(
            DesignThemeManager::instance()->color(
                QStringLiteral("appBorderStrong"),
                QColor(QStringLiteral("#D5D5D0"))),
            1.0));
        painter.drawRoundedRect(
            QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5),
            12, 12);
    }
};

class ArrowComboBox : public QComboBox
{
public:
    using QComboBox::QComboBox;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        // QSS 覆盖了原生 down-arrow 时，显式补画一个主题色小箭头。
        QComboBox::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(
            DesignThemeManager::instance()->color(
                QStringLiteral("appTextMuted"),
                QColor(QStringLiteral("#929CAD"))),
            1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const qreal centerX = width() - 13;
        const qreal centerY = height() / 2.0 - 1;
        painter.drawLine(QPointF(centerX - 3.5, centerY - 1.5),
                         QPointF(centerX, centerY + 2));
        painter.drawLine(QPointF(centerX, centerY + 2),
                         QPointF(centerX + 3.5, centerY - 1.5));
    }
};

class HistoryItemDelegate : public QStyledItemDelegate
{
public:
    using DeleteHandler = std::function<void(int)>;

    explicit HistoryItemDelegate(
        DeleteHandler handler, QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
        , m_deleteHandler(std::move(handler))
    {
    }

    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override
    {
        Q_UNUSED(option)
        Q_UNUSED(index)
        return QSize(0, 34);
    }

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        // 删除按钮始终位于每项右侧；hover 时用错误色提示破坏性操作。
        DesignThemeManager* theme = DesignThemeManager::instance();
        const QRectF rect = QRectF(option.rect).adjusted(2, 3, -2, -3);
        const bool selected =
            option.state.testFlag(QStyle::State_Selected);
        const bool hovered =
            option.state.testFlag(QStyle::State_MouseOver);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(Qt::transparent, 1));
        painter->setBrush(selected
            ? theme->color(QStringLiteral("appSelected"))
            : hovered
                ? theme->color(QStringLiteral("appHover"))
                : QColor(Qt::transparent));
        painter->drawRoundedRect(rect, 6, 6);

        const QRectF deleteRect = deleteButtonRect(option.rect);
        const qreal textRight = deleteRect.left() - 8;
        QFont titleFont = option.font;
        titleFont.setWeight(QFont::Normal);
        QString bodySize = theme->stringValue(
            QStringLiteral("typography.sizeBody"), QStringLiteral("10pt"));
        bodySize.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
        bool bodySizeOk = false;
        const int bodyPixels = bodySize.trimmed().toInt(&bodySizeOk);
        titleFont.setPixelSize(bodySizeOk ? bodyPixels : 10);
        painter->setFont(titleFont);
        painter->setPen(theme->color(
            QStringLiteral("appText"), QColor(QStringLiteral("#E8EDF5"))));
        const QString title = index.data(HistoryTitleRole).toString();
        const QString clippedTitle = QFontMetricsF(titleFont).elidedText(
            title, Qt::ElideRight, qMax<qreal>(40, textRight - rect.left() - 12));
        painter->drawText(
            QRectF(rect.left() + 10, rect.top(),
                   textRight - rect.left() - 10, rect.height()),
            Qt::AlignLeft | Qt::AlignVCenter, clippedTitle);

        // 删除是低频、破坏性操作，只在当前项悬浮时显示为简洁叉号。
        if (hovered) {
            const QColor iconColor = theme->color(
                hovered ? QStringLiteral("appText")
                        : QStringLiteral("appTextMuted"));
            painter->setPen(QPen(iconColor, 1.5, Qt::SolidLine,
                                 Qt::RoundCap, Qt::RoundJoin));
            painter->setBrush(Qt::NoBrush);
            const QRectF closeIcon = deleteRect.adjusted(8, 8, -8, -8);
            painter->drawLine(closeIcon.topLeft(), closeIcon.bottomRight());
            painter->drawLine(closeIcon.topRight(), closeIcon.bottomLeft());
        }
        painter->restore();
    }

    bool editorEvent(QEvent* event,
                     QAbstractItemModel* model,
                     const QStyleOptionViewItem& option,
                     const QModelIndex& index) override
    {
        // 仅在删除图标矩形内消费鼠标事件，正文区域继续交给列表选择处理。
        if (event->type() == QEvent::MouseButtonRelease) {
            auto* mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::LeftButton
                && deleteButtonRect(option.rect).contains(mouseEvent->pos())) {
                if (m_deleteHandler) {
                    m_deleteHandler(index.row());
                }
                return true;
            }
        }
        return QStyledItemDelegate::editorEvent(event, model, option, index);
    }

private:
    QRectF deleteButtonRect(const QRect& itemRect) const
    {
        return QRectF(itemRect.right() - 31, itemRect.top() + 5, 24, 24);
    }

    DeleteHandler m_deleteHandler;
};
}

MainWindow::MainWindow(const QString& conversationFile, QWidget* parent)
    : QMainWindow(parent)
    , m_backgroundRoot(nullptr)
    , m_sidebar(nullptr)
    , m_windowBorderOverlay(nullptr)
    , m_workspaceStack(nullptr)
    , m_chatWorkspace(nullptr)
    , m_settingsPage(nullptr)
    , m_messageRow(nullptr)
    , m_messageColumn(nullptr)
    , m_messageScroll(nullptr)
    , m_splitter(nullptr)
    , m_sidebarToggle(nullptr)
    , m_backButton(nullptr)
    , m_forwardButton(nullptr)
    , m_minimizeButton(nullptr)
    , m_maximizeButton(nullptr)
    , m_closeButton(nullptr)
    , m_store(new ConversationStore(conversationFile))
    , m_client(new ProviderRuntime(
          QCoreApplication::applicationDirPath(), this))
    , m_markdownRuntime(new MarkdownRuntime(
          QCoreApplication::applicationDirPath(), this))
    , m_transition(nullptr)
    , m_markdownStack(nullptr)
    , m_qmlFeedView(nullptr)
    , m_qmlFeedAdapter(nullptr)
{
    setWindowTitle(QStringLiteral("Nebula Chat"));
    // 标题栏、菜单和窗口按钮统一由应用绘制，避免 Windows 原生标题栏与
    // Codex 风格顶部工具栏形成两套视觉层级。
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint
                   | Qt::WindowMinMaxButtonsHint);
    resize(1254, 840);
    setMinimumSize(980, 640);

    // 发送按钮的旋转状态使用轻量 QIcon 帧，不启动额外工作线程。
    m_spinnerTimer = new QTimer(this);
    m_spinnerTimer->setInterval(85);
    connect(m_spinnerTimer, &QTimer::timeout,
        this, &MainWindow::updateSpinnerIcon);

    // 一个 SSE 数据包可能包含多个 token。QML 每收到一次内容就完整解析
    // Markdown，如果直接跟随 contentDelta 会把主线程压满。这里只保存最新
    // 消息快照，并以约 20 FPS 合并刷新；网络信号本身仍可立即处理。
    m_qmlFeedUpdateTimer = new QTimer(this);
    m_qmlFeedUpdateTimer->setSingleShot(true);
    m_qmlFeedUpdateTimer->setInterval(50);
    connect(m_qmlFeedUpdateTimer, &QTimer::timeout,
        this, &MainWindow::flushQmlFeedUpdate);
    // 过渡覆盖层由主窗口拥有；关闭窗口时会随父对象自动释放。
    m_transition = new ThemeTransition(this);
    m_transition->setBlurEnabled(false);
    m_transition->setMaskColor(QColor(0, 0, 0, 18));

    buildUi();
    loadData();
    connect(DesignThemeManager::instance(),
        &DesignThemeManager::themeChanged,
        this, &MainWindow::onThemeChanged);
    connect(DesignThemeManager::instance(),
        &DesignThemeManager::styleTemplateChanged,
        this, [this](const QString&, bool) {
            updateThemeUi();
        });
    connect(m_transition, &ThemeTransition::transitionFinished, this,
        [this]() {
            if (m_themeCombo) {
                m_themeCombo->setEnabled(true);
            }
        });

    connect(m_client, &ProviderRuntime::contentDelta,
        this, &MainWindow::onContentDelta);
    connect(m_client, &ProviderRuntime::reasoningDelta,
        this, &MainWindow::onReasoningDelta);
    connect(m_client, &ProviderRuntime::completed,
        this, &MainWindow::onRequestCompleted);
    connect(m_client, &ProviderRuntime::failed,
        this, &MainWindow::onRequestFailed);
    connect(m_client, &ProviderRuntime::canceled,
        this, &MainWindow::onRequestCanceled);

    QTimer::singleShot(80, m_input, [this]() { m_input->setFocus(); });
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_messageRow && event->type() == QEvent::Resize
        && m_messageScroll) {
        m_messageScroll->setGeometry(
            m_messageRow->width() - 10, 0, 10, m_messageRow->height());
        m_messageScroll->raise();
    }
    if (watched == m_input && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Return
            || keyEvent->key() == Qt::Key_Enter) {
            if (!(keyEvent->modifiers() & Qt::ShiftModifier)
                && !(keyEvent->modifiers() & Qt::ControlModifier)) {
                if (!m_client->isBusy()) {
                    sendCurrentInput();
                }
                return true;
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    // 关闭前先取消网络请求并持久化最后一次流式内容。
    m_closing = true;
    if (m_client->isBusy()) {
        m_client->cancel();
    }
    saveConversations();
    QMainWindow::closeEvent(event);
}

void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && m_maximizeButton) {
        updateWindowChromeIcons();
    }
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    if (m_windowBorderOverlay && m_backgroundRoot) {
        m_windowBorderOverlay->setGeometry(m_backgroundRoot->rect());
        m_windowBorderOverlay->raise();
    }
}

#ifdef Q_OS_WIN
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool MainWindow::nativeEvent(
    const QByteArray& eventType, void* message, qintptr* result)
#else
bool MainWindow::nativeEvent(
    const QByteArray& eventType, void* message, long* result)
#endif
{
    Q_UNUSED(eventType)
    MSG* nativeMessage = static_cast<MSG*>(message);
    if (!nativeMessage || !result
        || nativeMessage->message != WM_NCHITTEST
        || isMaximized()) {
        return QMainWindow::nativeEvent(eventType, message, result);
    }

    // FramelessWindowHint 会移除系统边缘，因此手动实现 Windows 命中测试，
    // 保留四边和四角的缩放能力。
    const qreal scale = qMax<qreal>(1.0, devicePixelRatioF());
    const int nativeX = static_cast<short>(LOWORD(nativeMessage->lParam));
    const int nativeY = static_cast<short>(HIWORD(nativeMessage->lParam));
    const QPoint local = mapFromGlobal(QPoint(
        qRound(nativeX / scale), qRound(nativeY / scale)));
    const int border = 7;
    const QRect bounds = rect();
    const bool left = local.x() >= 0 && local.x() < border;
    const bool right = local.x() <= bounds.width()
        && local.x() > bounds.width() - border;
    const bool top = local.y() >= 0 && local.y() < border;
    const bool bottom = local.y() <= bounds.height()
        && local.y() > bounds.height() - border;

    if (top && left) {
        *result = HTTOPLEFT;
    } else if (top && right) {
        *result = HTTOPRIGHT;
    } else if (bottom && left) {
        *result = HTBOTTOMLEFT;
    } else if (bottom && right) {
        *result = HTBOTTOMRIGHT;
    } else if (left) {
        *result = HTLEFT;
    } else if (right) {
        *result = HTRIGHT;
    } else if (top) {
        *result = HTTOP;
    } else if (bottom) {
        *result = HTBOTTOM;
    } else {
        return QMainWindow::nativeEvent(eventType, message, result);
    }
    return true;
}
#endif

void MainWindow::buildUi()
{
    m_backgroundRoot = new BackgroundWidget(this);
    m_backgroundRoot->setObjectName(QStringLiteral("appRoot"));
    setCentralWidget(m_backgroundRoot);

    auto* rootLayout = new QVBoxLayout(m_backgroundRoot);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    rootLayout->addWidget(createWindowChrome());

    m_workspaceStack = new QStackedWidget(m_backgroundRoot);
    m_workspaceStack->setObjectName(QStringLiteral("workspaceStack"));
    m_chatWorkspace = new QWidget(m_workspaceStack);
    m_chatWorkspace->setObjectName(QStringLiteral("chatWorkspace"));
    auto* chatLayout = new QHBoxLayout(m_chatWorkspace);
    chatLayout->setContentsMargins(0, 0, 0, 0);
    chatLayout->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, m_chatWorkspace);
    m_splitter->setObjectName(QStringLiteral("mainSplitter"));
    // 1px 原生分割柄直接作为侧栏与工作区之间的竖线，不再额外留出空白。
    m_splitter->setHandleWidth(1);
    m_splitter->setChildrenCollapsible(false);
    m_sidebar = createSidebar();
    m_splitter->addWidget(m_sidebar);
    m_splitter->addWidget(createConversationPane());
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({m_sidebarWidth, 980});
    chatLayout->addWidget(m_splitter);
    m_workspaceStack->addWidget(m_chatWorkspace);
    rootLayout->addWidget(m_workspaceStack, 1);

    m_windowBorderOverlay = new WindowBorderOverlay(m_backgroundRoot);
    m_windowBorderOverlay->setGeometry(m_backgroundRoot->rect());
    m_windowBorderOverlay->show();
    m_windowBorderOverlay->raise();
}

QWidget* MainWindow::createWindowChrome()
{
    auto* chrome = new CodexWindowTitleBar(m_backgroundRoot);
    chrome->setFixedHeight(32);
    auto* layout = new QHBoxLayout(chrome);
    layout->setContentsMargins(10, 0, 0, 0);
    layout->setSpacing(2);

    auto makeNavigationButton = [chrome](QToolButton*& target,
                                         const QString& tip) {
        target = new QToolButton(chrome);
        target->setObjectName(QStringLiteral("titleBarButton"));
        target->setAutoRaise(true);
        target->setFixedSize(32, 32);
        target->setIconSize(QSize(18, 18));
        target->setToolTip(tip);
        return target;
    };

    makeNavigationButton(m_backButton, QStringLiteral("后退"));
    makeNavigationButton(m_forwardButton, QStringLiteral("前进"));
    makeNavigationButton(m_sidebarToggle, QStringLiteral("收起侧栏"));
    connect(m_backButton, &QToolButton::clicked, this,
        [this]() { navigateHistory(-1); });
    connect(m_forwardButton, &QToolButton::clicked, this,
        [this]() { navigateHistory(1); });
    connect(m_sidebarToggle, &QToolButton::clicked,
        this, &MainWindow::toggleSidebar);
    layout->addWidget(m_backButton);
    layout->addWidget(m_forwardButton);
    layout->addWidget(m_sidebarToggle);
    layout->addSpacing(8);

    auto addMenuButton = [this, chrome, layout](
                             const QString& title, QMenu* menu) {
        auto* button = new QToolButton(chrome);
        button->setObjectName(QStringLiteral("menuBarButton"));
        button->setText(title);
        button->setAutoRaise(true);
        button->setPopupMode(QToolButton::InstantPopup);
        button->setCursor(Qt::PointingHandCursor);
        button->setMenu(menu);
        layout->addWidget(button);
        return button;
    };

    auto* fileMenu = new QMenu(chrome);
    QAction* newAction = fileMenu->addAction(QStringLiteral("新建对话"));
    newAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+N")));
    connect(newAction, &QAction::triggered,
        this, &MainWindow::createConversation);
    QAction* settingsAction =
        fileMenu->addAction(QStringLiteral("设置"));
    settingsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    connect(settingsAction, &QAction::triggered,
        this, &MainWindow::showSettings);
    fileMenu->addSeparator();
    QAction* exitAction = fileMenu->addAction(QStringLiteral("退出"));
    connect(exitAction, &QAction::triggered, this, &QWidget::close);
    addMenuButton(QStringLiteral("文件"), fileMenu);

    auto* editMenu = new QMenu(chrome);
    QAction* copyAction = editMenu->addAction(QStringLiteral("复制"));
    copyAction->setShortcut(QKeySequence::Copy);
    connect(copyAction, &QAction::triggered, this, [this]() {
        if (auto* input = qobject_cast<QPlainTextEdit*>(QApplication::focusWidget())) {
            input->copy();
        } else if (QWidget* focus = QApplication::focusWidget()) {
            if (auto* lineEdit = qobject_cast<QLineEdit*>(focus)) {
                lineEdit->copy();
            }
        }
    });
    QAction* pasteAction = editMenu->addAction(QStringLiteral("粘贴"));
    pasteAction->setShortcut(QKeySequence::Paste);
    connect(pasteAction, &QAction::triggered, this, [this]() {
        if (auto* input = qobject_cast<QPlainTextEdit*>(QApplication::focusWidget())) {
            input->paste();
        } else if (QWidget* focus = QApplication::focusWidget()) {
            if (auto* lineEdit = qobject_cast<QLineEdit*>(focus)) {
                lineEdit->paste();
            }
        }
    });
    addMenuButton(QStringLiteral("编辑"), editMenu);

    auto* viewMenu = new QMenu(chrome);
    QAction* sidebarAction =
        viewMenu->addAction(QStringLiteral("显示/隐藏侧栏"));
    connect(sidebarAction, &QAction::triggered,
        this, &MainWindow::toggleSidebar);
    QAction* fullScreenAction = viewMenu->addAction(QStringLiteral("全屏"));
    fullScreenAction->setShortcut(QKeySequence(Qt::Key_F11));
    connect(fullScreenAction, &QAction::triggered, this, [this]() {
        if (isFullScreen()) {
            showNormal();
        } else {
            showFullScreen();
        }
    });
    QAction* maximizeAction =
        viewMenu->addAction(QStringLiteral("最大化/还原"));
    connect(maximizeAction, &QAction::triggered,
        this, &MainWindow::toggleMaximized);
    addMenuButton(QStringLiteral("视图"), viewMenu);

    auto* helpMenu = new QMenu(chrome);
    QAction* aboutAction = helpMenu->addAction(QStringLiteral("关于 Nebula"));
    connect(aboutAction, &QAction::triggered, this, [this]() {
        QMessageBox::about(this, QStringLiteral("关于 Nebula"),
            QStringLiteral("Nebula Chat\n基于 Qt、C++ 与插件架构的 AI 对话工作区。"));
    });
    addMenuButton(QStringLiteral("帮助"), helpMenu);

    layout->addStretch(1);

    auto makeWindowButton = [this, chrome](QToolButton*& target,
                                           const QString& objectName,
                                           const QString& tip) {
        target = new QToolButton(chrome);
        target->setObjectName(objectName);
        target->setAutoRaise(true);
        target->setFixedSize(34, 32); 
        target->setIconSize(QSize(15, 15));
        target->setToolTip(tip);
        return target;
    };
    makeWindowButton(m_minimizeButton,
        QStringLiteral("windowControlButton"), QStringLiteral("最小化"));
    makeWindowButton(m_maximizeButton,
        QStringLiteral("windowControlButton"), QStringLiteral("最大化"));
    makeWindowButton(m_closeButton,
        QStringLiteral("windowCloseButton"), QStringLiteral("关闭"));
    connect(m_minimizeButton, &QToolButton::clicked,
        this, &QWidget::showMinimized);
    connect(m_maximizeButton, &QToolButton::clicked,
        this, &MainWindow::toggleMaximized);
    connect(m_closeButton, &QToolButton::clicked,
        this, &QWidget::close);
    layout->addWidget(m_minimizeButton);
    layout->addWidget(m_maximizeButton);
    layout->addWidget(m_closeButton);

    updateWindowChromeIcons();
    updateNavigationButtons();
    return chrome;
}

void MainWindow::updateWindowChromeIcons()
{
    if (!m_backButton) {
        return;
    }
    DesignThemeManager* theme = DesignThemeManager::instance();
    const QColor foreground = theme->color(
        QStringLiteral("appTextMuted"), QColor(QStringLiteral("#6F6F6F")));
    const QColor strong = theme->color(
        QStringLiteral("appText"), QColor(QStringLiteral("#1F1F1F")));
    m_backButton->setIcon(tintedSvgIcon(
        QStringLiteral(":/icons/chevron-left.svg"), foreground));
    m_forwardButton->setIcon(tintedSvgIcon(
        QStringLiteral(":/icons/chevron-right.svg"), foreground));
    m_sidebarToggle->setIcon(tintedSvgIcon(
        QStringLiteral(":/icons/panel-left.svg"), foreground));
    m_minimizeButton->setIcon(tintedSvgIcon(
        QStringLiteral(":/icons/window-minimize.svg"), foreground));
    m_maximizeButton->setIcon(tintedSvgIcon(
        isMaximized() ? QStringLiteral(":/icons/window-restore.svg")
                      : QStringLiteral(":/icons/window-maximize.svg"),
        foreground));
    m_closeButton->setIcon(tintedSvgIcon(
        QStringLiteral(":/icons/window-close.svg"), strong));
    m_maximizeButton->setToolTip(
        isMaximized() ? QStringLiteral("还原") : QStringLiteral("最大化"));
}

void MainWindow::toggleMaximized()
{
    if (isMaximized()) {
        showNormal();
    } else {
        showMaximized();
    }
    updateWindowChromeIcons();
}

void MainWindow::recordNavigation(const QString& conversationId)
{
    if (m_viewHistoryGuard || conversationId.isEmpty()) {
        return;
    }
    while (m_viewHistory.size() > m_viewHistoryIndex + 1) {
        m_viewHistory.removeLast();
    }
    if (m_viewHistory.isEmpty()
        || m_viewHistory.constLast() != conversationId) {
        m_viewHistory.append(conversationId);
        m_viewHistoryIndex = m_viewHistory.size() - 1;
    }
    updateNavigationButtons();
}

void MainWindow::navigateHistory(int offset)
{
    if (m_settingsPage) {
        closeEmbeddedSettings(false);
        return;
    }
    const int targetIndex = m_viewHistoryIndex + offset;
    if (targetIndex < 0 || targetIndex >= m_viewHistory.size()) {
        return;
    }
    const QString targetId = m_viewHistory.at(targetIndex);
    for (int index = 0; index < m_conversations.size(); ++index) {
        if (m_conversations.at(index).id != targetId) {
            continue;
        }
        m_viewHistoryIndex = targetIndex;
        m_viewHistoryGuard = true;
        m_currentIndex = index;
        renderConversation();
        saveConversations();
        m_viewHistoryGuard = false;
        updateNavigationButtons();
        return;
    }
}

void MainWindow::updateNavigationButtons()
{
    if (m_backButton) {
        m_backButton->setEnabled(m_settingsPage != nullptr
                                 || m_viewHistoryIndex > 0);
    }
    if (m_forwardButton) {
        m_forwardButton->setEnabled(
            m_viewHistoryIndex >= 0
            && m_viewHistoryIndex + 1 < m_viewHistory.size());
    }
}

QWidget* MainWindow::createSidebar()
{
    // 侧栏本身不再固定宽度；QSplitter 和折叠按钮负责宽度调整。
    auto* sidebar = new QFrame(this);
    sidebar->setObjectName(QStringLiteral("sidebar"));
    sidebar->setMinimumWidth(190);
    sidebar->setMaximumWidth(420);
    auto* layout = new QVBoxLayout(sidebar);
    layout->setContentsMargins(16, 18, 15, 14);
    layout->setSpacing(12);

    auto* brandRow = new QHBoxLayout;
    brandRow->setSpacing(10);
    m_brandMark = new QLabel(
        DesignThemeManager::instance()->brandGlyph(), sidebar);
    m_brandMark->setObjectName(QStringLiteral("brandMark"));
    m_brandMark->setAlignment(Qt::AlignCenter);
    m_brandMark->setFixedSize(30, 30);
    brandRow->addWidget(m_brandMark);

    auto* brandText = new QVBoxLayout;
    brandText->setSpacing(0);
    auto* brand = new QLabel(QStringLiteral("NEBULA"), sidebar);
    brand->setObjectName(QStringLiteral("brand"));
    brandText->addWidget(brand);
    auto* tagline = new QLabel(QStringLiteral("CHAT WORKSPACE"), sidebar);
    tagline->setObjectName(QStringLiteral("brandTagline"));
    brandText->addWidget(tagline);
    brandRow->addLayout(brandText);
    brandRow->addStretch();
    layout->addLayout(brandRow);
    layout->addSpacing(8);

    m_newChatButton = new QPushButton(QStringLiteral("新对话"), sidebar);
    m_newChatButton->setObjectName(QStringLiteral("newChatButton"));
    m_newChatButton->setCursor(Qt::PointingHandCursor);
    m_newChatButton->setIconSize(QSize(17, 17));
    connect(m_newChatButton, &QPushButton::clicked,
        this, &MainWindow::createConversation);
    layout->addWidget(m_newChatButton);

    auto* historyLabel = new QLabel(QStringLiteral("最近对话"), sidebar);
    historyLabel->setObjectName(QStringLiteral("sectionLabel"));
    layout->addWidget(historyLabel);

    m_historyList = new QListWidget(sidebar);
    m_historyList->setObjectName(QStringLiteral("historyList"));
    m_historyList->setFrameShape(QFrame::NoFrame);
    m_historyList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // 最近对话默认隐藏滚动条，仍可使用鼠标滚轮和触控板滚动。
    m_historyList->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_historyList->setWordWrap(false);
    m_historyList->setSpacing(1);
    m_historyList->setMouseTracking(true);
    // 历史项绘制和删除命中由 delegate 完成，避免 ItemWidget 拦截列表选择。
    m_historyList->setItemDelegate(new HistoryItemDelegate(
        [this](int row) {
            QTimer::singleShot(0, this, [this, row]() {
                deleteConversationAt(row);
            });
        }, m_historyList));
    connect(m_historyList, &QListWidget::currentRowChanged, this,
        [this](int row) {
            if (!m_historyGuard && row >= 0) {
                selectConversation(row);
            }
        });
    layout->addWidget(m_historyList, 1);

    auto* footer = new QFrame(sidebar);
    footer->setObjectName(QStringLiteral("sidebarFooter"));
    auto* footerLayout = new QVBoxLayout(footer);
    footerLayout->setContentsMargins(0, 10, 0, 0);
    footerLayout->setSpacing(8);

    auto* themeLabel = new QLabel(QStringLiteral("界面主题"), sidebar);
    themeLabel->setObjectName(QStringLiteral("sectionLabel"));
    footerLayout->addWidget(themeLabel);

    m_themeCombo = new ArrowComboBox(sidebar);
    m_themeCombo->setObjectName(QStringLiteral("themeCombo"));
    m_themeCombo->setCursor(Qt::PointingHandCursor);
    const QVector<UiThemeDefinition> themes =
        DesignThemeManager::instance()->themes();
    for (const UiThemeDefinition& theme : themes) {
        m_themeCombo->addItem(theme.name, theme.id);
        m_themeCombo->setItemData(
            m_themeCombo->count() - 1, theme.description, Qt::ToolTipRole);
    }
    const int currentThemeIndex = m_themeCombo->findData(
        DesignThemeManager::instance()->currentThemeId());
    if (currentThemeIndex >= 0) {
        m_themeCombo->setCurrentIndex(currentThemeIndex);
    }
    connect(m_themeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, [this](int index) {
            if (m_themeGuard || index < 0) {
                return;
            }
            const QString themeId = m_themeCombo->itemData(index).toString();
            if (themeId == DesignThemeManager::instance()->currentThemeId()) {
                return;
            }
            // 只抓取一次旧画面。主题应用延后到下一帧，避免同步重建 QSS 阻塞
            // 下拉框事件；覆盖层先给出反馈，再逐步显示下方的新主题。
            const QPixmap previousTheme = grab();
            if (m_transition) {
                const QPoint transitionCenter = m_themeCombo->mapTo(
                    this, m_themeCombo->rect().center());
                m_themeCombo->setEnabled(false);
                m_transition->setTransitionSnapshots(
                    previousTheme, QPixmap());
                m_transition->startTransition(
                    transitionCenter,
                    ThemeTransition::AnimationType::Circle,
                    2000);
            }
            // 16ms 让覆盖层先完成 show/paint，同时不引入用户可感知的等待。
            QTimer::singleShot(16, this, [this, themeId]() {
                if (!DesignThemeManager::instance()->selectTheme(themeId)) {
                    m_themeCombo->setToolTip(QStringLiteral("主题加载失败"));
                    if (m_transition) {
                        m_transition->hide();
                    }
                    m_themeCombo->setEnabled(true);
                }
            });
        });
    footerLayout->addWidget(m_themeCombo);

    m_brandStatus = new QLabel(sidebar);
    m_brandStatus->setObjectName(QStringLiteral("connectionSummary"));
    m_brandStatus->setWordWrap(true);
    // 底部只保留主题选择与设置入口，连接详情留在设置页中。
    m_brandStatus->hide();
    m_settingsButton = new QPushButton(QStringLiteral("设置与模型"), sidebar);
    m_settingsButton->setObjectName(QStringLiteral("settingsButton"));
    m_settingsButton->setCursor(Qt::PointingHandCursor);
    m_settingsButton->setIconSize(QSize(17, 17));
    connect(m_settingsButton, &QPushButton::clicked,
        this, &MainWindow::showSettings);
    footerLayout->addWidget(m_settingsButton);
    layout->addWidget(footer);
    updateThemeUi();
    return sidebar;
}

QWidget* MainWindow::createConversationPane()
{
    // 中央区域分为固定标题栏和下方可滚动的 QGraphics 对话区。
    auto* pane = new QFrame(this);
    pane->setObjectName(QStringLiteral("conversationPane"));
    auto* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* topBar = new QFrame(pane);
    topBar->setObjectName(QStringLiteral("topBar"));
    auto* topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(30, 10, 30, 8);
    topLayout->setSpacing(12);

    // 标题栏只保留对话标题、provider 信息和侧栏折叠入口。
    auto* titleBlock = new QVBoxLayout;
    titleBlock->setSpacing(2);
    m_titleLabel = new QLabel(QStringLiteral("新对话"), topBar);
    m_titleLabel->setObjectName(QStringLiteral("chatTitle"));
    titleBlock->addWidget(m_titleLabel);
    m_subtitleLabel = new QLabel(QStringLiteral("新的想法，从这里开始"), topBar);
    m_subtitleLabel->setObjectName(QStringLiteral("chatSubtitle"));
    titleBlock->addWidget(m_subtitleLabel);
    topLayout->addLayout(titleBlock, 1);
    layout->addWidget(topBar);

    auto* line = new QFrame(pane);
    line->setObjectName(QStringLiteral("topDivider"));
    line->setFrameShape(QFrame::HLine);
    line->setFixedHeight(1);
    layout->addWidget(line);

    m_chatView = new GraphicsChatView(pane);
    connect(m_chatView, &GraphicsChatView::retryRequested,
        this, &MainWindow::regenerateLastResponse);
    connect(m_chatView, &GraphicsChatView::suggestionChosen, this,
        [this](const QString& prompt) {
            m_input->setPlainText(prompt);
            m_input->moveCursor(QTextCursor::End);
            m_input->setFocus();
            updateInputHeight();
        });

    // Widget 主窗口中的混合后端只创建一个 QQuickWidget 和一个 QML 引擎，
    // 由 QML ListView 负责消息流。这样不会为每条历史消息创建 Quick 子场景。
    m_markdownStack = new QStackedWidget(pane);
    m_markdownStack->setObjectName(QStringLiteral("markdownSurfaceStack"));
    m_qmlFeedAdapter = new QmlChatFeedAdapter(this);
    m_qmlFeedView = new QQuickWidget(m_markdownStack);
    m_qmlFeedView->setObjectName(QStringLiteral("qmlMarkdownFeed"));
    m_qmlFeedView->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_qmlFeedView->setClearColor(Qt::transparent);
    m_qmlFeedView->rootContext()->setContextProperty(
        QStringLiteral("chatFeed"), m_qmlFeedAdapter);
    m_qmlFeedView->setSource(QUrl(QStringLiteral("qrc:/qml/ChatFeed.qml")));
    connect(m_qmlFeedAdapter, &QmlChatFeedAdapter::regenerateRequested,
        this, &MainWindow::regenerateLastResponse);
    connect(DesignThemeManager::instance(),
        &DesignThemeManager::themeChanged,
        m_qmlFeedAdapter, &QmlChatFeedAdapter::notifyThemeChanged);
    m_markdownStack->addWidget(m_chatView);
    m_markdownStack->addWidget(m_qmlFeedView);

    // 消息容器与输入框共享 900px 宽度；滚动条作为独立覆盖层贴住窗口右缘。
    m_chatView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_messageRow = new QWidget(pane);
    m_messageRow->setObjectName(QStringLiteral("messageRow"));
    auto* messageRowLayout = new QHBoxLayout(m_messageRow);
    messageRowLayout->setContentsMargins(0, 0, 0, 0);
    messageRowLayout->setSpacing(0);
    m_messageColumn = new QWidget(m_messageRow);
    m_messageColumn->setObjectName(QStringLiteral("messageColumn"));
    m_messageColumn->setMaximumWidth(936);
    m_messageColumn->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* messageColumnLayout = new QVBoxLayout(m_messageColumn);
    messageColumnLayout->setContentsMargins(0, 0, 0, 0);
    messageColumnLayout->setSpacing(0);
    messageColumnLayout->addWidget(m_markdownStack);
    messageRowLayout->addStretch(1);
    messageRowLayout->addWidget(m_messageColumn, 100);
    messageRowLayout->addStretch(1);
    m_messageRow->installEventFilter(this);

    m_messageScroll = new QScrollBar(Qt::Vertical, m_messageRow);
    m_messageScroll->setObjectName(QStringLiteral("messageScrollBarWidget"));
    m_messageScroll->setFixedWidth(10);
    m_messageScroll->hide();
    QScrollBar* internalMessageScroll = m_chatView->verticalScrollBar();
    connect(internalMessageScroll, &QScrollBar::rangeChanged,
        this, [this, internalMessageScroll](int minimum, int maximum) {
            if (!m_messageScroll) {
                return;
            }
            m_messageScroll->setRange(minimum, maximum);
            m_messageScroll->setPageStep(internalMessageScroll->pageStep());
            m_messageScroll->setSingleStep(internalMessageScroll->singleStep());
            m_messageScroll->setVisible(
                maximum > minimum && !usesQmlMarkdown());
        });
    connect(internalMessageScroll, &QScrollBar::valueChanged,
        this, [this](int value) {
            if (m_messageScroll) {
                m_messageScroll->setValue(value);
            }
        });
    connect(m_messageScroll, &QScrollBar::valueChanged,
        internalMessageScroll, &QScrollBar::setValue);

    auto* composerArea = new QFrame(pane);
    composerArea->setObjectName(QStringLiteral("composerArea"));
    composerArea->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* composerOuter = new QVBoxLayout(composerArea);
    // 输入框外框与消息正文使用同一 18px 内边距，二者可见宽度完全对齐。
    composerOuter->setContentsMargins(18, 8, 18, 20);
    composerOuter->setSpacing(0);

    auto* composer = new QFrame(composerArea);
    composer->setObjectName(QStringLiteral("composerPanel"));
    auto* composerLayout = new QVBoxLayout(composer);
    composerLayout->setContentsMargins(17, 12, 10, 9);
    composerLayout->setSpacing(4);

    m_input = new QPlainTextEdit(composer);
    m_input->setObjectName(QStringLiteral("composerInput"));
    m_input->setPlaceholderText(
        QStringLiteral("向 Nebula 描述任务，或粘贴代码…"));
    m_input->setFrameShape(QFrame::NoFrame);
    m_input->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_input->setMinimumHeight(52);
    m_input->setMaximumHeight(180);
    m_input->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_input->installEventFilter(this);
    connect(m_input->document(), &QTextDocument::contentsChanged,
        this, &MainWindow::updateInputHeight);
    connect(m_input, &QPlainTextEdit::textChanged,
        this, &MainWindow::updateSendButtonState);
    composerLayout->addWidget(m_input);

    auto* composerBottom = new QHBoxLayout;
    composerBottom->setSpacing(8);
    auto* hint = new QLabel(
        QStringLiteral("Enter 发送  ·  Shift+Enter 换行"), composer);
    hint->setObjectName(QStringLiteral("composerHint"));
    composerBottom->addWidget(hint);
    composerBottom->addStretch();

    m_modelCombo = new ArrowComboBox(composer);
    m_modelCombo->setObjectName(QStringLiteral("modelCombo"));
    m_modelCombo->setEditable(false);
    m_modelCombo->setMinimumWidth(150);
    m_modelCombo->setMaximumWidth(205);
    connect(m_modelCombo, &QComboBox::currentTextChanged, this,
        [this](const QString& text) {
            if (m_modelGuard || text.trimmed().isEmpty()) {
                return;
            }
            Conversation* conversation = currentConversation();
            if (!conversation) {
                return;
            }
            m_config.model = text.trimmed();
            conversation->model = m_config.model;
            conversation->touch();
            saveAppConfig(m_config);
            refreshSidebar();
        });
    composerBottom->addWidget(m_modelCombo);

    m_sendButton = new QToolButton(composer);
    m_sendButton->setObjectName(QStringLiteral("sendButton"));
    m_sendButton->setCursor(Qt::PointingHandCursor);
    m_sendButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_sendButton->setFixedSize(36, 36);
    m_sendButton->setIconSize(QSize(22, 22));
    connect(m_sendButton, &QToolButton::clicked, this, [this]() {
        if (m_client->isBusy()) {
            cancelCurrentRequest();
        } else {
            sendCurrentInput();
        }
    });
    composerBottom->addWidget(m_sendButton);
    composerLayout->addLayout(composerBottom);
    composerOuter->addWidget(composer);

    // 消息视图占满右侧工作区，让滚动条贴在窗口边缘；消息正文仍由
    // GraphicsChatView 在内部按最大宽度居中。输入区域则单独限制为 960px。
    auto* composerRow = new QWidget(pane);
    composerRow->setObjectName(QStringLiteral("composerRow"));
    auto* composerRowLayout = new QHBoxLayout(composerRow);
    composerRowLayout->setContentsMargins(0, 0, 0, 0);
    composerRowLayout->setSpacing(0);
    auto* composerColumn = new QWidget(composerRow);
    composerColumn->setObjectName(QStringLiteral("conversationColumn"));
    composerColumn->setMaximumWidth(936);
    composerColumn->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* composerColumnLayout = new QVBoxLayout(composerColumn);
    composerColumnLayout->setContentsMargins(0, 0, 0, 0);
    composerColumnLayout->setSpacing(0);
    composerColumnLayout->addWidget(composerArea);
    composerRowLayout->addStretch(1);
    composerRowLayout->addWidget(composerColumn, 100);
    composerRowLayout->addStretch(1);

    layout->addWidget(m_messageRow, 1);
    layout->addWidget(composerRow);
    updateInputHeight();
    updateSendButtonState();
    return pane;
}

void MainWindow::loadData()
{
    // 先读取配置，再恢复会话；模型为空时将使用当前服务默认模型。
    m_config = loadAppConfig();
    MarkdownRenderer::setActiveBackend(
        MarkdownRenderer::backendFromId(m_config.markdownRenderer));

    QString error;
    if (!m_store->load(&m_conversations, &error)) {
        QMessageBox::warning(this, QStringLiteral("会话加载失败"), error);
    }
    for (Conversation& conversation : m_conversations) {
        if (conversation.provider.isEmpty()) {
            conversation.provider = m_config.provider;
        }
        if (conversation.model.isEmpty()) {
            conversation.model = m_config.model;
        }
    }
    std::sort(m_conversations.begin(), m_conversations.end(),
        [](const Conversation& left, const Conversation& right) {
            return left.updatedAt > right.updatedAt;
        });

    if (m_conversations.isEmpty()) {
        m_conversations.append(
            Conversation::create(m_config.provider, m_config.model));
    }
    m_currentIndex = 0;
    refreshSidebar();
    renderConversation();
    if (const Conversation* conversation = currentConversation()) {
        recordNavigation(conversation->id);
    }
}

void MainWindow::saveConversations()
{
    // 保存失败时暂存错误到发送按钮 tooltip，避免打断正在进行的输入。
    QString error;
    if (!m_store->save(m_conversations, &error)) {
        m_sendButton->setToolTip(QStringLiteral("保存失败：%1").arg(error));
    }
}

void MainWindow::ensureConversation()
{
    if (m_conversations.isEmpty()) {
        m_conversations.append(
            Conversation::create(m_config.provider, m_config.model));
        m_currentIndex = 0;
    }
    if (m_currentIndex < 0 || m_currentIndex >= m_conversations.size()) {
        m_currentIndex = m_conversations.size() - 1;
    }
}

void MainWindow::createConversation()
{
    // 当前会话已经为空时只聚焦输入框，避免产生多个重复空白会话。
    if (m_client->isBusy()) {
        return;
    }
    ensureConversation();
    Conversation* current = currentConversation();
    if (current && current->isEmpty()) {
        m_input->setFocus();
        return;
    }

    m_conversations.prepend(
        Conversation::create(m_config.provider, m_config.model));
    m_currentIndex = 0;
    refreshSidebar();
    renderConversation();
    if (const Conversation* conversation = currentConversation()) {
        recordNavigation(conversation->id);
    }
    saveConversations();
    m_input->setFocus();
}

void MainWindow::deleteCurrentConversation()
{
    deleteConversationAt(m_currentIndex);
}

void MainWindow::deleteConversationAt(int index)
{
    if (m_client->isBusy()) {
        return;
    }
    ensureConversation();
    if (index < 0 || index >= m_conversations.size()) {
        return;
    }
    const Conversation& conversation = m_conversations.at(index);
    const QString deletedId = conversation.id;

    if (!conversation.messages.isEmpty()) {
        const auto choice = QMessageBox::question(
            this, QStringLiteral("删除对话"),
            QStringLiteral("确定删除“%1”及其全部消息吗？")
                .arg(conversation.title),
            QMessageBox::Cancel | QMessageBox::Yes,
            QMessageBox::Cancel);
        if (choice != QMessageBox::Yes) {
            return;
        }
    }

    // 删除非当前行只需要修正索引；删除当前行才需要重建图形场景。
    const bool removingCurrent = index == m_currentIndex;
    m_conversations.removeAt(index);
    m_viewHistory.removeAll(deletedId);
    m_viewHistoryIndex = qMin(
        m_viewHistoryIndex, m_viewHistory.size() - 1);
    updateNavigationButtons();
    if (m_conversations.isEmpty()) {
        m_conversations.append(
            Conversation::create(m_config.provider, m_config.model));
        m_currentIndex = 0;
    } else if (removingCurrent) {
        m_currentIndex = qMin(index, m_conversations.size() - 1);
    } else if (index < m_currentIndex) {
        --m_currentIndex;
    }
    refreshSidebar();
    if (removingCurrent) {
        renderConversation();
    }
    saveConversations();
}

void MainWindow::refreshSidebar()
{
    // 所有 item 都由 delegate 绘制；这里只同步标题、模型和时间数据。
    m_historyGuard = true;
    m_historyList->clear();
    for (const Conversation& conversation : m_conversations) {
        auto* item = new QListWidgetItem(m_historyList);
        item->setSizeHint(QSize(0, 34));
        item->setData(Qt::UserRole, conversation.id);
        item->setData(HistoryTitleRole, conversation.title.isEmpty()
            ? QStringLiteral("新对话") : conversation.title);
        item->setData(HistorySubtitleRole,
                      sidebarSubtitle(conversation));
        item->setToolTip(conversation.title);
    }
    if (m_currentIndex >= 0 && m_currentIndex < m_historyList->count()) {
        m_historyList->setCurrentRow(m_currentIndex);
    }
    m_historyGuard = false;
}

void MainWindow::renderConversation()
{
    ensureConversation();
    Conversation* conversation = currentConversation();
    if (!conversation) {
        return;
    }

    // 每次切换会话都重建场景，保证消息项的 parent/child 生命周期清晰。
    // QML 混合模式只构建 QML 消息流，避免隐藏的 QGraphicsTextItem 也在
    // 流式阶段重复解析同一份 Markdown。
    const bool qmlNative = usesQmlMarkdown();
    m_chatView->clearMessages();
    int lastMessageIndex = -1;
    for (int index = conversation->messages.size() - 1; index >= 0; --index) {
        if (conversation->messages[index].role != ChatRole::System) {
            lastMessageIndex = index;
            break;
        }
    }

    if (!qmlNative) {
        for (int index = 0; index < conversation->messages.size(); ++index) {
            const ChatMessage& message = conversation->messages[index];
            if (message.role == ChatRole::System) {
                continue;
            }
            GraphicsMessageItem* card = m_chatView->addMessage(message.role);
            card->setContent(message.content);
            card->setReasoning(message.reasoning);
            if (message.error) {
                card->setError(QString());
            }
            card->setRetryVisible(
                index == lastMessageIndex
                && message.role == ChatRole::Assistant);
            card->setStreaming(false);
        }
    }
    m_chatView->setEmptyStateVisible(
        !qmlNative && conversation->messages.isEmpty());
    updateMarkdownSurface();
    refreshQmlFeed();

    updateModelCombo();
    updateHeader();
    setBusyUi(false);
    if (!qmlNative) {
        QTimer::singleShot(0, m_chatView, [this]() {
            m_chatView->scrollToBottom();
        });
    }
}

void MainWindow::selectConversation(int row)
{
    if (m_client->isBusy()) {
        m_historyGuard = true;
        m_historyList->setCurrentRow(m_currentIndex);
        m_historyGuard = false;
        return;
    }
    if (row < 0 || row >= m_conversations.size() || row == m_currentIndex) {
        return;
    }
    m_currentIndex = row;
    renderConversation();
    if (const Conversation* conversation = currentConversation()) {
        recordNavigation(conversation->id);
    }
    saveConversations();
}

void MainWindow::showSettings()
{
    if (m_client->isBusy()) {
        return;
    }
    if (m_settingsPage) {
        m_workspaceStack->setCurrentWidget(m_settingsPage);
        return;
    }

    m_settingsPage = new SettingsDialog(m_config, m_workspaceStack);
    m_settingsPage->setEmbeddedMode(true);
    m_workspaceStack->addWidget(m_settingsPage);
    connect(m_settingsPage, &SettingsDialog::embeddedAccepted,
        this, [this]() {
            if (!m_settingsPage) {
                return;
            }
            const AppConfig selectedConfig = m_settingsPage->config();
            applySettingsConfig(selectedConfig);
            closeEmbeddedSettings(true);
        });
    connect(m_settingsPage, &SettingsDialog::embeddedCanceled,
        this, [this]() { closeEmbeddedSettings(false); });
    m_workspaceStack->setCurrentWidget(m_settingsPage);
    updateNavigationButtons();
}

void MainWindow::closeEmbeddedSettings(bool accepted)
{
    Q_UNUSED(accepted)
    if (!m_settingsPage || !m_workspaceStack) {
        return;
    }
    QWidget* page = m_settingsPage;
    m_settingsPage = nullptr;
    if (m_workspaceStack->indexOf(page) >= 0) {
        m_workspaceStack->removeWidget(page);
    }
    m_workspaceStack->setCurrentWidget(m_chatWorkspace);
    page->deleteLater();
    updateNavigationButtons();
    m_input->setFocus();
}

void MainWindow::applySettingsConfig(const AppConfig& config)
{
    const MarkdownRenderer::Backend previousRenderer =
        MarkdownRenderer::activeBackend();
    m_config = config;
    saveAppConfig(m_config);
    MarkdownRenderer::setActiveBackend(
        MarkdownRenderer::backendFromId(m_config.markdownRenderer));
    if (Conversation* conversation = currentConversation()) {
        conversation->provider = m_config.provider;
        conversation->model = m_config.model;
        conversation->touch();
    }
    updateModelCombo();
    updateHeader();
    refreshSidebar();
    if (MarkdownRenderer::activeBackend() != previousRenderer) {
        renderConversation();
    }
    saveConversations();
}

void MainWindow::sendCurrentInput()
{
    if (m_client->isBusy()) {
        return;
    }
    const QString text = m_input->toPlainText().trimmed();
    if (text.isEmpty()) {
        return;
    }
    if (!ensureRequestConfig()) {
        return;
    }

    ensureConversation();
    // 先固定文本内容再清空输入框，避免异步请求期间用户误以为消息丢失。
    m_input->clear();
    appendUserMessage(text);
    beginAssistantResponse();
}

void MainWindow::beginAssistantResponse()
{
    Conversation* conversation = currentConversation();
    if (!conversation) {
        return;
    }

    // 请求历史只包含用户消息和已完成的助手消息，不包含当前占位回答。
    ChatMessages requestMessages = conversation->messages;
    m_activeAssistantIndex = conversation->messages.size();
    conversation->messages.append(ChatMessage{ChatRole::Assistant});
    conversation->provider = m_config.provider;
    conversation->model = m_modelCombo->currentText().trimmed();
    conversation->touch();
    m_config.model = conversation->model;
    saveAppConfig(m_config);

    if (!usesQmlMarkdown()) {
        m_activeAssistantCard = m_chatView->addMessage(ChatRole::Assistant);
        m_activeAssistantCard->setStreaming(true);
    } else {
        m_activeAssistantCard = nullptr;
    }

    ChatRequest request;
    request.endpoint = normalizedChatEndpoint(m_config.endpoint);
    request.apiKey = m_config.provider == QStringLiteral("ollama")
        ? QString() : effectiveApiKey(m_config);
    request.model = conversation->model;
    request.systemPrompt = m_config.systemPrompt;
    request.messages = requestMessages;
    request.stream = m_config.stream;
    request.temperature = m_config.temperature;
    request.maxTokens = m_config.maxTokens;

    setBusyUi(true);
    refreshQmlFeed();
    if (!usesQmlMarkdown()) {
        m_chatView->setFollowingOutput(true);
        m_chatView->scrollToBottom();
    }
    saveConversations();

    m_client->send(request);
}

void MainWindow::regenerateLastResponse()
{
    // 重新生成保留最后一条用户消息，移除其后的所有助手/错误消息。
    if (m_client->isBusy() || !ensureRequestConfig()) {
        return;
    }
    Conversation* conversation = currentConversation();
    if (!conversation) {
        return;
    }

    int lastUser = -1;
    for (int index = conversation->messages.size() - 1; index >= 0; --index) {
        if (conversation->messages[index].role == ChatRole::User) {
            lastUser = index;
            break;
        }
    }
    if (lastUser < 0) {
        return;
    }
    while (conversation->messages.size() > lastUser + 1) {
        conversation->messages.removeLast();
    }
    renderConversation();
    beginAssistantResponse();
}

void MainWindow::cancelCurrentRequest()
{
    if (m_client->isBusy()) {
        m_client->cancel();
    }
}

bool MainWindow::ensureRequestConfig()
{
    // 在启动请求前集中处理无效 URL、缺失 API Key 和设置跳转。
    QUrl endpoint = normalizedChatEndpoint(m_config.endpoint);
    if (!endpoint.isValid() || endpoint.host().isEmpty()
        || (endpoint.scheme() != QStringLiteral("http")
            && endpoint.scheme() != QStringLiteral("https"))) {
        QMessageBox::warning(this, QStringLiteral("接口未配置"),
            QStringLiteral("请先在“设置与模型”中填写有效的接口地址。"));
        showSettings();
        return false;
    }
    m_config.endpoint = endpoint;

    if (m_config.provider == QStringLiteral("deepseek")
        && effectiveApiKey(m_config).isEmpty()) {
        QMessageBox box(QMessageBox::Warning, QStringLiteral("需要 API Key"),
            QStringLiteral("DeepSeek 请求需要 API Key。也可以设置 "
                           "DEEPSEEK_API_KEY 环境变量后重启应用。"),
            QMessageBox::NoButton, this);
        QAbstractButton* configure = box.addButton(
            QStringLiteral("打开设置"), QMessageBox::ActionRole);
        box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == configure) {
            showSettings();
        }
        return !effectiveApiKey(m_config).isEmpty();
    }
    return true;
}

void MainWindow::appendUserMessage(const QString& text)
{
    Conversation* conversation = currentConversation();
    if (!conversation) {
        return;
    }
    ChatMessage message;
    message.role = ChatRole::User;
    message.content = text;
    conversation->messages.append(message);
    conversation->touch();
    conversation->updateTitleFromFirstMessage();
    if (!usesQmlMarkdown()) {
        m_chatView->addMessage(ChatRole::User, text);
        m_chatView->setEmptyStateVisible(false);
    }
    refreshQmlFeed();
    // 发送后把当前会话提升到最近列表首位，并同步侧栏索引。
    if (m_currentIndex > 0) {
        const Conversation activeConversation = m_conversations.at(m_currentIndex);
        m_conversations.removeAt(m_currentIndex);
        m_conversations.prepend(activeConversation);
        m_currentIndex = 0;
    }
    updateHeader();
    refreshSidebar();
}

void MainWindow::updateModelCombo()
{
    // provider 切换后缓存模型可能不在预设列表，先补入再恢复选中项。
    Conversation* conversation = currentConversation();
    if (!conversation) {
        return;
    }
    m_modelGuard = true;
    m_modelCombo->clear();
    m_modelCombo->addItems(AppPresets::suggestedModels(conversation->provider));
    if (m_modelCombo->findText(conversation->model) < 0) {
        m_modelCombo->addItem(conversation->model);
    }
    const int index = m_modelCombo->findText(conversation->model);
    if (index >= 0) {
        m_modelCombo->setCurrentIndex(index);
    }
    m_modelGuard = false;
}

void MainWindow::updateThemeUi()
{
    // 主题变更可能由 CLI、下拉框或外部代码触发，因此统一通过 id 恢复选中态。
    DesignThemeManager* manager = DesignThemeManager::instance();
    if (m_themeCombo) {
        const QVector<UiThemeDefinition> themes = manager->themes();
        bool needsRebuild = m_themeCombo->count() != themes.size();
        for (int index = 0; !needsRebuild && index < themes.size(); ++index) {
            needsRebuild = m_themeCombo->itemData(index).toString()
                != themes.at(index).id;
        }
        m_themeGuard = true;
        if (needsRebuild) {
            m_themeCombo->clear();
            for (const UiThemeDefinition& theme : themes) {
                m_themeCombo->addItem(theme.name, theme.id);
                m_themeCombo->setItemData(
                    m_themeCombo->count() - 1,
                    theme.description, Qt::ToolTipRole);
            }
        }
        const int index = m_themeCombo->findData(manager->currentThemeId());
        if (index >= 0) {
            m_themeCombo->setCurrentIndex(index);
        }
        m_themeGuard = false;
        m_themeCombo->setToolTip(manager->usesExternalStyleTemplate()
            ? QStringLiteral("%1\n外部样式：%2")
                  .arg(manager->currentThemeName(),
                       manager->styleTemplatePath())
            : manager->currentThemeName());
    }
    if (m_brandMark) {
        m_brandMark->setText(manager->brandGlyph());
    }
    const QColor muted = manager->color(
        QStringLiteral("appTextMuted"), QColor(QStringLiteral("#6F6F6F")));
    if (m_newChatButton) {
        m_newChatButton->setIcon(Nebula::Icons::icon(
            QStringLiteral("ic_fluent_add_20_regular"), 17, muted));
    }
    if (m_settingsButton) {
        m_settingsButton->setIcon(Nebula::Icons::icon(
            QStringLiteral("ic_fluent_settings_20_regular"), 17, muted));
    }
    updateWindowChromeIcons();
}

void MainWindow::updateMarkdownSurface()
{
    if (!m_markdownStack) {
        return;
    }
    const bool qmlNative = usesQmlMarkdown();
    m_markdownStack->setCurrentWidget(
        qmlNative ? static_cast<QWidget*>(m_qmlFeedView)
                  : static_cast<QWidget*>(m_chatView));
    if (m_messageScroll) {
        QScrollBar* internal = m_chatView->verticalScrollBar();
        m_messageScroll->setRange(internal->minimum(), internal->maximum());
        m_messageScroll->setValue(internal->value());
        m_messageScroll->setVisible(
            !qmlNative && internal->maximum() > internal->minimum());
        m_messageScroll->raise();
    }
    if (qmlNative && m_qmlFeedAdapter) {
        m_qmlFeedAdapter->notifyThemeChanged();
    }
}

bool MainWindow::usesQmlMarkdown() const
{
    return MarkdownRenderer::activeBackend()
        == MarkdownRenderer::Backend::QmlNative;
}

void MainWindow::refreshQmlFeed()
{
    // 刷新完整会话时取消尚未执行的增量快照，否则旧定时器可能在新会话
    // 模型重置后再次写入过期消息。
    if (m_qmlFeedUpdateTimer) {
        m_qmlFeedUpdateTimer->stop();
    }
    m_pendingQmlIndex = -1;
    if (!m_qmlFeedAdapter || !usesQmlMarkdown()) {
        return;
    }
    const Conversation* conversation = currentConversation();
    m_qmlFeedAdapter->setMessages(
        conversation ? conversation->messages : ChatMessages(),
        m_activeAssistantIndex);
}

void MainWindow::updateQmlFeedMessage(
    int index, const ChatMessage& message, bool streaming)
{
    // 其他 Markdown 后端完全跳过高成本 QML 模型更新。网络 token 仍会写入
    // 会话模型，并在切换渲染后端时由 refreshQmlFeed() 一次性重建。
    if (!m_qmlFeedAdapter || !usesQmlMarkdown()) {
        return;
    }
    m_pendingQmlIndex = index;
    m_pendingQmlMessage = message;
    m_pendingQmlStreaming = streaming;
    if (!m_qmlFeedUpdateTimer->isActive()) {
        m_qmlFeedUpdateTimer->start();
    }
}

void MainWindow::flushQmlFeedUpdate()
{
    if (m_pendingQmlIndex < 0 || !m_qmlFeedAdapter
        || !usesQmlMarkdown()) {
        m_pendingQmlIndex = -1;
        return;
    }
    const int index = m_pendingQmlIndex;
    const ChatMessage message = m_pendingQmlMessage;
    const bool streaming = m_pendingQmlStreaming;
    m_pendingQmlIndex = -1;
    m_qmlFeedAdapter->updateMessage(index, message, streaming);
}

void MainWindow::onThemeChanged(const QString& themeId)
{
    Q_UNUSED(themeId)
    if (m_backgroundRoot) {
        m_backgroundRoot->refreshFromTheme();
    }
    if (m_windowBorderOverlay) {
        m_windowBorderOverlay->update();
        m_windowBorderOverlay->raise();
    }
    updateMarkdownSurface();
    refreshQmlFeed();
    updateThemeUi();
    updateSendButtonState();
}

void MainWindow::updateHeader()
{
    Conversation* conversation = currentConversation();
    if (!conversation) {
        return;
    }
    m_titleLabel->setText(conversation->title.isEmpty()
        ? QStringLiteral("新对话") : conversation->title);
    m_subtitleLabel->setText(
        AppPresets::providerLabel(conversation->provider));
    updateModelCombo();
    m_brandStatus->setText(QStringLiteral("%1\n%2")
        .arg(AppPresets::providerLabel(m_config.provider),
             m_config.endpoint.host()));
}

void MainWindow::updateInputHeight()
{
    if (m_input->toPlainText().isEmpty()) {
        m_input->setFixedHeight(52);
        return;
    }
    const int documentHeight = static_cast<int>(m_input->document()->size().height());
    m_input->setFixedHeight(qBound(52, documentHeight + 14, 180));
}

void MainWindow::updateSendButtonState()
{
    // 请求中优先显示 spinner；空闲时只有输入非空才启用向上箭头。
    if (m_spinnerTimer->isActive()) {
        m_sendButton->setEnabled(true);
        m_sendButton->setIcon(createSpinnerIcon(
            DesignThemeManager::instance()->color(
                QStringLiteral("appError"),
                QColor(QStringLiteral("#B84343"))),
            m_spinnerPhase));
        m_sendButton->setToolTip(QStringLiteral("中断回复"));
        m_sendButton->setAccessibleName(QStringLiteral("中断回复"));
        return;
    }

    const bool canSend = !m_input->toPlainText().trimmed().isEmpty();
    const QColor color = DesignThemeManager::instance()->color(
        canSend ? QStringLiteral("appBackground")
                : QStringLiteral("appTextFaint"),
        canSend ? QColor(QStringLiteral("#FFFFFF"))
                : QColor(QStringLiteral("#697486")));
    m_sendButton->setIcon(createSendIcon(color));
    m_sendButton->setEnabled(canSend);
    m_sendButton->setToolTip(
        canSend ? QStringLiteral("发送") : QStringLiteral("请输入内容"));
    m_sendButton->setAccessibleName(QStringLiteral("发送"));
}

void MainWindow::updateSpinnerIcon()
{
    // 只轮换图标帧，不重建按钮或触发布局。
    m_spinnerPhase = (m_spinnerPhase + 1) % 8;
    updateSendButtonState();
}

void MainWindow::toggleSidebar()
{
    // 折叠前记住用户拖动后的宽度；展开时恢复该宽度而不是固定值。
    if (!m_sidebar || !m_splitter || !m_sidebarToggle) {
        return;
    }
    if (!m_sidebarCollapsed) {
        m_sidebarWidth = qMax(190, m_sidebar->width());
        m_sidebar->hide();
        m_sidebarCollapsed = true;
        m_sidebarToggle->setToolTip(QStringLiteral("展开侧栏"));
        return;
    }

    m_sidebar->show();
    m_sidebarCollapsed = false;
    m_sidebarToggle->setToolTip(QStringLiteral("收起侧栏"));
    const int available = m_splitter->width();
    const int sidebarWidth = qMin(
        qMax(190, m_sidebarWidth), qMax(190, available - 420));
    m_splitter->setSizes({sidebarWidth, qMax(420, available - sidebarWidth)});
}

void MainWindow::setBusyUi(bool busy)
{
    m_input->setEnabled(!busy);
    // spinner timer 同时充当 UI 的“请求中”状态源，避免额外布尔量分叉。
    if (busy) {
        m_spinnerPhase = 0;
        m_spinnerTimer->start();
    } else {
        m_spinnerTimer->stop();
    }
    m_sendButton->setProperty("mode",
        busy ? QStringLiteral("stop") : QStringLiteral("send"));
    m_sendButton->style()->unpolish(m_sendButton);
    m_sendButton->style()->polish(m_sendButton);
    m_newChatButton->setEnabled(!busy);
    m_settingsButton->setEnabled(!busy);
    m_historyList->setEnabled(!busy);
    m_modelCombo->setEnabled(!busy);
    if (m_qmlFeedAdapter) {
        m_qmlFeedAdapter->setBusy(
            busy, busy ? QStringLiteral("正在回答") : QStringLiteral("就绪"));
    }
    updateSendButtonState();
    if (!busy) {
        m_input->setFocus();
    }
}

void MainWindow::finishRequestUi(const QString& status)
{
    Q_UNUSED(status)
    if (m_activeAssistantCard) {
        m_activeAssistantCard->setStreaming(false);
    }
    m_activeAssistantCard = nullptr;
    m_activeAssistantIndex = -1;
    setBusyUi(false);
    if (m_qmlFeedAdapter) {
        m_qmlFeedAdapter->setBusy(false, status);
    }
    refreshQmlFeed();
    if (Conversation* conversation = currentConversation()) {
        conversation->touch();
        conversation->updateTitleFromFirstMessage();
    }
    refreshSidebar();
    updateHeader();
    saveConversations();
}

void MainWindow::onContentDelta(const QString& text)
{
    // 原始增量只修改模型和当前卡片，Markdown 文档解析由卡片内部节流。
    ChatMessage* message = activeAssistantMessage();
    if (!message) {
        return;
    }
    message->content += text;
    if (m_activeAssistantCard) {
        m_activeAssistantCard->appendContent(text);
    }
    if (const ChatMessage* message = activeAssistantMessage()) {
        updateQmlFeedMessage(m_activeAssistantIndex, *message, true);
    }
}

void MainWindow::onReasoningDelta(const QString& text)
{
    ChatMessage* message = activeAssistantMessage();
    if (!message) {
        return;
    }
    message->reasoning += text;
    if (m_activeAssistantCard) {
        m_activeAssistantCard->appendReasoning(text);
    }
    if (const ChatMessage* message = activeAssistantMessage()) {
        updateQmlFeedMessage(m_activeAssistantIndex, *message, true);
    }
}

void MainWindow::onRequestCompleted(const QString& finishReason)
{
    // completed 先校验是否存在空回答，再统一进入 finishRequestUi。
    ChatMessage* message = activeAssistantMessage();
    if (!message) {
        finishRequestUi(QStringLiteral("响应丢失"));
        return;
    }
    message->finishReason = finishReason;
    if (message->content.trimmed().isEmpty()) {
        message->error = true;
        const QString error = message->reasoning.isEmpty()
            ? QStringLiteral("模型没有返回可显示的回答。")
            : QStringLiteral("模型只返回了思考过程，没有返回最终回答。");
        message->content = error;
        if (m_activeAssistantCard) {
            m_activeAssistantCard->setError(error);
        }
        finishRequestUi(QStringLiteral("回答为空"));
        return;
    }
    finishRequestUi(QStringLiteral("完成"));
}

void MainWindow::onRequestFailed(const QString& messageText)
{
    // 有部分回答时保留内容并追加错误；无内容时直接显示可诊断错误。
    ChatMessage* message = activeAssistantMessage();
    if (!message) {
        return;
    }
    message->error = true;
    if (message->content.trimmed().isEmpty()) {
        message->content = messageText;
    } else {
        message->content += QStringLiteral("\n\n> **请求中断**\n>\n> %1")
            .arg(messageText);
    }
    if (m_activeAssistantCard) {
        m_activeAssistantCard->setError(messageText);
    }
    finishRequestUi(QStringLiteral("请求失败"));
}

void MainWindow::onRequestCanceled()
{
    ChatMessage* message = activeAssistantMessage();
    if (message) {
        message->finishReason = QStringLiteral("canceled");
        if (message->content.trimmed().isEmpty()) {
            message->content = QStringLiteral("已停止生成。");
            if (m_activeAssistantCard) {
                m_activeAssistantCard->setContent(message->content);
            }
        }
    }
    finishRequestUi(QStringLiteral("已停止"));
}

Conversation* MainWindow::currentConversation()
{
    if (m_currentIndex < 0 || m_currentIndex >= m_conversations.size()) {
        return nullptr;
    }
    return &m_conversations[m_currentIndex];
}

const Conversation* MainWindow::currentConversation() const
{
    if (m_currentIndex < 0 || m_currentIndex >= m_conversations.size()) {
        return nullptr;
    }
    return &m_conversations[m_currentIndex];
}

ChatMessage* MainWindow::activeAssistantMessage()
{
    Conversation* conversation = currentConversation();
    if (!conversation || m_activeAssistantIndex < 0
        || m_activeAssistantIndex >= conversation->messages.size()) {
        return nullptr;
    }
    ChatMessage& message = conversation->messages[m_activeAssistantIndex];
    return message.role == ChatRole::Assistant ? &message : nullptr;
}

QString MainWindow::localModelLabel() const
{
    return m_config.model;
}




