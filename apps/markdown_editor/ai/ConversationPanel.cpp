#include "ConversationPanel.h"

#include "ConversationController.h"
#include "../ui/ClosableListWidget.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
QIcon themedIcon(const QString& name, int size)
{
    return Nebula::Icons::icon(
        name, size,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8"))));
}
} // namespace

ConversationPanel::ConversationPanel(
    ConversationController* controller,
    QObject* parent)
    : QObject(parent)
    , m_controller(controller)
{
    m_historyWidget = new QWidget;
    m_historyWidget->setObjectName(
        QStringLiteral("AiNavigationPage"));
    auto* historyLayout = new QVBoxLayout(m_historyWidget);
    historyLayout->setContentsMargins(10, 10, 10, 10);
    historyLayout->setSpacing(8);

    m_newConversationButton = new QPushButton(
        tr("新对话"), m_historyWidget);
    m_newConversationButton->setObjectName(
        QStringLiteral("newChatButton"));
    m_newConversationButton->setCursor(Qt::PointingHandCursor);
    historyLayout->addWidget(m_newConversationButton);

    auto* historyLabel =
        new QLabel(tr("最近对话"), m_historyWidget);
    historyLabel->setObjectName(QStringLiteral("sectionLabel"));
    historyLayout->addWidget(historyLabel);

    m_historyList =
        new ClosableListWidget(m_historyWidget);
    m_historyList->setObjectName(QStringLiteral("historyList"));
    m_historyList->setFrameShape(QFrame::NoFrame);
    m_historyList->setHorizontalScrollBarPolicy(
        Qt::ScrollBarAlwaysOff);
    m_historyList->setVerticalScrollBarPolicy(
        Qt::ScrollBarAlwaysOff);
    m_historyList->setWordWrap(false);
    m_historyList->setSpacing(1);
    m_historyList->setUniformItemSizes(true);
    historyLayout->addWidget(m_historyList, 1);

    m_composerWidget = new QFrame;
    m_composerWidget->setObjectName(
        QStringLiteral("AiComposerArea"));
    auto* composerOuter = new QVBoxLayout(m_composerWidget);
    composerOuter->setContentsMargins(18, 8, 18, 14);
    composerOuter->setSpacing(0);

    auto* composer = new QFrame(m_composerWidget);
    composer->setObjectName(QStringLiteral("composerPanel"));
    auto* composerLayout = new QVBoxLayout(composer);
    composerLayout->setContentsMargins(12, 8, 8, 6);
    composerLayout->setSpacing(4);

    m_input = new QPlainTextEdit(composer);
    m_input->setObjectName(QStringLiteral("composerInput"));
    m_input->setPlaceholderText(
        tr("向 Nebula 提问，Enter 发送，Shift+Enter 换行…"));
    m_input->setFrameShape(QFrame::NoFrame);
    m_input->setFixedHeight(58);
    m_input->installEventFilter(this);
    composerLayout->addWidget(m_input);

    auto* bottom = new QHBoxLayout;
    bottom->setSpacing(8);
    bottom->addWidget(new QLabel(
        tr("Enter 发送  ·  Shift+Enter 换行"), composer));
    bottom->addStretch();
    m_sendButton = new QToolButton(composer);
    m_sendButton->setObjectName(QStringLiteral("sendButton"));
    m_sendButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_sendButton->setFixedSize(34, 34);
    m_sendButton->setIconSize(QSize(16, 16));
    bottom->addWidget(m_sendButton);
    composerLayout->addLayout(bottom);
    composerOuter->addWidget(composer);
    m_composerWidget->hide();

    connect(m_newConversationButton, &QPushButton::clicked,
            this, &ConversationPanel::newConversationRequested);
    connect(m_historyList, &QListWidget::currentRowChanged,
            this, [this](int row) {
                if (m_refreshingHistory || row < 0
                    || row >= m_controller->conversations().size()) {
                    return;
                }
                emit conversationSelected(
                    m_controller->conversations().at(row).id);
            });
    m_historyList->setCloseHandler([this](int index) {
        emit deleteConversationRequested(index);
    });
    connect(m_sendButton, &QToolButton::clicked, this, [this] {
        if (m_controller->isBusy()) {
            m_controller->cancel();
        } else {
            emit sendRequested();
        }
    });
    connect(m_controller, &ConversationController::conversationsChanged,
            this, &ConversationPanel::refreshHistory);
    connect(m_controller,
            &ConversationController::currentConversationChanged,
            this, [this](int index) {
                if (!m_refreshingHistory && index >= 0
                    && index < m_historyList->count()) {
                    const QSignalBlocker blocker(m_historyList);
                    m_historyList->setCurrentRow(index);
                }
            });
    connect(m_controller, &ConversationController::busyChanged,
            this, &ConversationPanel::updateBusyState);
    connect(m_controller, &ConversationController::requestFinished,
            this, [this] {
                if (!m_controller->isBusy()) {
                    m_input->setFocus();
                }
            });
    applyTheme();
    refreshHistory();
}

