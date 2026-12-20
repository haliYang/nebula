#include "nebula/settings/widget/SettingsDialog.h"

#include "nebula/markdown/MarkdownRenderer.h"
#include "nebula/theme/widget/DesignThemeManager.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {
int pointSizeFromTheme(const QString& value, int fallback)
{
    QString size = value;
    size.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool ok = false;
    const int result = size.trimmed().toInt(&ok);
    return ok ? result : fallback;
}

int pixelSizeFromTheme(const QString& value, int fallback)
{
    QString size = value;
    size.remove(QStringLiteral("px"), Qt::CaseInsensitive);
    bool ok = false;
    const int result = size.trimmed().toInt(&ok);
    return ok ? result : fallback;
}

QLabel* pageTitle(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("settingsPageTitle"));
    return label;
}

QLabel* pageDescription(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("settingsPageDescription"));
    label->setWordWrap(true);
    return label;
}

QFormLayout* settingsForm()
{
    auto* form = new QFormLayout;
    form->setHorizontalSpacing(20);
    form->setVerticalSpacing(13);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return form;
}

QGroupBox* settingsGroup(const QString& title, QWidget* parent)
{
    auto* group = new QGroupBox(title, parent);
    group->setObjectName(QStringLiteral("settingsGroup"));
    return group;
}

/**
 * @brief 创建 Codex 风格的设置页承载容器。
 *
 * 右侧页面不再让表单横跨整个窗口，而是限制在可读的居中列中。窗口变窄时
 * 列仍可随可用空间收缩，窗口变宽时则保留合理留白。
 */
QWidget* settingsPageHost(QWidget* parent, QVBoxLayout*& contentLayout)
{
    auto* host = new QWidget(parent);
    host->setObjectName(QStringLiteral("settingsPageHost"));
    auto* outer = new QHBoxLayout(host);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto* column = new QWidget(host);
    column->setMaximumWidth(820);
    column->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    contentLayout = new QVBoxLayout(column);
    contentLayout->setContentsMargins(36, 28, 36, 30);
    contentLayout->setSpacing(16);
    // 中间内容列优先级远高于两侧留白：默认宽度下接近 820px，
    // 缩小窗口时又能在不裁切控件的前提下自然收缩。
    outer->addStretch(1);
    outer->addWidget(column, 100);
    outer->addStretch(1);
    return host;
}

/**
 * @brief 可点击的颜色块。
 *
 * 普通 QPushButton 的局部样式会覆盖主题 QSS，因此这里自行绘制色块和
 * 十六进制值；点击后仍复用 QPushButton::clicked 信号。
 */
class ColorSwatchButton final : public QPushButton
{
public:
    explicit ColorSwatchButton(QWidget* parent = nullptr)
        : QPushButton(parent)
    {
        setCursor(Qt::PointingHandCursor);
        setMinimumHeight(34);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setColor(const QColor& color)
    {
        m_color = color.isValid() ? color : QColor(Qt::transparent);
        setToolTip(m_color.name(QColor::HexRgb));
        update();
    }

    QColor color() const
    {
        return m_color;
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF swatch = rect().adjusted(1, 1, -1, -1);
        painter.setPen(QPen(QColor(127, 127, 127, 120), 1));
        painter.setBrush(m_color);
        painter.drawRoundedRect(swatch, 7, 7);

        const qreal luminance =
            0.2126 * m_color.redF()
            + 0.7152 * m_color.greenF()
            + 0.0722 * m_color.blueF();
        painter.setPen(luminance > 0.55 ? QColor("#111820") : QColor("#F7FAFE"));
        painter.drawText(swatch.adjusted(10, 0, -10, 0),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         m_color.name(QColor::HexRgb).toUpper());
    }

private:
    QColor m_color;
};
}

