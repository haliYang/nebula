#include "FormattingToolBar.h"

#include "../editor/MarkdownEditorCommands.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QAction>
#include <QColor>
#include <QFont>
#include <QKeySequence>

#include <utility>

FormattingToolBar::FormattingToolBar(
    MarkdownEditorCommands* commands,
    std::function<QString()> currentFilePath,
    QWidget* parent)
    : QToolBar(parent)
    , m_commands(commands)
    , m_currentFilePath(std::move(currentFilePath))
{
    setObjectName(QStringLiteral("SourceFormatToolBar"));
    setMovable(false);
    setFloatable(false);
    setIconSize(QSize(16, 16));
    setToolButtonStyle(Qt::ToolButtonIconOnly);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    m_undoAction = new QAction(tr("撤销"), this);
    m_undoAction->setObjectName(QStringLiteral("UndoAction"));
    m_undoAction->setToolTip(tr("撤销 (Ctrl+Z)"));
    m_undoAction->setEnabled(m_commands && m_commands->canUndo());
    bindIcon(m_undoAction,
             QStringLiteral("ic_fluent_arrow_undo_20_regular"));
    connect(m_undoAction, &QAction::triggered,
            m_commands, &MarkdownEditorCommands::undo);
    connect(
        m_commands, &MarkdownEditorCommands::undoAvailableChanged,
        m_undoAction, &QAction::setEnabled);

    m_redoAction = new QAction(tr("重做"), this);
    m_redoAction->setObjectName(QStringLiteral("RedoAction"));
    m_redoAction->setToolTip(tr("重做 (Ctrl+Y)"));
    m_redoAction->setEnabled(m_commands && m_commands->canRedo());
    bindIcon(m_redoAction,
             QStringLiteral("ic_fluent_arrow_redo_20_regular"));
    connect(m_redoAction, &QAction::triggered,
            m_commands, &MarkdownEditorCommands::redo);
    connect(
        m_commands, &MarkdownEditorCommands::redoAvailableChanged,
        m_redoAction, &QAction::setEnabled);

    addAction(m_undoAction);
    addAction(m_redoAction);
    addSeparator();

    m_boldAction = new QAction(tr("B"), this);
    m_boldAction->setToolTip(tr("粗体 (Ctrl+B)"));
    m_boldAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_B));
    QFont boldFont = m_boldAction->font();
    boldFont.setBold(true);
    m_boldAction->setFont(boldFont);
    connect(m_boldAction, &QAction::triggered, this, [this] {
        m_commands->wrapSelection(
            QStringLiteral("**"), QStringLiteral("**"),
            tr("粗体文字"));
    });
    bindIcon(m_boldAction,
             QStringLiteral("ic_fluent_text_bold_20_regular"));

    m_italicAction = new QAction(tr("I"), this);
    m_italicAction->setToolTip(tr("斜体 (Ctrl+I)"));
    m_italicAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
    QFont italicFont = m_italicAction->font();
    italicFont.setItalic(true);
    m_italicAction->setFont(italicFont);
    connect(m_italicAction, &QAction::triggered, this, [this] {
        m_commands->wrapSelection(
            QStringLiteral("*"), QStringLiteral("*"),
            tr("斜体文字"));
    });
    bindIcon(m_italicAction,
             QStringLiteral("ic_fluent_text_italic_20_regular"));

    m_strikeAction = new QAction(tr("S"), this);
    m_strikeAction->setToolTip(tr("删除线"));
    QFont strikeFont = m_strikeAction->font();
    strikeFont.setStrikeOut(true);
    m_strikeAction->setFont(strikeFont);
    connect(m_strikeAction, &QAction::triggered, this, [this] {
        m_commands->wrapSelection(
            QStringLiteral("~~"), QStringLiteral("~~"),
            tr("删除文字"));
    });
    bindIcon(m_strikeAction,
             QStringLiteral("ic_fluent_text_strikethrough_20_regular"));

    m_inlineCodeAction = new QAction(tr("<>"), this);
    m_inlineCodeAction->setToolTip(tr("行内代码 (Ctrl+`)"));
    m_inlineCodeAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::Key_QuoteLeft));
    connect(m_inlineCodeAction, &QAction::triggered, this, [this] {
        m_commands->wrapSelection(
            QStringLiteral("`"), QStringLiteral("`"),
            QStringLiteral("code"));
    });
    bindIcon(m_inlineCodeAction,
             QStringLiteral("ic_fluent_code_20_regular"));

    m_highlightAction = new QAction(tr("高亮"), this);
    m_highlightAction->setObjectName(
        QStringLiteral("HighlightAction"));
    m_highlightAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_H));
    bindIcon(m_highlightAction,
             QStringLiteral("ic_fluent_highlight_20_regular"));
    connect(m_highlightAction, &QAction::triggered,
            m_commands, &MarkdownEditorCommands::applyHighlight);

    addAction(m_boldAction);
    addAction(m_italicAction);
    addAction(m_strikeAction);
    addAction(m_inlineCodeAction);
    addAction(m_highlightAction);
    m_highlightAction->setToolTip(
        tr("高亮所选文字 (Ctrl+Alt+H)"));

    m_linkAction = addIconAction(
        tr("链接"), tr("插入链接 (Ctrl+K)"),
        QStringLiteral("ic_fluent_link_20_regular"));
    m_linkAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_K));
    connect(m_linkAction, &QAction::triggered,
            m_commands, &MarkdownEditorCommands::insertLink);

    m_wikiLinkAction = addIconAction(
        tr("双链"),
        tr("插入知识库双链 (Ctrl+Alt+K)"),
        QStringLiteral(
            "ic_fluent_arrow_bidirectional_left_right_20_regular"));
    m_wikiLinkAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_K));
    connect(m_wikiLinkAction, &QAction::triggered,
            m_commands, &MarkdownEditorCommands::insertWikiLink);

    m_imageAction = addIconAction(
        tr("图片"), tr("插入本地图片 (Ctrl+Shift+I)"),
        QStringLiteral("ic_fluent_image_20_regular"));
    m_imageAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
    connect(m_imageAction, &QAction::triggered, this, [this] {
        m_commands->insertImage(
            m_currentFilePath ? m_currentFilePath() : QString());
    });

    addSeparator();
    for (int level = 1; level <= 3; ++level) {
        QAction* action = addIconAction(
            tr("H%1 标题").arg(level),
            tr("%1 级标题").arg(level),
            QStringLiteral("ic_fluent_text_header_%1_20_regular")
                .arg(level));
        connect(action, &QAction::triggered, this, [this, level] {
            m_commands->applyLinePrefix(
                QString(level, QLatin1Char('#'))
                + QLatin1Char(' '));
        });
        action->setShortcut(
            QKeySequence(Qt::CTRL | (Qt::Key_0 + level)));
        m_headingActions.append(action);
    }
    m_quoteAction = addIconAction(
        tr("引用"), tr("引用"),
        QStringLiteral("ic_fluent_text_quote_20_regular"));
    connect(m_quoteAction, &QAction::triggered, this, [this] {
        m_commands->applyLinePrefix(QStringLiteral("> "));
    });
    m_bulletAction = addIconAction(
        tr("无序列表"), tr("无序列表"),
        QStringLiteral("ic_fluent_text_bullet_list_ltr_20_regular"));
    connect(m_bulletAction, &QAction::triggered, this, [this] {
        m_commands->applyLinePrefix(QStringLiteral("- "));
    });
    m_bulletAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_8));
    m_orderedAction = addIconAction(
        tr("有序列表"), tr("有序列表"),
        QStringLiteral("ic_fluent_text_number_list_ltr_20_regular"));
    connect(m_orderedAction, &QAction::triggered,
            m_commands, &MarkdownEditorCommands::applyNumberedList);
    m_taskAction = addIconAction(
        tr("任务列表"), tr("任务列表"),
        QStringLiteral("ic_fluent_task_list_ltr_20_regular"));
    connect(m_taskAction, &QAction::triggered, this, [this] {
        m_commands->applyLinePrefix(QStringLiteral("- [ ] "));
    });

    addSeparator();
    m_codeBlockAction = addIconAction(
        tr("代码块"), tr("代码块"),
        QStringLiteral("ic_fluent_code_20_regular"));
    connect(m_codeBlockAction, &QAction::triggered,
            m_commands, &MarkdownEditorCommands::insertCodeBlock);
    m_tableAction = addIconAction(
        tr("插入表格"), tr("插入表格"),
        QStringLiteral("ic_fluent_table_20_regular"));
    connect(m_tableAction, &QAction::triggered,
            m_commands, &MarkdownEditorCommands::insertTable);
    m_ruleAction = addIconAction(
        tr("插入分隔线"), tr("插入分隔线"),
        QStringLiteral("ic_fluent_line_horizontal_1_20_regular"));
    connect(m_ruleAction, &QAction::triggered,
            m_commands,
            &MarkdownEditorCommands::insertHorizontalRule);

    addSeparator();
    m_aiDocumentAction = addIconAction(
        tr("AI 处理"), tr("对当前文档或选区应用 Skill"),
        QStringLiteral("ic_fluent_sparkle_20_regular"));
    m_aiDocumentAction->setObjectName(
        QStringLiteral("DocumentSkillAction"));
    connect(
        m_aiDocumentAction, &QAction::triggered,
        this, &FormattingToolBar::aiDocumentRequested);
}

