#include "DocumentSkillPanel.h"

#include "DocumentSkillController.h"

#include "../webengine_suite/WebEngineSuiteLoader.h"
#ifdef NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
#include "../preview/WebPreviewController.h"
#endif

#include <nebula/icons/IconCatalog.h>
#include <nebula/markdown/MarkdownRuntime.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>
#include <QApplication>
#include <QClipboard>

#include <algorithm>

namespace {
constexpr int kMaximumDocumentCharacters = 180000;

QString actionScopeLabel(const QString& scope)
{
    return scope == QStringLiteral("selection")
        ? QObject::tr("当前选区") : QObject::tr("整篇文档");
}

QIcon themedIcon(const QString& name)
{
    return Nebula::Icons::icon(
        name, 16,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8"))));
}

QString diffHtml(const QString& original, const QString& result)
{
    const QStringList left =
        original.split(QLatin1Char('\n'));
    const QStringList right =
        result.split(QLatin1Char('\n'));
    if (left.size() > 400 || right.size() > 400) {
        return QObject::tr(
            "<p>内容较长，已跳过逐行差异计算。</p>"
            "<p>请切换到“原文”和“AI 结果”页签检查。</p>");
    }
    const int rows = left.size();
    const int columns = right.size();
    QVector<QVector<int>> lengths(
        rows + 1, QVector<int>(columns + 1, 0));
    for (int row = rows - 1; row >= 0; --row) {
        for (int column = columns - 1; column >= 0; --column) {
            lengths[row][column] =
                left.at(row) == right.at(column)
                ? lengths[row + 1][column + 1] + 1
                : qMax(
                      lengths[row + 1][column],
                      lengths[row][column + 1]);
        }
    }
    QString html = QStringLiteral(
        "<style>"
        ".same{color:#7d8794}.add{color:#5ec27b;background:#163222;}"
        ".del{color:#ef7777;background:#351d21;text-decoration:line-through;}"
        "pre{white-space:pre-wrap;font-family:Consolas,monospace;}"
        "</style><pre>");
    int row = 0;
    int column = 0;
    while (row < rows || column < columns) {
        if (row < rows && column < columns
            && left.at(row) == right.at(column)) {
            html += QStringLiteral("<span class=\"same\">  %1</span>\n")
                        .arg(left.at(row).toHtmlEscaped());
            ++row;
            ++column;
        } else if (column < columns
                   && (row >= rows
                       || lengths[row][column + 1]
                           >= lengths[row + 1][column])) {
            html += QStringLiteral("<span class=\"add\">+ %1</span>\n")
                        .arg(right.at(column).toHtmlEscaped());
            ++column;
        } else {
            html += QStringLiteral("<span class=\"del\">- %1</span>\n")
                        .arg(left.at(row).toHtmlEscaped());
            ++row;
        }
    }
    html += QStringLiteral("</pre>");
    return html;
}
} // namespace

DocumentSkillPanel::DocumentSkillPanel(
    const QString& applicationDirectory,
    QWidget* parent)
    : QWidget(parent)
    , m_controller(new DocumentSkillController(
          applicationDirectory, this))
    , m_markdownRuntime(new MarkdownRuntime(
          applicationDirectory, this))
{
    setObjectName(QStringLiteral("DocumentSkillPanel"));
    setMinimumHeight(230);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 18, 18, 16);
    layout->setSpacing(10);
    m_heading = new QLabel(
        tr("选择 Skill、范围和动作后开始处理。"),
        this);
    m_heading->setObjectName(QStringLiteral("DocumentSkillHeading"));
    m_heading->setWordWrap(true);
    layout->addWidget(m_heading);

