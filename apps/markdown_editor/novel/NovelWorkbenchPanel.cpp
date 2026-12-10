#include "NovelWorkbenchPanel.h"

#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QVBoxLayout>

namespace {

QString safeFolderName(QString value)
{
    value = value.trimmed();
    value.replace(
        QRegularExpression(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1F]")),
        QStringLiteral("_"));
    while (value.endsWith(QLatin1Char('.'))
           || value.endsWith(QLatin1Char(' '))) {
        value.chop(1);
    }
    return value;
}

void addListItem(
    QListWidget* list,
    const QString& text,
    const QString& detail,
    const QString& data)
{
    auto* item = new QListWidgetItem(text, list);
    item->setData(Qt::UserRole, data);
    item->setToolTip(detail);
}

} // namespace

NovelWorkbenchPanel::NovelWorkbenchPanel(
    Nebula::Novel::Project* project,
    QWidget* parent)
    : QWidget(parent)
    , m_project(project)
{
    setObjectName(QStringLiteral("NovelWorkbenchPanel"));
    setMinimumWidth(360);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("NovelWorkbenchScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    auto* content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("NovelWorkbenchContent"));
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(10);
    scroll->setWidget(content);
    outerLayout->addWidget(scroll);

    auto* title = new QLabel(tr("小说工作台"), this);
    title->setObjectName(QStringLiteral("NovelWorkbenchTitle"));
    QFont titleFont = title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2.0);
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    m_projectLabel = new QLabel(tr("尚未打开小说项目"), this);
    m_projectLabel->setObjectName(QStringLiteral("NovelProjectLabel"));
    m_projectLabel->setWordWrap(true);
    layout->addWidget(m_projectLabel);

    auto* actions = new QHBoxLayout;
    auto* createButton = new QPushButton(tr("新建小说"), this);
    auto* openButton = new QPushButton(tr("打开项目"), this);
    auto* refreshButton = new QPushButton(tr("刷新"), this);
    actions->addWidget(createButton);
    actions->addWidget(openButton);
    actions->addWidget(refreshButton);
    layout->addLayout(actions);
    connect(createButton, &QPushButton::clicked,
            this, &NovelWorkbenchPanel::createProject);
    connect(openButton, &QPushButton::clicked,
            this, &NovelWorkbenchPanel::chooseProject);
    connect(refreshButton, &QPushButton::clicked,
            this, &NovelWorkbenchPanel::refresh);

    auto* summaryGroup = new QGroupBox(tr("项目概览"), this);
    auto* summaryLayout = new QVBoxLayout(summaryGroup);
    m_summaryLabel = new QLabel(tr("创建一个小说项目后开始。"), summaryGroup);
    m_summaryLabel->setWordWrap(true);
    m_summaryLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    summaryLayout->addWidget(m_summaryLabel);
    layout->addWidget(summaryGroup);

    auto* notesGroup = new QGroupBox(tr("项目笔记"), this);
    auto* notesLayout = new QVBoxLayout(notesGroup);
    m_notes = new QListWidget(notesGroup);
    m_notes->setMinimumHeight(130);
    notesLayout->addWidget(m_notes);
    layout->addWidget(notesGroup, 1);
    connect(
        m_notes, &QListWidget::itemDoubleClicked,
        this, [this](QListWidgetItem* item) {
            if (!item) {
                return;
            }
            const QString relative = item->data(Qt::UserRole).toString();
            const QString path =
                QDir(m_project->rootPath()).filePath(relative);
            emit noteActivated(path);
        });

    auto* briefGroup = new QGroupBox(tr("AI 创作指令"), this);
    auto* briefLayout = new QVBoxLayout(briefGroup);
    m_brief = new QPlainTextEdit(briefGroup);
    m_brief->setPlaceholderText(tr(
        "描述这次要完成的创作，例如：\n"
        "请根据原始构想设计主角、主要反派和故事主线，"
        "生成人物小传、故事圣经和第一版章节大纲。"));
    m_brief->setMinimumHeight(90);
    briefLayout->addWidget(m_brief);
    m_startButton = new QPushButton(tr("开始 AI 创作"), briefGroup);
    m_startButton->setToolTip(tr(
        "创建新的隔离运行。AI 生成的文件先进入沙箱，"
        "不会直接覆盖正式小说内容。"));
    briefLayout->addWidget(m_startButton);
    layout->addWidget(briefGroup);
    connect(m_startButton, &QPushButton::clicked,
            this, &NovelWorkbenchPanel::startWriting);

    auto* stageGroup = new QGroupBox(tr("待应用生成结果"), this);
    auto* stageLayout = new QVBoxLayout(stageGroup);
    m_stageLabel = new QLabel(tr("当前没有 AI 运行。"), stageGroup);
    m_stageLabel->setWordWrap(true);
    stageLayout->addWidget(m_stageLabel);
    m_stagedFiles = new QListWidget(stageGroup);
    m_stagedFiles->setMinimumHeight(90);
    stageLayout->addWidget(m_stagedFiles);
    m_autoContinue = new QCheckBox(
        tr("达到工具轮次上限后自动继续（最多 4 次）"), stageGroup);
    m_autoContinue->setObjectName(QStringLiteral("NovelAutoContinue"));
    m_autoContinue->setToolTip(tr(
        "自动续跑只处理工具轮次上限造成的暂停；"
        "普通网络错误或模型错误不会自动重试。"));
    {
        QSettings settings(
            QStringLiteral("Nebula"),
            QStringLiteral("Nebula Markdown Editor"));
        m_autoContinue->setChecked(
            settings.value(
                QStringLiteral("novel/autoContinue"), false).toBool());
    }
    stageLayout->addWidget(m_autoContinue);
    connect(
        m_autoContinue, &QCheckBox::toggled,
        this, [](bool enabled) {
            QSettings settings(
                QStringLiteral("Nebula"),
                QStringLiteral("Nebula Markdown Editor"));
            settings.setValue(
                QStringLiteral("novel/autoContinue"), enabled);
            settings.sync();
        });
    m_continueButton = new QPushButton(
        tr("继续上次 AI 运行"), stageGroup);
    m_continueButton->setObjectName(
        QStringLiteral("NovelContinueButton"));
    m_continueButton->setToolTip(tr(
        "先执行暂停时尚未完成的工具调用，再从新的 12 轮预算继续。"));
    stageLayout->addWidget(m_continueButton);
    connect(
        m_continueButton, &QPushButton::clicked,
        this, &NovelWorkbenchPanel::continueRequested);
    m_autoApply = new QCheckBox(
        tr("本轮完成后自动应用（跳过人工审核）"), stageGroup);
    m_autoApply->setObjectName(QStringLiteral("NovelAutoApply"));
    m_autoApply->setToolTip(tr(
        "仅在本轮正常完成且存在候选文件时自动写入。"
        "报错、工具轮次达到上限或没有生成文件时不会自动应用。"));
    {
        QSettings settings(
            QStringLiteral("Nebula"),
            QStringLiteral("Nebula Markdown Editor"));
        m_autoApply->setChecked(
            settings.value(
                QStringLiteral("novel/autoApply"), false).toBool());
    }
    stageLayout->addWidget(m_autoApply);
    connect(
        m_autoApply, &QCheckBox::toggled,
        this, [](bool enabled) {
            QSettings settings(
                QStringLiteral("Nebula"),
                QStringLiteral("Nebula Markdown Editor"));
            settings.setValue(
                QStringLiteral("novel/autoApply"), enabled);
            settings.sync();
        });
    m_applyButton = new QPushButton(tr("应用生成结果..."), stageGroup);
    m_applyButton->setToolTip(tr(
        "校验运行沙箱后，将候选文件原子写入小说目录。"
        "被覆盖的现有文件会先备份到 .nebula/backups。"));
    stageLayout->addWidget(m_applyButton);
    layout->addWidget(stageGroup);
    connect(m_applyButton, &QPushButton::clicked,
            this, [this] { applyRun(true); });

    // 候选结果是每次运行最需要处理的内容，放到项目概览下方，
    // 避免被较长的项目笔记列表挤出初始可见区域。
    layout->removeWidget(stageGroup);
    layout->removeWidget(briefGroup);
    const int summaryIndex = layout->indexOf(summaryGroup);
    layout->insertWidget(summaryIndex + 1, stageGroup);
    layout->insertWidget(summaryIndex + 2, briefGroup);
    layout->addStretch(1);
    updateButtons();
}