SettingsDialog::SettingsDialog(const AppConfig& config, QWidget* parent)
    : QDialog(parent)
    , m_categoryList(nullptr)
    , m_pages(nullptr)
    , m_provider(nullptr)
    , m_endpoint(nullptr)
    , m_model(nullptr)
    , m_language(nullptr)
    , m_markdownRenderer(nullptr)
    , m_apiKey(nullptr)
    , m_rememberKey(nullptr)
    , m_systemPrompt(nullptr)
    , m_stream(nullptr)
    , m_temperature(nullptr)
    , m_maxTokens(nullptr)
    , m_currentThemeLabel(nullptr)
    , m_themeName(nullptr)
    , m_backgroundColor(nullptr)
    , m_sidebarColor(nullptr)
    , m_surfaceColor(nullptr)
    , m_userSurfaceColor(nullptr)
    , m_codeSurfaceColor(nullptr)
    , m_textColor(nullptr)
    , m_accentColor(nullptr)
    , m_successColor(nullptr)
    , m_errorColor(nullptr)
    , m_sansFont(nullptr)
    , m_monoFont(nullptr)
    , m_bodySize(nullptr)
    , m_codeSize(nullptr)
    , m_titleSize(nullptr)
    , m_radiusSmall(nullptr)
    , m_radiusCard(nullptr)
    , m_radiusPill(nullptr)
    , m_backgroundImage(nullptr)
    , m_backgroundFit(nullptr)
    , m_backgroundImageOpacity(nullptr)
    , m_backgroundImageBlur(nullptr)
    , m_panelOpacity(nullptr)
    , m_imagePreview(nullptr)
    , m_saveThemeButton(nullptr)
    , m_newThemeButton(nullptr)
    , m_deleteThemeButton(nullptr)
{
    setWindowTitle(tr("设置"));
    setObjectName(QStringLiteral("settingsDialog"));
    setModal(true);
    resize(1120, 760);
    setMinimumSize(960, 680);
    setSizeGripEnabled(true);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* header = new QFrame(this);
    header->setObjectName(QStringLiteral("settingsHeader"));
    auto* headerLayout = new QVBoxLayout(header);
    headerLayout->setContentsMargins(30, 20, 30, 15);
    headerLayout->setSpacing(4);
    auto* title = new QLabel(tr("设置"), header);
    title->setObjectName(QStringLiteral("dialogTitle"));
    headerLayout->addWidget(title);
    headerLayout->addWidget(pageDescription(
        tr("管理连接、对话行为、Markdown 渲染以及完整界面主题。"),
        header));
    root->addWidget(header);

    auto* bodyWidget = new QWidget(this);
    auto* body = new QHBoxLayout(bodyWidget);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    auto* navigation = new QFrame(bodyWidget);
    navigation->setObjectName(QStringLiteral("settingsNavigation"));
    navigation->setFixedWidth(258);
    auto* navigationLayout = new QVBoxLayout(navigation);
    navigationLayout->setContentsMargins(0, 0, 0, 12);
    navigationLayout->setSpacing(8);
    auto* navigationTitle = new QLabel(tr("设置类别"), navigation);
    navigationTitle->setObjectName(QStringLiteral("settingsNavTitle"));
    navigationLayout->addWidget(navigationTitle);

    m_categoryList = new QListWidget(navigation);
    m_categoryList->setObjectName(QStringLiteral("settingsCategoryList"));
    m_categoryList->setFrameShape(QFrame::NoFrame);
    m_categoryList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_categoryList->addItems({
        tr("连接与模型"),
        tr("对话行为"),
        tr("Markdown 渲染"),
        tr("外观与背景")
    });
    navigationLayout->addWidget(m_categoryList, 1);
    body->addWidget(navigation);

    m_pages = new QStackedWidget(bodyWidget);
    m_pages->setObjectName(QStringLiteral("settingsPages"));
    m_pages->addWidget(createConnectionPage());
    m_pages->addWidget(createConversationPage());
    m_pages->addWidget(createMarkdownPage());
    m_pages->addWidget(createAppearancePage());
    body->addWidget(m_pages, 1);
    root->addWidget(bodyWidget, 1);

    auto* footer = new QFrame(this);
    footer->setObjectName(QStringLiteral("settingsFooter"));
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(30, 12, 30, 16);
    footerLayout->setSpacing(12);
    footerLayout->addWidget(pageDescription(
        tr("设置仅保存在本机。"), footer), 1);
    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Cancel | QDialogButtonBox::Save, footer);
    buttons->button(QDialogButtonBox::Save)->setText(tr("保存设置"));
    buttons->button(QDialogButtonBox::Save)->setObjectName(
        QStringLiteral("primaryButton"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    footerLayout->addWidget(buttons);
    root->addWidget(footer);

    connect(m_categoryList, &QListWidget::currentRowChanged,
        m_pages, &QStackedWidget::setCurrentIndex);
    m_categoryList->setCurrentRow(0);

    connect(m_provider, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, [this](int) { onProviderChanged(); });

    populateFromConfig(config);

    connect(m_provider,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { emitConfigChanged(); });
    connect(m_language,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { emitConfigChanged(); });
    connect(m_markdownRenderer,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { emitConfigChanged(); });
    connect(m_endpoint, &QLineEdit::textChanged,
            this, [this](const QString&) { emitConfigChanged(); });
    connect(m_model, &QComboBox::currentTextChanged,
            this, [this](const QString&) { emitConfigChanged(); });
    connect(m_apiKey, &QLineEdit::textChanged,
            this, [this](const QString&) { emitConfigChanged(); });
    connect(m_rememberKey, &QCheckBox::toggled,
            this, [this](bool) { emitConfigChanged(); });
    connect(m_systemPrompt, &QPlainTextEdit::textChanged,
            this, [this] { emitConfigChanged(); });
    connect(m_stream, &QCheckBox::toggled,
            this, [this](bool) { emitConfigChanged(); });
    connect(m_temperature,
            QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double) { emitConfigChanged(); });
    connect(m_maxTokens,
            QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int) { emitConfigChanged(); });
}

void SettingsDialog::emitConfigChanged()
{
    if (!m_populating) {
        emit configChanged();
    }
}