    auto* formLayout = new QHBoxLayout;
    auto* form = new QFormLayout;
    m_skillCombo = new QComboBox(this);
    m_skillCombo->setObjectName(QStringLiteral("DocumentSkillSelector"));
    m_scopeCombo = new QComboBox(this);
    m_scopeCombo->setObjectName(QStringLiteral("DocumentSkillScope"));
    m_actionCombo = new QComboBox(this);
    m_actionCombo->setObjectName(QStringLiteral("DocumentSkillAction"));
    form->addRow(tr("Skill"), m_skillCombo);
    form->addRow(tr("处理范围"), m_scopeCombo);
    form->addRow(tr("动作"), m_actionCombo);
    formLayout->addLayout(form, 1);
    m_startButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_sparkle_20_regular")),
        tr("开始处理"), this);
    m_startButton->setObjectName(QStringLiteral("DocumentSkillStart"));
    formLayout->addWidget(m_startButton, 0, Qt::AlignBottom);
    layout->addLayout(formLayout);

    m_status = new QLabel(
        tr("选择 Skill、范围和动作后开始处理。"), this);
    m_status->setObjectName(QStringLiteral("DocumentSkillStatus"));
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    m_resultTabs = new QTabWidget(this);
    m_resultTabs->setObjectName(
        QStringLiteral("DocumentSkillResultTabs"));
    m_resultTabs->setDocumentMode(true);
    m_resultTabs->setElideMode(Qt::ElideRight);
    m_webResultPage = new QWidget(m_resultTabs);
    m_webResultLayout = new QVBoxLayout(m_webResultPage);
    m_webResultLayout->setContentsMargins(0, 0, 0, 0);
    m_webResultLayout->setSpacing(0);
    m_original = new QPlainTextEdit(m_resultTabs);
    m_original->setReadOnly(true);
    m_original->setObjectName(
        QStringLiteral("DocumentSkillOriginal"));
    m_resultEdit = new QPlainTextEdit(m_resultTabs);
    m_resultEdit->setReadOnly(true);
    m_resultEdit->setObjectName(
        QStringLiteral("DocumentSkillResult"));
    m_diff = new QTextBrowser(m_resultTabs);
    m_diff->setOpenExternalLinks(false);
    m_diff->setObjectName(QStringLiteral("DocumentSkillDiff"));
    m_resultTabs->addTab(m_webResultPage, tr("渲染"));
    m_resultTabs->addTab(m_resultEdit, tr("源码"));
    m_resultTabs->addTab(m_original, tr("原文"));
    m_resultTabs->addTab(m_diff, tr("差异"));
    m_resultTabs->setTabToolTip(
        0, tr("使用 WebEngine 渲染 AI 结果"));
    m_resultTabs->setTabToolTip(
        1, tr("查看 AI 返回的 Markdown 源码"));
    m_resultTabs->setTabToolTip(
        2, tr("查看处理前的原文"));
    m_resultTabs->setTabToolTip(
        3, tr("查看原文与 AI 结果的差异"));
    layout->addWidget(m_resultTabs, 1);

    m_webRenderTimer = new QTimer(this);
    m_webRenderTimer->setSingleShot(true);
    m_webRenderTimer->setInterval(320);
    connect(
        m_webRenderTimer, &QTimer::timeout,
        this, &DocumentSkillPanel::renderWebResult);

    auto* buttons = new QHBoxLayout;
    m_copyButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_copy_20_regular")),
        tr("复制结果"), this);
    m_copyButton->setObjectName(
        QStringLiteral("DocumentSkillCopy"));
    m_applyButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_checkmark_20_regular")),
        tr("应用到编辑器"), this);
    m_applyButton->setObjectName(
        QStringLiteral("DocumentSkillApply"));
    auto* closeButton = new QPushButton(tr("关闭"), this);
    closeButton->setObjectName(
        QStringLiteral("DocumentSkillClose"));
    buttons->addWidget(m_copyButton);
    buttons->addStretch(1);
    buttons->addWidget(m_applyButton);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    connect(
        m_skillCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, &DocumentSkillPanel::refreshActions);
    connect(
        m_scopeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, &DocumentSkillPanel::refreshActions);
    connect(
        m_scopeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, &DocumentSkillPanel::updateOriginalPreview);
    connect(
        m_startButton, &QPushButton::clicked,
        this, &DocumentSkillPanel::startOrCancel);
    connect(
        m_copyButton, &QPushButton::clicked,
        this, [this] {
            QApplication::clipboard()->setText(m_result);
        });
    connect(
        m_applyButton, &QPushButton::clicked,
        this, &DocumentSkillPanel::requestApply);
    connect(
        m_resultTabs, &QTabWidget::currentChanged,
        this, [this](int index) {
            QSettings().setValue(
                QStringLiteral("documentSkill/resultView"), index);
            if (m_resultTabs->widget(index) == m_webResultPage) {
                ensureWebPreview();
                renderWebResult();
            }
        });
    connect(
        closeButton, &QPushButton::clicked,
        this, [this] {
            cancelTask();
            emit closeRequested();
        });
    connect(
        m_controller, &DocumentSkillController::started,
        this, [this] {
            m_busy = true;
            m_finished = false;
            m_result.clear();
            m_webRenderTimer->stop();
            m_resultEdit->clear();
            m_diff->clear();
            renderWebResult();
            m_status->setText(tr("正在处理文档…"));
            updateButtons();
        });
    connect(
        m_controller, &DocumentSkillController::contentDelta,
        this, [this](const QString& text) {
            m_result += text;
            m_resultEdit->setPlainText(m_result);
            m_resultEdit->verticalScrollBar()->setValue(
                m_resultEdit->verticalScrollBar()->maximum());
            m_webRenderTimer->start();
        });
    connect(
        m_controller, &DocumentSkillController::finished,
        this, [this](const QString& content) {
            m_busy = false;
            m_finished = true;
            m_result = content;
            m_resultEdit->setPlainText(m_result);
            const auto* action = selectedAction();
            if (action && action->output.startsWith(
                    QStringLiteral("replace"))) {
                m_diff->setHtml(diffHtml(
                    m_original->toPlainText(), m_result));
            }
            m_webRenderTimer->stop();
            renderWebResult();
            restoreResultView();
            m_status->setText(
                tr("处理完成。请检查结果后再应用。"));
            finishTask();
        });
    connect(
        m_controller, &DocumentSkillController::failed,
        this, [this](const QString& error) {
            m_busy = false;
            m_finished = false;
            m_status->setText(error);
            updateButtons();
            emit statusMessage(error);
        });
    connect(
        m_controller, &DocumentSkillController::canceled,
        this, [this] {
            m_busy = false;
            m_status->setText(tr("已停止处理。"));
            updateButtons();
        });
    connect(
        DesignThemeManager::instance(),
        &DesignThemeManager::themeChanged,
        this, [this](const QString&) {
            if (!m_result.isEmpty()) {
                renderWebResult();
            }
        });

    ensureWebPreview();
    restoreResultView();
    updateButtons();
}