bool NovelWorkbenchPanel::autoApplyEnabled() const
{
    return m_autoApply && m_autoApply->isChecked();
}

bool NovelWorkbenchPanel::autoContinueEnabled() const
{
    return m_autoContinue && m_autoContinue->isChecked();
}

void NovelWorkbenchPanel::setCanContinue(bool canContinue)
{
    m_canContinue = canContinue;
    updateButtons();
}

bool NovelWorkbenchPanel::openProject(const QString& rootPath)
{
    QString error;
    Nebula::Novel::Project loaded(rootPath);
    if (!loaded.load(&error)) {
        QMessageBox::warning(
            this, tr("无法打开小说项目"), error);
        return false;
    }
    *m_project = loaded;
    m_brief->clear();
    refresh();
    emit projectChanged(m_project->rootPath());
    return true;
}

void NovelWorkbenchPanel::refresh()
{
    m_notes->clear();
    m_stagedFiles->clear();
    if (!m_project->isValid()) {
        m_projectLabel->setText(tr("尚未打开小说项目"));
        m_summaryLabel->setText(tr("创建一个小说项目后开始。"));
        m_stageLabel->setText(tr("当前没有 AI 运行。"));
        updateButtons();
        return;
    }
    QString error;
    m_project->refresh(&error);
    m_projectLabel->setText(
        tr("%1\n%2")
            .arg(
                m_project->title(),
                QDir::toNativeSeparators(m_project->rootPath())));
    m_summaryLabel->setText(m_project->summaryMarkdown());
    for (const Nebula::Novel::Note& note : m_project->notes()) {
        const QString label = QStringLiteral("%1  ·  %2")
                                  .arg(note.title, note.path);
        addListItem(
            m_notes,
            label,
            tr("类型：%1\n状态：%2\n大小：%3 字节")
                .arg(note.type, note.status)
                .arg(note.size),
            note.path);
    }

    const QVector<Nebula::Novel::StagedFile> staged =
        m_project->stagedFiles(&error);
    if (m_project->activeRunId().isEmpty()) {
        m_stageLabel->setText(tr("当前没有 AI 运行。"));
    } else {
        m_stageLabel->setText(
            tr("Run：%1\n状态：%2\n候选文件：%3")
                .arg(
                    m_project->activeRunId(),
                    m_project->activeRunApplied()
                        ? tr("已应用")
                        : tr("等待审核"),
                    QString::number(staged.size())));
    }
    for (const Nebula::Novel::StagedFile& file : staged) {
        addListItem(
            m_stagedFiles,
            file.path,
            tr("%1 字节\nSHA-256：%2")
                .arg(file.size)
                .arg(QString::fromLatin1(file.sha256.toHex())),
            file.path);
    }
    updateButtons();
}