void FormattingToolBar::setSaveAction(QAction* action)
{
    if (!action || m_saveAction == action) {
        return;
    }
    if (m_saveAction) {
        removeAction(m_saveAction);
    }
    m_saveAction = action;
    insertAction(actions().value(0), action);
}

void FormattingToolBar::refreshIcons()
{
    for (auto it = m_icons.cbegin(); it != m_icons.cend(); ++it) {
        it.key()->setIcon(Nebula::Icons::icon(
            it.value(), 16,
            DesignThemeManager::instance()->color(
                QStringLiteral("appTextMuted"),
                QColor(QStringLiteral("#9AA7B8")))));
    }
}

QAction* FormattingToolBar::boldAction() const { return m_boldAction; }
QAction* FormattingToolBar::undoAction() const { return m_undoAction; }
QAction* FormattingToolBar::redoAction() const { return m_redoAction; }
QAction* FormattingToolBar::italicAction() const { return m_italicAction; }
QAction* FormattingToolBar::strikeAction() const { return m_strikeAction; }
QAction* FormattingToolBar::inlineCodeAction() const { return m_inlineCodeAction; }
QAction* FormattingToolBar::highlightAction() const
{
    return m_highlightAction;
}
QAction* FormattingToolBar::linkAction() const { return m_linkAction; }
QAction* FormattingToolBar::wikiLinkAction() const
{
    return m_wikiLinkAction;
}
QAction* FormattingToolBar::imageAction() const { return m_imageAction; }
QAction* FormattingToolBar::quoteAction() const { return m_quoteAction; }
QAction* FormattingToolBar::bulletAction() const { return m_bulletAction; }
QAction* FormattingToolBar::orderedAction() const { return m_orderedAction; }
QAction* FormattingToolBar::taskAction() const { return m_taskAction; }
QAction* FormattingToolBar::codeBlockAction() const { return m_codeBlockAction; }
QAction* FormattingToolBar::tableAction() const { return m_tableAction; }
QAction* FormattingToolBar::ruleAction() const { return m_ruleAction; }
QAction* FormattingToolBar::aiDocumentAction() const
{
    return m_aiDocumentAction;
}

QAction* FormattingToolBar::headingAction(int level) const
{
    const int index = level - 1;
    return index >= 0 && index < m_headingActions.size()
        ? m_headingActions.at(index) : nullptr;
}

QAction* FormattingToolBar::addIconAction(
    const QString& text,
    const QString& toolTip,
    const QString& iconName)
{
    QAction* action = addAction(text);
    action->setToolTip(toolTip);
    bindIcon(action, iconName);
    return action;
}

void FormattingToolBar::bindIcon(
    QAction* action, const QString& iconName)
{
    m_icons.insert(action, iconName);
    action->setIcon(Nebula::Icons::icon(
        iconName, 16,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8")))));
}