void DocumentSkillPanel::configure(
    const AppConfig& config,
    QVector<Nebula::Skills::Skill> skills,
    const QString& documentName,
    const QString& documentText,
    const QString& selectionText,
    const QUrl& baseUrl)
{
    cancelTask();
    m_config = config;
    m_skills = std::move(skills);
    m_documentName = documentName;
    m_documentText = documentText;
    m_selectionText = selectionText;
    m_baseUrl = baseUrl;
    m_result.clear();
    m_finished = false;
    m_webRenderTimer->stop();
    m_resultEdit->clear();
    m_diff->clear();
    renderWebResult();
    m_heading->setText(
        tr("对“%1”应用 Skill。可选择当前选区或整篇文档；"
           "结果确认后才会写回编辑器。")
            .arg(m_documentName));

    m_refreshing = true;
    m_skillCombo->clear();
    for (const Nebula::Skills::Skill& skill : m_skills) {
        if (!skill.editorActions.isEmpty()) {
            m_skillCombo->addItem(skill.name, skill.id);
        }
    }
    m_scopeCombo->clear();
    if (!m_selectionText.isEmpty()) {
        m_scopeCombo->addItem(
            tr("当前选区"), QStringLiteral("selection"));
    }
    m_scopeCombo->addItem(
        tr("整篇文档"), QStringLiteral("document"));
    m_actionCombo->clear();
    m_refreshing = false;
    updateOriginalPreview();
    refreshActions();
    m_status->setText(
        tr("选择动作后点击“开始处理”。"));
    restoreResultView();
    updateButtons();
}

void DocumentSkillPanel::cancelTask()
{
    if (m_busy) {
        m_controller->cancel();
    }
}

void DocumentSkillPanel::markApplied()
{
    m_finished = false;
    m_status->setText(tr("结果已应用到编辑器。"));
    updateButtons();
}

void DocumentSkillPanel::ensureWebPreview()
{
    if (m_webPreview) {
        return;
    }
#ifdef NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
    m_webPreview = new WebPreviewController(
        m_markdownRuntime, m_webResultPage, this);
#else
    m_webPreview =
        Nebula::WebEngineSuite::webEngineSuiteLoader().createPreview(
            m_markdownRuntime, m_webResultPage, this);
#endif
    if (!m_webPreview) {
        m_status->setText(
            tr("WebEngine 套件插件不可用，无法显示渲染结果。"));
        return;
    }
    m_webPreview->setBackground(Qt::transparent);
    m_webPreview->setDocumentCss(QStringLiteral(
        "html,body{background:transparent!important;}"
        ".markdown-content{"
        "padding:26px 30px 36px 30px!important;"
        "max-width:720px!important;"
        "margin:0 auto!important;"
        "box-sizing:border-box;}"
        ".markdown-content>:first-child{margin-top:0!important;}"
        "@media (max-width:520px){"
        ".markdown-content{padding:22px 22px 30px 22px!important;}"
        "}"));
    m_webResultLayout->addWidget(m_webPreview->view());
}

void DocumentSkillPanel::renderWebResult()
{
    ensureWebPreview();
    if (!m_webPreview) {
        return;
    }
    MarkdownRenderer::RenderOptions options;
    options.imagePolicy =
        MarkdownRenderer::ImagePolicy::AllowLocalFiles;
    options.baseUrl = m_baseUrl;
    const QString markdown = m_result.isEmpty()
        ? tr("_AI 结果将在这里渲染。_")
        : m_result;
    m_webPreview->renderMarkdown(markdown, options);
}