void SettingsDialog::setEmbeddedMode(bool embedded)
{
    m_embedded = embedded;
    if (!m_embedded) {
        return;
    }

    // QDialog 在嵌入式模式下退化为普通容器；保留现有布局和全部功能，
    // 但不显示独立标题栏、尺寸手柄或模态遮罩。
    setWindowFlags(Qt::Widget);
    setModal(false);
    setSizeGripEnabled(false);
    setMinimumSize(0, 0);
    setProperty("embedded", true);
    style()->unpolish(this);
    style()->polish(this);
    if (auto* header = findChild<QFrame*>(
            QStringLiteral("settingsHeader"))) {
        header->hide();
    }
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

QWidget* SettingsDialog::takePage(int index)
{
    if (!m_pages || index < 0 || index >= m_pages->count()) {
        return nullptr;
    }
    QWidget* page = m_pages->widget(index);
    m_pages->removeWidget(page);
    return page;
}

void SettingsDialog::refreshAppearance()
{
    populateAppearance();
}

QWidget* SettingsDialog::createConnectionPage()
{
    QVBoxLayout* layout = nullptr;
    auto* page = settingsPageHost(m_pages, layout);
    layout->addWidget(pageTitle(tr("连接与模型"), page));
    layout->addWidget(pageDescription(
        tr("支持 DeepSeek、Ollama 以及任何 OpenAI Chat "
           "Completions 兼容接口。"), page));

    auto* group = settingsGroup(tr("服务连接"), page);
    auto* form = settingsForm();
    m_provider = new QComboBox(group);
    for (const QString& provider : AppPresets::providerIds()) {
        m_provider->addItem(AppPresets::providerLabel(provider), provider);
    }
    form->addRow(tr("服务"), m_provider);

    m_endpoint = new QLineEdit(group);
    m_endpoint->setPlaceholderText(
        tr("例如 https://api.deepseek.com/chat/completions"));
    form->addRow(tr("接口地址"), m_endpoint);

    m_model = new QComboBox(group);
    m_model->setEditable(true);
    m_model->setInsertPolicy(QComboBox::NoInsert);
    form->addRow(tr("模型"), m_model);

    auto* keyRow = new QWidget(group);
    auto* keyLayout = new QHBoxLayout(keyRow);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->setSpacing(8);
    m_apiKey = new QLineEdit(keyRow);
    m_apiKey->setEchoMode(QLineEdit::Password);
    m_apiKey->setPlaceholderText(QStringLiteral("sk-..."));
    keyLayout->addWidget(m_apiKey, 1);
    auto* reveal = new QToolButton(keyRow);
    reveal->setObjectName(QStringLiteral("secondaryButton"));
    reveal->setText(tr("显示"));
    reveal->setCheckable(true);
    connect(reveal, &QToolButton::toggled, m_apiKey, [this](bool shown) {
        m_apiKey->setEchoMode(shown ? QLineEdit::Normal : QLineEdit::Password);
    });
    keyLayout->addWidget(reveal);
    form->addRow(QStringLiteral("API Key"), keyRow);

    m_rememberKey = new QCheckBox(
        tr("在本机设置中保存 API Key（明文）"), group);
    form->addRow(QString(), m_rememberKey);
    group->setLayout(form);
    layout->addWidget(group);

    auto* hint = pageDescription(
        tr("未保存时也可通过 DEEPSEEK_API_KEY 或 "
           "OPENAI_API_KEY 环境变量提供密钥。Ollama 通常不需要密钥。"),
        page);
    hint->setObjectName(QStringLiteral("hintText"));
    layout->addWidget(hint);
    layout->addStretch(1);
    return page;
}

QWidget* SettingsDialog::createConversationPage()
{
    QVBoxLayout* layout = nullptr;
    auto* page = settingsPageHost(m_pages, layout);
    layout->addWidget(pageTitle(tr("对话行为"), page));
    layout->addWidget(pageDescription(
        tr("定义助手的默认行为，以及每次请求的采样参数。"), page));

    auto* promptGroup = settingsGroup(tr("系统提示词"), page);
    auto* promptLayout = new QVBoxLayout(promptGroup);
    m_systemPrompt = new QPlainTextEdit(promptGroup);
    m_systemPrompt->setPlaceholderText(
        tr("定义助手的行为、语言和输出约束"));
    m_systemPrompt->setMinimumHeight(220);
    promptLayout->addWidget(m_systemPrompt);
    layout->addWidget(promptGroup, 1);

    auto* behaviorGroup = settingsGroup(tr("生成参数"), page);
    auto* form = settingsForm();
    m_stream = new QCheckBox(tr("流式输出"), behaviorGroup);
    form->addRow(tr("输出方式"), m_stream);

    m_temperature = new QDoubleSpinBox(behaviorGroup);
    m_temperature->setRange(0.0, 2.0);
    m_temperature->setSingleStep(0.1);
    m_temperature->setDecimals(1);
    form->addRow(tr("温度"), m_temperature);

    m_maxTokens = new QSpinBox(behaviorGroup);
    m_maxTokens->setRange(256, 32768);
    m_maxTokens->setSingleStep(512);
    form->addRow(tr("最大输出 tokens"), m_maxTokens);
    behaviorGroup->setLayout(form);
    layout->addWidget(behaviorGroup);
    return page;
}

QWidget* SettingsDialog::createMarkdownPage()
{
    QVBoxLayout* layout = nullptr;
    auto* page = settingsPageHost(m_pages, layout);
    layout->addWidget(pageTitle(tr("Markdown 渲染"), page));
    layout->addWidget(pageDescription(
        tr("选择解析和排版后端。切换后会重建当前会话的消息视图。"),
        page));

    auto* group = settingsGroup(tr("渲染后端"), page);
    auto* form = settingsForm();
    m_markdownRenderer = new QComboBox(group);
    m_markdownRenderer->addItem(
        QStringLiteral("md4c + QTextDocument"),
        MarkdownRenderer::backendId(MarkdownRenderer::Backend::Md4c));
    m_markdownRenderer->addItem(
        tr("Qt 原生 Markdown"),
        MarkdownRenderer::backendId(MarkdownRenderer::Backend::QtMarkdown));
    m_markdownRenderer->addItem(
        tr("QML 原生块渲染（Widget 混合界面）"),
        MarkdownRenderer::backendId(MarkdownRenderer::Backend::QmlNative));
    m_markdownRenderer->addItem(
        tr("Qt WebEngine（网页排版）"),
        MarkdownRenderer::backendId(MarkdownRenderer::Backend::WebEngine));
    form->addRow(tr("渲染方案"), m_markdownRenderer);
    group->setLayout(form);
    layout->addWidget(group);

    auto* noteGroup = settingsGroup(tr("适用场景"), page);
    auto* noteLayout = new QVBoxLayout(noteGroup);
    auto* note = pageDescription(
        tr("QTextDocument 启动快、资源占用低；WebEngine 支持 "
           "highlight.js 语法高亮、KaTeX 公式和更完整的网页排版，"
           "但会显著增加内存和发布包体积。QML 原生块渲染会在 "
           "Widget 主窗口中嵌入一个共享的 Quick 消息流，消息正文、"
           "代码和表格不使用 WebEngine。独立 QML 前端固定使用 "
           "该原生渲染方案，不受此下拉框影响。"),
        noteGroup);
    noteLayout->addWidget(note);
    layout->addWidget(noteGroup);
    layout->addStretch(1);
    return page;
}

QWidget* SettingsDialog::createAppearancePage()
{
    auto* scroll = new QScrollArea(m_pages);
    scroll->setObjectName(QStringLiteral("settingsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* page = new QWidget(scroll);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(36, 28, 48, 34);
    layout->setSpacing(16);
    layout->addWidget(pageTitle(tr("外观与背景"), page));
    layout->addWidget(pageDescription(
        tr("调整语义颜色、字体、圆角和全局背景图片，然后保存为"
           "新的自定义主题。"), page));

    auto* languageGroup = settingsGroup(tr("界面语言"), page);
    auto* languageForm = settingsForm();
    m_language = new QComboBox(languageGroup);
    m_language->setObjectName(
        QStringLiteral("InterfaceLanguageSelector"));
    for (const QString& language :
         AppPresets::interfaceLanguageIds()) {
        m_language->addItem(
            AppPresets::interfaceLanguageLabel(language), language);
    }
    m_language->setToolTip(
        tr("语言更改将在重新启动程序后生效。"));
    languageForm->addRow(tr("语言"), m_language);
    languageGroup->setLayout(languageForm);
    layout->addWidget(languageGroup);

    m_currentThemeLabel = new QLabel(page);
    m_currentThemeLabel->setObjectName(QStringLiteral("currentThemeSummary"));
    layout->addWidget(m_currentThemeLabel);

    auto* identityGroup = settingsGroup(tr("主题身份"), page);
    auto* identityForm = settingsForm();
    m_themeName = new QLineEdit(identityGroup);
    m_themeName->setPlaceholderText(tr("例如：午夜霓虹"));
    identityForm->addRow(tr("新主题名称"), m_themeName);
    identityGroup->setLayout(identityForm);
    layout->addWidget(identityGroup);

    auto* colorGroup = settingsGroup(tr("语义颜色"), page);
    auto* colorGrid = new QGridLayout(colorGroup);
    colorGrid->setHorizontalSpacing(14);
    colorGrid->setVerticalSpacing(10);
    auto addColor = [this, colorGrid](const QString& title,
                                      QPushButton*& target,
                                      int row, int column) {
        auto* cell = new QWidget(colorGrid->parentWidget());
        auto* cellLayout = new QVBoxLayout(cell);
        cellLayout->setContentsMargins(0, 0, 0, 0);
        cellLayout->setSpacing(5);
        auto* label = new QLabel(title, cell);
        label->setObjectName(QStringLiteral("fieldLabel"));
        cellLayout->addWidget(label);
        auto* button = new ColorSwatchButton(cell);
        target = button;
        cellLayout->addWidget(button);
        colorGrid->addWidget(cell, row, column);
        connect(button, &QPushButton::clicked, this,
            [this, button, title]() { chooseColor(button, title); });
    };
    addColor(tr("应用背景"), m_backgroundColor, 0, 0);
    addColor(tr("侧栏"), m_sidebarColor, 0, 1);
    addColor(tr("消息表面"), m_surfaceColor, 0, 2);
    addColor(tr("用户消息"), m_userSurfaceColor, 1, 0);
    addColor(tr("代码区域"), m_codeSurfaceColor, 1, 1);
    addColor(tr("正文文字"), m_textColor, 1, 2);
    addColor(tr("强调色"), m_accentColor, 2, 0);
    addColor(tr("成功色"), m_successColor, 2, 1);
    addColor(tr("错误色"), m_errorColor, 2, 2);
    layout->addWidget(colorGroup);

    auto* typeGroup = settingsGroup(tr("字体与圆角"), page);
    auto* typeRow = new QHBoxLayout(typeGroup);
    typeRow->setSpacing(22);
    auto* typeForm = settingsForm();
    m_sansFont = new QFontComboBox(typeGroup);
    m_sansFont->setObjectName(QStringLiteral("SansFontSelector"));
    typeForm->addRow(tr("界面字体"), m_sansFont);
    m_monoFont = new QFontComboBox(typeGroup);
    m_monoFont->setObjectName(QStringLiteral("MonoFontSelector"));
    m_monoFont->setFontFilters(QFontComboBox::MonospacedFonts);
    typeForm->addRow(tr("等宽字体"), m_monoFont);
    m_bodySize = new QSpinBox(typeGroup);
    m_bodySize->setRange(8, 28);
    m_bodySize->setSuffix(QStringLiteral(" pt"));
    typeForm->addRow(tr("正文字号"), m_bodySize);
    m_codeSize = new QSpinBox(typeGroup);
    m_codeSize->setRange(8, 28);
    m_codeSize->setSuffix(QStringLiteral(" pt"));
    typeForm->addRow(tr("代码字号"), m_codeSize);
    m_titleSize = new QSpinBox(typeGroup);
    m_titleSize->setRange(10, 36);
    m_titleSize->setSuffix(QStringLiteral(" pt"));
    typeForm->addRow(tr("标题字号"), m_titleSize);

    auto* radiusForm = settingsForm();
    m_radiusSmall = new QSpinBox(typeGroup);
    m_radiusSmall->setRange(0, 32);
    m_radiusSmall->setSuffix(QStringLiteral(" px"));
    radiusForm->addRow(tr("控件圆角"), m_radiusSmall);
    m_radiusCard = new QSpinBox(typeGroup);
    m_radiusCard->setRange(0, 40);
    m_radiusCard->setSuffix(QStringLiteral(" px"));
    radiusForm->addRow(tr("卡片圆角"), m_radiusCard);
    m_radiusPill = new QSpinBox(typeGroup);
    m_radiusPill->setRange(0, 40);
    m_radiusPill->setSuffix(QStringLiteral(" px"));
    radiusForm->addRow(tr("胶囊圆角"), m_radiusPill);
    typeRow->addLayout(typeForm, 1);
    typeRow->addLayout(radiusForm, 1);
    layout->addWidget(typeGroup);

    auto* imageGroup = settingsGroup(tr("全局背景图片"), page);
    auto* imageLayout = new QVBoxLayout(imageGroup);
    auto* imageForm = settingsForm();
    auto* imageRow = new QWidget(imageGroup);
    auto* imageRowLayout = new QHBoxLayout(imageRow);
    imageRowLayout->setContentsMargins(0, 0, 0, 0);
    imageRowLayout->setSpacing(8);
    m_backgroundImage = new QLineEdit(imageRow);
    m_backgroundImage->setReadOnly(true);
    m_backgroundImage->setPlaceholderText(
        tr("选择 JPG、PNG、WebP 等图片"));
    imageRowLayout->addWidget(m_backgroundImage, 1);
    auto* browse = new QPushButton(tr("选择图片"), imageRow);
    browse->setObjectName(QStringLiteral("secondaryButton"));
    connect(browse, &QPushButton::clicked,
            this, &SettingsDialog::browseBackgroundImage);
    imageRowLayout->addWidget(browse);
    auto* clear = new QPushButton(tr("清除"), imageRow);
    clear->setObjectName(QStringLiteral("secondaryButton"));
    connect(clear, &QPushButton::clicked,
            this, &SettingsDialog::clearBackgroundImage);
    imageRowLayout->addWidget(clear);
    imageForm->addRow(tr("图片"), imageRow);

    m_backgroundFit = new QComboBox(imageGroup);
    m_backgroundFit->addItem(tr("覆盖窗口"), QStringLiteral("cover"));
    m_backgroundFit->addItem(tr("完整显示"), QStringLiteral("contain"));
    m_backgroundFit->addItem(tr("平铺"), QStringLiteral("tile"));
    imageForm->addRow(tr("缩放方式"), m_backgroundFit);

    m_backgroundImageOpacity = new QSpinBox(imageGroup);
    m_backgroundImageOpacity->setRange(0, 100);
    m_backgroundImageOpacity->setSuffix(QStringLiteral(" %"));
    imageForm->addRow(tr("图片强度"), m_backgroundImageOpacity);

    m_backgroundImageBlur = new QSpinBox(imageGroup);
    m_backgroundImageBlur->setRange(0, 40);
    m_backgroundImageBlur->setSuffix(QStringLiteral(" px"));
    imageForm->addRow(tr("背景模糊"), m_backgroundImageBlur);

    m_panelOpacity = new QSpinBox(imageGroup);
    m_panelOpacity->setRange(35, 100);
    m_panelOpacity->setSuffix(QStringLiteral(" %"));
    imageForm->addRow(
        tr("编辑区/预览区不透明度"), m_panelOpacity);
    imageLayout->addLayout(imageForm);

    m_imagePreview = new QLabel(imageGroup);
    m_imagePreview->setObjectName(QStringLiteral("backgroundImagePreview"));
    m_imagePreview->setMinimumHeight(150);
    m_imagePreview->setAlignment(Qt::AlignCenter);
    m_imagePreview->setText(tr("尚未选择背景图片"));
    imageLayout->addWidget(m_imagePreview);

    auto* themeActions = new QHBoxLayout;
    themeActions->setSpacing(8);
    themeActions->addStretch(1);
    m_deleteThemeButton = new QPushButton(
        tr("删除主题"), imageGroup);
    m_deleteThemeButton->setObjectName(QStringLiteral("dangerButton"));
    connect(m_deleteThemeButton, &QPushButton::clicked,
            this, &SettingsDialog::deleteCurrentTheme);
    themeActions->addWidget(m_deleteThemeButton);

    m_newThemeButton = new QPushButton(
        tr("新增主题"), imageGroup);
    m_newThemeButton->setObjectName(QStringLiteral("secondaryButton"));
    connect(m_newThemeButton, &QPushButton::clicked,
            this, &SettingsDialog::createNewTheme);
    themeActions->addWidget(m_newThemeButton);

    m_saveThemeButton = new QPushButton(
        tr("保存修改"), imageGroup);
    m_saveThemeButton->setObjectName(QStringLiteral("primaryButton"));
    connect(m_saveThemeButton, &QPushButton::clicked,
            this, &SettingsDialog::saveThemeChanges);
    themeActions->addWidget(m_saveThemeButton);
    imageLayout->addLayout(themeActions);
    layout->addWidget(imageGroup);
    layout->addStretch(1);

    scroll->setWidget(page);
    return scroll;
}

AppConfig SettingsDialog::config() const
{
    AppConfig result;
    result.provider = m_provider->currentData().toString();
    result.endpoint = normalizedChatEndpoint(QUrl(m_endpoint->text().trimmed()));
    result.model = m_model->currentText().trimmed();
    result.interfaceLanguage = m_language->currentData().toString();
    result.markdownRenderer = m_markdownRenderer->currentData().toString();
    result.apiKey = m_apiKey->text().trimmed();
    result.rememberApiKey = m_rememberKey->isChecked();
    result.systemPrompt = m_systemPrompt->toPlainText().trimmed();
    result.stream = m_stream->isChecked();
    result.temperature = m_temperature->value();
    result.maxTokens = m_maxTokens->value();
    return result;
}

void SettingsDialog::accept()
{
    const QUrl endpoint(m_endpoint->text().trimmed());
    if (!endpoint.isValid()
        || (endpoint.scheme() != QStringLiteral("http")
            && endpoint.scheme() != QStringLiteral("https"))
        || endpoint.host().isEmpty()) {
        m_categoryList->setCurrentRow(0);
        QMessageBox::warning(this, tr("接口地址无效"),
            tr("请输入完整的 HTTP 或 HTTPS 接口地址。"));
        return;
    }
    if (m_model->currentText().trimmed().isEmpty()) {
        m_categoryList->setCurrentRow(0);
        QMessageBox::warning(this, tr("缺少模型"),
            tr("请选择或填写模型名称。"));
        return;
    }
    if (m_embedded) {
        emit embeddedAccepted();
        return;
    }
    QDialog::accept();
}

void SettingsDialog::reject()
{
    if (m_embedded) {
        emit embeddedCanceled();
        return;
    }
    QDialog::reject();
}

void SettingsDialog::populateFromConfig(const AppConfig& config)
{
    m_populating = true;
    const int providerIndex = m_provider->findData(config.provider);
    m_provider->setCurrentIndex(providerIndex >= 0 ? providerIndex : 0);
    m_endpoint->setText(config.endpoint.toString());
    setModelSuggestions(config.provider, config.model);
    const int languageIndex = m_language->findData(
        AppPresets::normalizeInterfaceLanguage(
            config.interfaceLanguage));
    m_language->setCurrentIndex(languageIndex >= 0 ? languageIndex : 0);
    const int rendererIndex = m_markdownRenderer->findData(
        config.markdownRenderer);
    m_markdownRenderer->setCurrentIndex(rendererIndex >= 0 ? rendererIndex : 0);
    m_apiKey->setText(config.apiKey);
    m_rememberKey->setChecked(config.rememberApiKey);
    m_systemPrompt->setPlainText(config.systemPrompt);
    m_stream->setChecked(config.stream);
    m_temperature->setValue(config.temperature);
    m_maxTokens->setValue(config.maxTokens);
    m_populating = false;
    m_apiKey->setEnabled(config.provider != QStringLiteral("ollama"));
    populateAppearance();
}

void SettingsDialog::populateAppearance()
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    const bool custom = theme->currentThemeIsCustom();
    m_currentThemeLabel->setText(custom
        ? tr("当前自定义主题：%1").arg(theme->currentThemeName())
        : tr("当前基础主题：%1 · 保存修改会创建自定义副本")
              .arg(theme->currentThemeName()));
    m_themeName->setText(custom
        ? theme->currentThemeName()
        : tr("%1 自定义").arg(theme->currentThemeName()));
    m_saveThemeButton->setText(custom
        ? tr("保存修改")
        : tr("保存为自定义主题"));
    m_deleteThemeButton->setEnabled(custom);
    m_deleteThemeButton->setToolTip(custom
        ? tr("删除当前自定义主题")
        : tr("内置主题不能删除"));
    setColorButton(m_backgroundColor,
                   theme->color(QStringLiteral("appBackground")));
    setColorButton(m_sidebarColor,
                   theme->color(QStringLiteral("appSidebar")));
    setColorButton(m_surfaceColor,
                   theme->color(QStringLiteral("appSurface")));
    setColorButton(m_userSurfaceColor,
                   theme->color(QStringLiteral("appUserSurface")));
    setColorButton(m_codeSurfaceColor,
                   theme->color(QStringLiteral("appCodeSurface")));
    setColorButton(m_textColor,
                   theme->color(QStringLiteral("appText")));
    setColorButton(m_accentColor,
                   theme->color(QStringLiteral("appAccent")));
    setColorButton(m_successColor,
                   theme->color(QStringLiteral("appSuccess")));
    setColorButton(m_errorColor,
                   theme->color(QStringLiteral("appError")));

    m_sansFont->setCurrentFont(QFont(theme->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"))));
    m_monoFont->setCurrentFont(QFont(theme->stringValue(
        QStringLiteral("typography.familyMono"),
        QStringLiteral("Consolas"))));
    m_bodySize->setValue(pointSizeFromTheme(theme->stringValue(
        QStringLiteral("typography.sizeBody"), QStringLiteral("10pt")), 10));
    m_codeSize->setValue(pointSizeFromTheme(theme->stringValue(
        QStringLiteral("typography.sizeCode"), QStringLiteral("10pt")), 10));
    m_titleSize->setValue(pointSizeFromTheme(theme->stringValue(
        QStringLiteral("typography.sizeTitle"), QStringLiteral("14pt")), 14));
    m_radiusSmall->setValue(pixelSizeFromTheme(theme->stringValue(
        QStringLiteral("dimension.radiusSmall"), QStringLiteral("8px")), 8));
    m_radiusCard->setValue(pixelSizeFromTheme(theme->stringValue(
        QStringLiteral("dimension.radiusCard"), QStringLiteral("14px")), 14));
    m_radiusPill->setValue(pixelSizeFromTheme(theme->stringValue(
        QStringLiteral("dimension.radiusPill"), QStringLiteral("10px")), 10));

    m_backgroundImage->setText(theme->backgroundImagePath());
    const int fitIndex = m_backgroundFit->findData(theme->backgroundImageFit());
    m_backgroundFit->setCurrentIndex(fitIndex >= 0 ? fitIndex : 0);
    m_backgroundImageOpacity->setValue(theme->backgroundImageOpacity());
    m_backgroundImageBlur->setValue(theme->backgroundImageBlur());
    m_panelOpacity->setValue(theme->panelOpacity());
    updateImagePreview();
}

void SettingsDialog::onProviderChanged()
{
    if (m_populating) {
        return;
    }
    const QString provider = m_provider->currentData().toString();
    const QUrl endpoint = AppPresets::defaultEndpoint(provider);
    if (!endpoint.isEmpty()) {
        m_endpoint->setText(endpoint.toString());
    } else if (m_endpoint->text().trimmed().isEmpty()) {
        m_endpoint->setPlaceholderText(
            QStringLiteral("https://your-host/v1/chat/completions"));
    }
    setModelSuggestions(provider, AppPresets::defaultModel(provider));
    m_apiKey->setEnabled(provider != QStringLiteral("ollama"));
    if (provider == QStringLiteral("ollama")) {
        m_apiKey->clear();
    }
}

void SettingsDialog::setModelSuggestions(
    const QString& provider, const QString& selected)
{
    const QString previous = selected.isEmpty()
        ? m_model->currentText() : selected;
    m_model->clear();
    m_model->addItems(AppPresets::suggestedModels(provider));
    if (!previous.isEmpty() && m_model->findText(previous) < 0) {
        m_model->addItem(previous);
    }
    const int index = m_model->findText(previous);
    if (index >= 0) {
        m_model->setCurrentIndex(index);
    } else {
        m_model->setEditText(previous);
    }
}

void SettingsDialog::chooseColor(
    QPushButton* button, const QString& label)
{
    if (!button) {
        return;
    }
    const QColor selected = QColorDialog::getColor(
        colorButtonValue(button), this, label);
    if (selected.isValid()) {
        setColorButton(button, selected);
    }
}

void SettingsDialog::setColorButton(
    QPushButton* button, const QColor& color)
{
    if (!button) {
        return;
    }
    button->setProperty("selectedColor", color);
    if (auto* swatch = dynamic_cast<ColorSwatchButton*>(button)) {
        swatch->setColor(color);
    }
}

QColor SettingsDialog::colorButtonValue(const QPushButton* button) const
{
    return button
        ? button->property("selectedColor").value<QColor>() : QColor();
}

void SettingsDialog::browseBackgroundImage()
{
    const QString fileName = QFileDialog::getOpenFileName(
        this, tr("选择界面背景图片"), QString(),
        tr("图片 (*.png *.jpg *.jpeg *.webp *.bmp *.gif);;"
           "所有文件 (*.*)"));
    if (fileName.isEmpty()) {
        return;
    }
    m_backgroundImage->setText(fileName);
    updateImagePreview();
}

void SettingsDialog::clearBackgroundImage()
{
    m_backgroundImage->clear();
    updateImagePreview();
}

void SettingsDialog::updateImagePreview()
{
    const QString path = m_backgroundImage->text().trimmed();
    QPixmap preview(path);
    if (path.isEmpty() || preview.isNull()) {
        m_imagePreview->setPixmap(QPixmap());
        m_imagePreview->setText(tr("尚未选择背景图片"));
        return;
    }
    m_imagePreview->setText(QString());
    m_imagePreview->setPixmap(preview.scaled(
        m_imagePreview->width() > 100 ? m_imagePreview->width() - 8 : 560,
        150, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
}

ThemeStyleOptions SettingsDialog::appearanceOptions() const
{
    ThemeStyleOptions options;
    options.name = m_themeName->text().trimmed();
    options.background = colorButtonValue(m_backgroundColor);
    options.sidebar = colorButtonValue(m_sidebarColor);
    options.surface = colorButtonValue(m_surfaceColor);
    options.userSurface = colorButtonValue(m_userSurfaceColor);
    options.codeSurface = colorButtonValue(m_codeSurfaceColor);
    options.text = colorButtonValue(m_textColor);
    options.accent = colorButtonValue(m_accentColor);
    options.success = colorButtonValue(m_successColor);
    options.error = colorButtonValue(m_errorColor);
    options.familySans = m_sansFont->currentFont().family();
    options.familyMono = m_monoFont->currentFont().family();
    options.bodySize = m_bodySize->value();
    options.codeSize = m_codeSize->value();
    options.titleSize = m_titleSize->value();
    options.radiusSmall = m_radiusSmall->value();
    options.radiusCard = m_radiusCard->value();
    options.radiusPill = m_radiusPill->value();
    options.backgroundImagePath = m_backgroundImage->text().trimmed();
    options.backgroundImageFit =
        m_backgroundFit->currentData().toString();
    options.backgroundImageOpacity = m_backgroundImageOpacity->value();
    options.backgroundImageBlur = m_backgroundImageBlur->value();
    options.panelOpacity = m_panelOpacity->value();
    return options;
}

void SettingsDialog::saveThemeChanges()
{
    DesignThemeManager* manager = DesignThemeManager::instance();
    const ThemeStyleOptions options = appearanceOptions();
    QString error;
    bool saved = false;
    if (manager->currentThemeIsCustom()) {
        saved = manager->updateCustomTheme(
            manager->currentThemeId(), options, &error);
    } else {
        saved = manager->saveCustomTheme(options, nullptr, &error);
    }
    if (!saved) {
        QMessageBox::warning(this, tr("主题保存失败"), error);
        return;
    }

    populateAppearance();
    QMessageBox::information(
        this, tr("主题已保存"),
        tr("“%1”的修改已保存并应用。")
            .arg(options.name));
}

void SettingsDialog::createNewTheme()
{
    ThemeStyleOptions options = appearanceOptions();
    DesignThemeManager* manager = DesignThemeManager::instance();
    if (manager->currentThemeIsCustom()
        && options.name == manager->currentThemeName()) {
        options.name += tr(" 副本");
        m_themeName->setText(options.name);
    }
    if (options.name.trimmed().isEmpty()) {
        QMessageBox::warning(this, tr("缺少主题名称"),
            tr("请先填写新主题名称。"));
        return;
    }

    QString themeId;
    QString error;
    if (!manager->saveCustomTheme(options, &themeId, &error)) {
        QMessageBox::warning(this, tr("主题创建失败"), error);
        return;
    }
    populateAppearance();
    QMessageBox::information(
        this, tr("主题已新增"),
        tr("“%1”已创建并应用，可从侧栏主题列表继续切换。")
            .arg(options.name));
}

void SettingsDialog::deleteCurrentTheme()
{
    DesignThemeManager* manager = DesignThemeManager::instance();
    if (!manager->currentThemeIsCustom()) {
        return;
    }
    const QString name = manager->currentThemeName();
    if (QMessageBox::question(
            this, tr("删除主题"),
            tr("确定删除自定义主题“%1”吗？此操作会同时删除"
               "主题文件和复制到主题目录的背景图片。").arg(name),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    QString error;
    if (!manager->deleteCustomTheme(manager->currentThemeId(), &error)) {
        QMessageBox::warning(this, tr("删除失败"), error);
        return;
    }
    populateAppearance();
    QMessageBox::information(
        this, tr("主题已删除"),
        tr("“%1”已删除，界面已切换到内置主题“%2”。")
            .arg(name, manager->currentThemeName()));
}