ConversationPanel::~ConversationPanel()
{
    delete m_historyWidget;
    delete m_composerWidget;
}

QWidget* ConversationPanel::historyWidget() const
{
    return m_historyWidget;
}

QWidget* ConversationPanel::composerWidget() const
{
    return m_composerWidget;
}

QString ConversationPanel::inputText() const
{
    return m_input ? m_input->toPlainText() : QString();
}

void ConversationPanel::setInputText(const QString& text)
{
    if (m_input) {
        m_input->setPlainText(text);
        m_input->moveCursor(QTextCursor::End);
    }
}

void ConversationPanel::clearInput()
{
    if (m_input) {
        m_input->clear();
    }
}

void ConversationPanel::focusInput()
{
    if (m_input) {
        m_input->setFocus();
    }
}

void ConversationPanel::applyTheme()
{
    if (m_newConversationButton) {
        m_newConversationButton->setIcon(
            themedIcon(
                QStringLiteral("ic_fluent_add_20_regular"), 16));
    }
    if (m_historyList) {
        m_historyList->setCloseIcon(
            themedIcon(
                QStringLiteral("ic_fluent_dismiss_12_regular"), 12));
    }
    if (m_sendButton) {
        const bool busy = m_controller->isBusy();
        const QColor color = DesignThemeManager::instance()->color(
            busy ? QStringLiteral("appError")
                 : QStringLiteral("appBackground"),
            QColor(busy ? QStringLiteral("#F48771")
                        : QStringLiteral("#0F1217")));
        m_sendButton->setIcon(Nebula::Icons::icon(
            busy
                ? QStringLiteral("ic_fluent_stop_20_regular")
                : QStringLiteral("ic_fluent_send_20_regular"),
            16, color));
    }
}

bool ConversationPanel::eventFilter(
    QObject* watched, QEvent* event)
{
    if (watched == m_input && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if ((keyEvent->key() == Qt::Key_Return
             || keyEvent->key() == Qt::Key_Enter)
            && !(keyEvent->modifiers()
                 & (Qt::ShiftModifier | Qt::ControlModifier))) {
            if (!m_controller->isBusy()) {
                emit sendRequested();
            }
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

void ConversationPanel::refreshHistory()
{
    if (!m_historyList || m_refreshingHistory) {
        return;
    }
    m_refreshingHistory = true;
    const QSignalBlocker blocker(m_historyList);
    m_historyList->clear();
    for (const Conversation& conversation :
         m_controller->conversations()) {
        auto* item = new QListWidgetItem(m_historyList);
        item->setText(conversation.title.trimmed().isEmpty()
                          ? tr("新对话") : conversation.title);
        item->setData(Qt::UserRole, conversation.id);
        item->setToolTip(conversation.title);
        item->setSizeHint(QSize(0, 32));
    }
    const int current = m_controller->currentIndex();
    if (current >= 0 && current < m_historyList->count()) {
        m_historyList->setCurrentRow(current);
    }
    updateBusyState(m_controller->isBusy());
    m_refreshingHistory = false;
}

void ConversationPanel::updateBusyState(bool busy)
{
    if (m_input) {
        m_input->setReadOnly(busy);
    }
    if (m_newConversationButton) {
        m_newConversationButton->setEnabled(!busy);
    }
    if (m_historyList) {
        m_historyList->setEnabled(!busy);
    }
    if (m_sendButton) {
        m_sendButton->setProperty(
            "mode", busy ? QStringLiteral("stop") : QString());
        m_sendButton->setToolTip(
            busy ? tr("停止生成") : tr("发送"));
        m_sendButton->style()->unpolish(m_sendButton);
        m_sendButton->style()->polish(m_sendButton);
        applyTheme();
    }
}