void DocumentSkillPanel::restoreResultView()
{
    const int index = QSettings().value(
        QStringLiteral("documentSkill/resultView"), 0).toInt();
    if (index >= 0 && index < m_resultTabs->count()) {
        m_resultTabs->setCurrentIndex(index);
    } else {
        m_resultTabs->setCurrentIndex(0);
    }
}

QString DocumentSkillPanel::selectedScope() const
{
    return m_scopeCombo->currentData().toString();
}

const Nebula::Skills::Skill* DocumentSkillPanel::selectedSkill() const
{
    const QString id = m_skillCombo->currentData().toString();
    for (const Nebula::Skills::Skill& skill : m_skills) {
        if (skill.id == id) {
            return &skill;
        }
    }
    return nullptr;
}

const Nebula::Skills::EditorAction*
DocumentSkillPanel::selectedAction() const
{
    const Nebula::Skills::Skill* skill = selectedSkill();
    if (!skill) {
        return nullptr;
    }
    const QString id = m_actionCombo->currentData().toString();
    for (const Nebula::Skills::EditorAction& action :
         skill->editorActions) {
        if (action.id == id) {
            return &action;
        }
    }
    return nullptr;
}

void DocumentSkillPanel::refreshActions()
{
    if (m_refreshing) {
        return;
    }
    const QString previousAction =
        m_actionCombo->currentData().toString();
    m_actionCombo->clear();
    const Nebula::Skills::Skill* skill = selectedSkill();
    if (!skill) {
        updateButtons();
        return;
    }
    if (m_scopeCombo->count() == 0) {
        if (!m_selectionText.isEmpty()) {
            m_scopeCombo->addItem(
                tr("当前选区"), QStringLiteral("selection"));
        }
        m_scopeCombo->addItem(
            tr("整篇文档"), QStringLiteral("document"));
    }
    const QString scope = m_scopeCombo->currentData().toString();
    for (const Nebula::Skills::EditorAction& action :
         skill->editorActions) {
        if (action.scopes.contains(scope)) {
            m_actionCombo->addItem(action.label, action.id);
        }
    }
    const int previous = m_actionCombo->findData(previousAction);
    if (previous >= 0) {
        m_actionCombo->setCurrentIndex(previous);
    }
    updateButtons();
}

void DocumentSkillPanel::updateOriginalPreview()
{
    if (m_refreshing) {
        return;
    }
    m_original->setPlainText(
        selectedScope() == QStringLiteral("selection")
            ? m_selectionText : m_documentText);
    m_diff->clear();
}

void DocumentSkillPanel::startOrCancel()
{
    if (m_busy) {
        m_controller->cancel();
        return;
    }
    const Nebula::Skills::Skill* skill = selectedSkill();
    const Nebula::Skills::EditorAction* action = selectedAction();
    if (!skill || !action) {
        m_status->setText(
            tr("请选择支持当前范围的 Skill 和动作。"));
        return;
    }
    const QString content = selectedScope() == QStringLiteral("selection")
        ? m_selectionText : m_documentText;
    if (content.trimmed().isEmpty()) {
        m_status->setText(tr("当前范围没有 Markdown 文本。"));
        return;
    }
    if (content.size() > kMaximumDocumentCharacters) {
        m_status->setText(
            tr("当前范围超过 %1 个字符，请先选择需要处理的章节或段落。")
                .arg(kMaximumDocumentCharacters));
        return;
    }
    m_result.clear();
    m_resultEdit->clear();
    m_diff->clear();
    m_finished = false;
    updateOriginalPreview();
    QString error;
    if (!m_controller->process(
            m_config, *skill, *action,
            m_documentName, content, &error)
        && !error.isEmpty()) {
        m_status->setText(error);
    }
}

void DocumentSkillPanel::finishTask()
{
    updateButtons();
}

void DocumentSkillPanel::updateButtons()
{
    const Nebula::Skills::Skill* skill = selectedSkill();
    const Nebula::Skills::EditorAction* action = selectedAction();
    const bool hasSkill =
        skill && !skill->editorActions.isEmpty();
    const bool writeAction = action && action->write;
    m_skillCombo->setEnabled(!m_busy);
    m_scopeCombo->setEnabled(!m_busy);
    m_actionCombo->setEnabled(!m_busy);
    m_startButton->setEnabled(hasSkill && action);
    m_startButton->setText(
        m_busy ? tr("停止") : tr("开始处理"));
    m_copyButton->setEnabled(!m_result.isEmpty());
    m_applyButton->setEnabled(
        m_finished && writeAction && !m_result.isEmpty());
    m_applyButton->setVisible(writeAction);
}

void DocumentSkillPanel::requestApply()
{
    if (!m_finished || m_result.trimmed().isEmpty()) {
        return;
    }
    m_status->setText(tr("正在应用结果…"));
    emit applyRequested(selectedScope(), m_result);
}