void NovelWorkbenchPanel::createProject()
{
    const QString parentDirectory =
        QFileDialog::getExistingDirectory(
            this, tr("选择小说项目保存位置"));
    if (parentDirectory.isEmpty()) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("新建小说项目"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout;
    auto* title = new QLineEdit(tr("未命名小说"), &dialog);
    auto* folder = new QLineEdit(tr("未命名小说"), &dialog);
    auto* genre = new QLineEdit(&dialog);
    genre->setPlaceholderText(tr("例如：悬疑、奇幻、都市"));
    auto* audience = new QLineEdit(&dialog);
    audience->setPlaceholderText(tr("例如：青年、女性向、全年龄"));
    auto* length = new QLineEdit(&dialog);
    length->setPlaceholderText(tr("例如：80 万字"));
    auto* premise = new QPlainTextEdit(&dialog);
    premise->setPlaceholderText(tr(
        "输入原始构想、核心冲突、主要人物或希望获得的故事体验。"));
    premise->setMinimumHeight(120);
    form->addRow(tr("书名"), title);
    form->addRow(tr("文件夹名"), folder);
    form->addRow(tr("类型"), genre);
    form->addRow(tr("目标读者"), audience);
    form->addRow(tr("目标篇幅"), length);
    form->addRow(tr("原始构想"), premise);
    layout->addLayout(form);
    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted,
            &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected,
            &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QString folderName = safeFolderName(
        folder->text().isEmpty() ? title->text() : folder->text());
    if (title->text().trimmed().isEmpty() || folderName.isEmpty()) {
        QMessageBox::warning(
            this, tr("无法创建小说项目"),
            tr("书名和文件夹名不能为空。"));
        return;
    }
    const QString root =
        QDir(parentDirectory).filePath(folderName);
    QString error;
    if (!m_project->create(
            root,
            title->text(),
            premise->toPlainText(),
            genre->text(),
            audience->text(),
            length->text(),
            &error)) {
        QMessageBox::warning(
            this, tr("无法创建小说项目"), error);
        return;
    }
    m_brief->setPlainText(
        tr("请根据[[原始构想]]完成第一阶段设计："
           "提炼故事承诺，建立世界规则和主要人物，"
           "设计主线与第一版章节大纲。所有产物先写入运行沙箱。"));
    refresh();
    emit projectChanged(m_project->rootPath());
    emit statusMessage(tr("小说项目已创建：%1").arg(m_project->title()), 4000);
}

void NovelWorkbenchPanel::chooseProject()
{
    const QString rootPath =
        QFileDialog::getExistingDirectory(
            this, tr("打开小说项目"));
    if (!rootPath.isEmpty()) {
        openProject(rootPath);
    }
}

void NovelWorkbenchPanel::startWriting()
{
    if (!m_project->isValid()) {
        QMessageBox::information(
            this, tr("尚未打开小说项目"),
            tr("请先新建或打开一个小说项目。"));
        return;
    }
    const QString brief = currentBrief();
    if (brief.isEmpty()) {
        QMessageBox::information(
            this, tr("创作指令为空"),
            tr("请描述本次希望 AI 完成的创作任务。"));
        m_brief->setFocus();
        return;
    }
    QString error;
    if (!m_project->beginRun(&error)) {
        QMessageBox::warning(
            this, tr("无法创建 AI 运行"), error);
        return;
    }
    setCanContinue(false);
    refresh();
    emit startRequested(
        m_project->rootPath(),
        m_project->activeRunId(),
        brief);
}

bool NovelWorkbenchPanel::applyRun(bool confirm)
{
    if (!m_project->isValid()
        || m_project->activeRunId().isEmpty()
        || m_project->activeRunApplied()) {
        return false;
    }
    const QVector<Nebula::Novel::StagedFile> files =
        m_project->stagedFiles();
    if (files.isEmpty()) {
        if (confirm) {
            QMessageBox::information(
                this, tr("没有可应用内容"),
                tr("当前运行尚未生成候选文件。"));
        }
        return false;
    }
    if (confirm
        && QMessageBox::question(
            this, tr("应用 AI 生成结果"),
            tr("将把 %1 个候选文件写入小说项目。"
               "\n\n被覆盖的文件会先备份到 .nebula/backups。"
               "\n是否继续？")
                .arg(files.size()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return false;
    }
    QString error;
    if (!m_project->applyActiveRun(&error)) {
        QMessageBox::warning(
            this, tr("应用生成结果失败"), error);
        return false;
    }
    refresh();
    emit projectChanged(m_project->rootPath());
    emit statusMessage(
        tr("已应用 %1 个小说候选文件。").arg(files.size()), 5000);
    return true;
}

bool NovelWorkbenchPanel::applyActiveRunAutomatically()
{
    return applyRun(false);
}

void NovelWorkbenchPanel::updateButtons()
{
    const bool valid = m_project->isValid();
    m_startButton->setEnabled(valid);
    m_continueButton->setEnabled(valid && m_canContinue);
    m_applyButton->setEnabled(
        valid
        && !m_project->activeRunId().isEmpty()
        && !m_project->activeRunApplied()
        && m_stagedFiles->count() > 0);
}

QString NovelWorkbenchPanel::currentBrief() const
{
    return m_brief ? m_brief->toPlainText().trimmed() : QString();
}
