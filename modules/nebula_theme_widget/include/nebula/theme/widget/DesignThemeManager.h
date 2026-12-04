#pragma once

#include <QColor>
#include <QIcon>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

class DesignSystem;
class QFileSystemWatcher;
class QTimer;

/**
 * @brief 主题清单中的一条可选项。
 *
 * 多个 UI 主题可以共享同一个令牌文件，通过 mode 选择不同的
 * $value-<mode> 集合；display 信息只用于界面展示。
 */
struct UiThemeDefinition {
    QString id;
    QString name;
    QString description;
    QString file;
    QString mode;
    bool custom = false;
    /// 内置背景主题可复用基础主题文件，只额外记录图片与遮罩参数。
    QString backgroundImage;
    QString backgroundImageFit;
    int backgroundImageOpacity = -1;
    int backgroundImageBlur = -1;
    int panelOpacity = -1;
};

/**
 * @brief 设置窗口创建自定义主题时提交的可编辑外观参数。
 *
 * 未显式提供的派生颜色会基于这里的背景、表面、文本和强调色重新计算。
 * 背景图片会在保存时复制到主题资源目录，避免源文件移动后失效。
 */
struct ThemeStyleOptions {
    QString name;
    QColor background;
    QColor sidebar;
    QColor surface;
    QColor userSurface;
    QColor codeSurface;
    QColor text;
    QColor accent;
    QColor success;
    QColor error;
    QString familySans;
    QString familyMono;
    int bodySize = 10;
    int codeSize = 10;
    int titleSize = 14;
    int radiusSmall = 8;
    int radiusCard = 14;
    int radiusPill = 10;
    QString backgroundImagePath;
    QString backgroundImageFit = QStringLiteral("cover");
    int backgroundImageOpacity = 80;
    int backgroundImageBlur = 16;
    int panelOpacity = 90;
};

/**
 * @brief 应用界面主题服务。
 *
 * 该服务把设计令牌文件转换为运行时资源：
 * 1. 读取 manifest 和 design_system；
 * 2. 将旧主题或缺失令牌映射到统一的 Nebula 语义令牌；
 * 3. 用令牌展开 app.qss 模板；
 * 4. 将新样式、调色板和图标应用到 QApplication。
 *
 * 实例由 QApplication 拥有，避免静态 QObject 在应用销毁后再次析构。
 */
class DesignThemeManager : public QObject
{
    Q_OBJECT

public:
    static DesignThemeManager* instance();

    /// 读取主题清单并恢复上一次选择的主题。
    bool initialize();
    /// 返回 manifest 顺序的主题列表。
    QVector<UiThemeDefinition> themes() const;
    QString currentThemeId() const;
    QString currentThemeName() const;
    QString currentMode() const;
    QString applicationStyleSheet() const;
    QString applicationName() const;
    QString brandGlyph() const;
    /// 当前 QSS 模板是否来自 EXE 同目录的外部 app.qss。
    bool usesExternalStyleTemplate() const;
    /// 外部模板路径；不存在时仍返回预期路径，便于界面提示。
    QString styleTemplatePath() const;
    /// 查询语义颜色；tokenPath 可以省略 color. 前缀。
    QColor color(const QString& tokenPath,
                 const QColor& fallback = QColor()) const;
    /// 查询字体、尺寸或资源字符串。
    QString stringValue(const QString& tokenPath,
                        const QString& fallback = QString()) const;
    /// 根据主题强调色动态生成窗口图标。
    QIcon applicationIcon() const;
    /// 自定义主题保存目录；主题列表会在启动和保存后扫描该目录。
    QString customThemeDirectory() const;
    /// 当前主题配置的全局背景图信息；路径为空表示纯色背景。
    QString backgroundImagePath() const;
    QString backgroundImageFit() const;
    int backgroundImageOpacity() const;
    int backgroundImageBlur() const;
    int panelOpacity() const;
    bool hasBackgroundImage() const;
    /**
     * @brief 以当前主题展开后的完整令牌为基础创建自定义主题。
     *
     * themeId 返回新主题的稳定 id。创建成功后立即加载并选中该主题。
     */
    bool saveCustomTheme(const ThemeStyleOptions& options,
                         QString* themeId = nullptr,
                         QString* error = nullptr);
    /// 更新已有自定义主题；内置主题不能原地覆盖。
    bool updateCustomTheme(const QString& themeId,
                           const ThemeStyleOptions& options,
                           QString* error = nullptr);
    /// 删除用户自定义主题并自动切换到内置主题。
    bool deleteCustomTheme(const QString& themeId, QString* error = nullptr);
    bool currentThemeIsCustom() const;

public slots:
    /// 切换主题并广播 themeChanged；失败时保留原主题。
    bool selectTheme(const QString& themeId);
    /// 重新读取外部模板、展开令牌并应用；读取失败时自动回退内置模板。
    bool reloadApplicationStyle();

signals:
    void themeChanged(const QString& themeId);
    void themeLoadError(const QString& message);
    /// 外部 QSS 文件变化或回退到内置模板时发出。
    void styleTemplateChanged(const QString& path, bool external);

private:
    explicit DesignThemeManager(QObject* parent = nullptr);

    /// 读取 :/themes/manifest.json，只接受文件实际存在的条目。
    bool loadManifest();
    /// 扫描用户目录中的自定义主题 JSON，并补充到 manifest 结果之后。
    void loadCustomThemes();
    /// 扫描 EXE 同目录、开发树或覆盖目录中的外部 ThemePack。
    void loadThemePacks();
    bool saveCustomThemeInternal(const ThemeStyleOptions& options,
                                 const QString& replaceThemeId,
                                 QString* themeId,
                                 QString* error);
    /// 加载 design_system、映射语义令牌并展开 QSS。
    bool loadTheme(const UiThemeDefinition& definition);
    /// 优先读取 EXE 同目录 app.qss；不可用时返回编译期内置模板。
    QString readStyleTemplate();
    /// 监听 EXE 目录和外部 app.qss 的创建、修改与删除。
    void setupStyleWatcher();
    /// 为旧主题补充当前界面所依赖的统一语义颜色。
    void ensureSemanticTokens();
    /// 把只有 default 的尺寸/字体令牌补齐到当前模式。
    void ensureModeValues(const QString& mode);
    /// 生成 QPalette、字体、QSS 和窗口图标并应用。
    void applyToApplication();
    const UiThemeDefinition* findTheme(const QString& themeId) const;

    QVector<UiThemeDefinition> m_themes;
    DesignSystem* m_designSystem;
    QString m_currentThemeId;
    QString m_currentThemeName;
    QString m_currentMode;
    QString m_styleSheet;
    QString m_styleTemplatePath;
    QString m_customThemeDirectory;
    QString m_backgroundImagePath;
    QString m_backgroundImageFit = QStringLiteral("cover");
    int m_backgroundImageOpacity = 80;
    int m_backgroundImageBlur = 16;
    int m_panelOpacity = 90;
    QFileSystemWatcher* m_styleWatcher;
    QTimer* m_styleReloadTimer;
    bool m_usingExternalStyle = false;
    // 主题实例由应用统一回收，这里不保存所有权。
    bool m_initialized = false;
};


