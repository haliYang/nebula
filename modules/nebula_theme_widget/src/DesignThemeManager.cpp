#include "nebula/theme/widget/DesignThemeManager.h"

#include "AppStyleTemplate.h"
#include "nebula/design/Design.h"
#include "nebula/theme/ThemePack.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFont>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

#include <algorithm>

namespace {
constexpr qint64 kMaxExternalStyleBytes = 2 * 1024 * 1024;

void initializeThemeResources()
{
    static const bool initialized = []() {
        Q_INIT_RESOURCE(themes);
        return true;
    }();
    Q_UNUSED(initialized)
}

// 设计令牌不存在时不要触发 DesignSystem 的警告，先通过 findToken 检查。
QColor tokenColor(const DesignSystem* system, const QString& path)
{
    if (!system || !system->findToken(path)) {
        return QColor();
    }
    return system->resolveColor(path);
}

QColor firstColor(const DesignSystem* system, const QStringList& paths)
{
    // 兼容新旧主题的多个候选路径，按优先级返回第一个有效颜色。
    for (const QString& path : paths) {
        const QColor value = tokenColor(system, path);
        if (value.isValid()) {
            return value;
        }
    }
    return QColor();
}

QColor opaqueOver(const QColor& color, const QColor& background)
{
    // Windows 主题中的半透明导航色需要合成为不透明色，避免 QSS 在不同
    // 容器上出现不一致的透底效果。
    if (!color.isValid()) {
        return background;
    }
    if (color.alpha() == 255 || !background.isValid()) {
        QColor opaque = color;
        opaque.setAlpha(255);
        return opaque;
    }

    const qreal alpha = color.alphaF();
    return QColor(
        qRound(color.red() * alpha + background.red() * (1.0 - alpha)),
        qRound(color.green() * alpha + background.green() * (1.0 - alpha)),
        qRound(color.blue() * alpha + background.blue() * (1.0 - alpha)));
}

QColor mix(const QColor& first, const QColor& second, qreal ratio)
{
    // ratio 表示 second 的占比，统一用这个约定推导表面、悬停和状态色。
    const qreal clamped = qBound(0.0, ratio, 1.0);
    return QColor(
        qRound(first.red() * (1.0 - clamped) + second.red() * clamped),
        qRound(first.green() * (1.0 - clamped) + second.green() * clamped),
        qRound(first.blue() * (1.0 - clamped) + second.blue() * clamped));
}

QColor contrastText(const QColor& background)
{
    const double luminance =
        0.2126 * background.redF()
        + 0.7152 * background.greenF()
        + 0.0722 * background.blueF();
    return luminance > 0.55
        ? QColor(QStringLiteral("#111820"))
        : QColor(QStringLiteral("#F7FAFE"));
}

bool isDark(const QColor& color)
{
    return color.lightnessF() < 0.48;
}

QString cssColor(const QColor& color)
{
    return color.name(QColor::HexArgb);
}

void ensureGroup(DesignSystem* system, const QString& groupName)
{
    if (!system->group(groupName)) {
        system->addGroup(new TokenGroup(groupName, system));
    }
}

void addColorToken(DesignSystem* system, const QString& name,
                   const QColor& value, const QString& mode)
{
    // 已存在的主题令牌优先，只有旧主题缺少语义名时才补默认值。
    ensureGroup(system, QStringLiteral("color"));
    TokenGroup* group = system->group(QStringLiteral("color"));
    if (group->containsToken(name)) {
        return;
    }
    DesignToken* token = group->findOrCreateToken(name, QStringLiteral("color"));
    const DesignTokenValue colorValue = DesignTokenValue::fromColor(value);
    token->setValue(QStringLiteral("default"), colorValue);
    if (!mode.isEmpty() && mode != QStringLiteral("default")) {
        token->setValue(mode, colorValue);
    }
}

void addTextToken(DesignSystem* system, const QString& groupName,
                  const QString& name, const QString& type,
                  const QString& value, const QString& mode)
{
    ensureGroup(system, groupName);
    TokenGroup* group = system->group(groupName);
    if (group->containsToken(name)) {
        return;
    }
    DesignToken* token = group->findOrCreateToken(name, type);
    DesignTokenValue tokenValue = DesignTokenValue::fromString(value);
    if (type == QStringLiteral("dimension")) {
        tokenValue = DesignTokenValue::fromDimension(value);
    } else if (type == QStringLiteral("asset")) {
        tokenValue = DesignTokenValue::fromAsset(value);
    }
    token->setValue(QStringLiteral("default"), tokenValue);
    if (!mode.isEmpty() && mode != QStringLiteral("default")) {
        token->setValue(mode, tokenValue);
    }
}

int pointSizeFromToken(const DesignSystem* system,
                       const QString& path, int fallback)
{
    QString value = system->resolveString(path);
    value.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool ok = false;
    const int size = value.trimmed().toInt(&ok);
    return ok ? size : fallback;
}

void insertTokenJson(QJsonObject& object, const QStringList& parts,
                     int index, const QJsonObject& tokenJson)
{
    if (index < 0 || index >= parts.size()) {
        return;
    }
    if (index == parts.size() - 1) {
        object.insert(parts.at(index), tokenJson);
        return;
    }

    QJsonObject child = object.value(parts.at(index)).toObject();
    insertTokenJson(child, parts, index + 1, tokenJson);
    object.insert(parts.at(index), child);
}

bool replaceTokenValue(QJsonObject& object, const QStringList& parts,
                       int index, const QJsonValue& value)
{
    if (index < 0 || index >= parts.size()) {
        return false;
    }
    if (index == parts.size() - 1) {
        QJsonObject token = object.value(parts.at(index)).toObject();
        if (token.isEmpty()) {
            return false;
        }
        token.insert(QStringLiteral("$value"), value);
        object.insert(parts.at(index), token);
        return true;
    }

    QJsonObject child = object.value(parts.at(index)).toObject();
    if (!replaceTokenValue(child, parts, index + 1, value)) {
        return false;
    }
    object.insert(parts.at(index), child);
    return true;
}

QJsonObject flattenedDesignSystem(const DesignSystem* system,
                                  const QString& mode)
{
    QJsonObject result;
    result.insert(QStringLiteral("$schema"),
                  QStringLiteral("https://tokens-studio.github.io/sd-transforms"));
    result.insert(QStringLiteral("name"), QStringLiteral("Nebula Custom Theme"));
    result.insert(QStringLiteral("version"), QStringLiteral("1.0.0"));

    const QList<DesignToken*> tokens = system->findAllTokens();
    for (DesignToken* token : tokens) {
        const QString path = DesignToken::getTokenPathDirect(token);
        if (path.isEmpty()) {
            continue;
        }
        const DesignTokenValue value = system->resolveToken(path, mode);
        const QJsonObject valueJson = value.toJson();
        QJsonObject tokenJson;
        tokenJson.insert(QStringLiteral("$type"),
                         token->type().isEmpty()
                             ? valueJson.value(QStringLiteral("$type"))
                             : QJsonValue(token->type()));
        tokenJson.insert(QStringLiteral("$value"),
                         valueJson.value(QStringLiteral("$value")));
        insertTokenJson(result, path.split(QLatin1Char('.')), 0, tokenJson);
    }
    return result;
}

void overrideColor(QJsonObject& designSystem, const QString& path,
                   const QColor& color)
{
    if (color.isValid()) {
        replaceTokenValue(designSystem, path.split(QLatin1Char('.')), 0,
                          color.name(QColor::HexRgb));
    }
}

void overrideString(QJsonObject& designSystem, const QString& path,
                    const QString& value)
{
    if (!value.isEmpty()) {
        replaceTokenValue(designSystem, path.split(QLatin1Char('.')), 0, value);
    }
}

QString rgbaCss(const QColor& color, int alpha)
{
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(qBound(0, alpha, 255));
}
}

DesignThemeManager* DesignThemeManager::instance()
{
    static DesignThemeManager* manager = new DesignThemeManager(qApp);
    return manager;
}

DesignThemeManager::DesignThemeManager(QObject* parent)
    : QObject(parent)
    , m_designSystem(new DesignSystem(this))
    , m_styleWatcher(new QFileSystemWatcher(this))
    , m_styleReloadTimer(new QTimer(this))
{
    m_styleTemplatePath = QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("app.qss"));
    m_customThemeDirectory = QDir(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .filePath(QStringLiteral("themes"));
    m_styleReloadTimer->setSingleShot(true);
    m_styleReloadTimer->setInterval(120);
    connect(m_styleReloadTimer, &QTimer::timeout,
        this, &DesignThemeManager::reloadApplicationStyle);
}

bool DesignThemeManager::initialize()
{
    if (m_initialized) {
        return true;
    }
    initializeThemeResources();
    if (!loadManifest() || m_themes.isEmpty()) {
        emit themeLoadError(QStringLiteral("没有可用的界面主题资源"));
        return false;
    }
    setupStyleWatcher();

    // 环境变量适合截图、开发和自动化测试；它只覆盖当前进程。
    const QString environmentTheme =
        qEnvironmentVariable("NEBULA_THEME").trimmed();
    QString savedTheme = environmentTheme;
    if (savedTheme.isEmpty()) {
        savedTheme = QSettings()
            .value(QStringLiteral("appearance/theme"),
                   m_themes.first().id).toString();
    }
    if (!findTheme(savedTheme)) {
        savedTheme = m_themes.first().id;
    }

    if (!environmentTheme.isEmpty()) {
        const UiThemeDefinition* definition = findTheme(savedTheme);
        if (!definition || !loadTheme(*definition)) {
            return false;
        }
        applyToApplication();
        m_initialized = true;
        emit themeChanged(m_currentThemeId);
        return true;
    }

    m_initialized = selectTheme(savedTheme);
    return m_initialized;
}

QVector<UiThemeDefinition> DesignThemeManager::themes() const
{
    return m_themes;
}

QString DesignThemeManager::currentThemeId() const
{
    return m_currentThemeId;
}

QString DesignThemeManager::currentThemeName() const
{
    return m_currentThemeName;
}

QString DesignThemeManager::currentMode() const
{
    return m_currentMode;
}

QString DesignThemeManager::applicationStyleSheet() const
{
    return m_styleSheet;
}

QString DesignThemeManager::applicationName() const
{
    return stringValue(QStringLiteral("asset.image.appName"),
                       QStringLiteral("NEBULA"));
}

QString DesignThemeManager::brandGlyph() const
{
    return stringValue(QStringLiteral("asset.image.brandGlyph"),
                       QStringLiteral("N"));
}

bool DesignThemeManager::usesExternalStyleTemplate() const
{
    return m_usingExternalStyle;
}

QString DesignThemeManager::styleTemplatePath() const
{
    return m_styleTemplatePath;
}

QColor DesignThemeManager::color(
    const QString& tokenPath, const QColor& fallback) const
{
    if (!m_designSystem) {
        return fallback;
    }
    const QString path = tokenPath.contains(QLatin1Char('.'))
        ? tokenPath
        : QStringLiteral("color.") + tokenPath;
    const QColor value = tokenColor(m_designSystem, path);
    return value.isValid() ? value : fallback;
}

QString DesignThemeManager::stringValue(
    const QString& tokenPath, const QString& fallback) const
{
    if (!m_designSystem) {
        return fallback;
    }
    const QString path = tokenPath.contains(QLatin1Char('.'))
        ? tokenPath
        : QStringLiteral("color.") + tokenPath;
    if (!m_designSystem->findToken(path)) {
        return fallback;
    }
    const QString value = m_designSystem->resolveString(path);
    return value.isEmpty() ? fallback : value;
}

QIcon DesignThemeManager::applicationIcon() const
{
    const QPixmap source(
        QStringLiteral(":/themes/nebula-app.png"));
    if (!source.isNull()) {
        QIcon result;
        for (int size : {16, 20, 24, 32, 40, 48, 64, 128, 256}) {
            result.addPixmap(source.scaled(
                size, size,
                Qt::KeepAspectRatio,
                Qt::SmoothTransformation));
        }
        return result;
    }

    QPixmap pixmap(96, 96);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);

    // 运行时图标与 EXE 内嵌 ICO 使用同一套品牌图形：深色圆角底、
    // 白色品牌字母和右下角的薄荷色点缀。
    QLinearGradient gradient(10, 8, 86, 88);
    gradient.setColorAt(0.0, QColor(QStringLiteral("#2B2D32")));
    gradient.setColorAt(1.0, QColor(QStringLiteral("#111214")));
    painter.setPen(QPen(QColor(QStringLiteral("#3B3D42")), 1));
    painter.setBrush(gradient);
    painter.drawRoundedRect(QRectF(5, 5, 86, 86), 20, 20);

    QFont font = QApplication::font();
    font.setFamily(QStringLiteral("Segoe UI"));
    font.setPixelSize(45);
    font.setWeight(QFont::Bold);
    painter.setFont(font);
    painter.setPen(QColor(QStringLiteral("#F7F7F5")));
    painter.drawText(QRect(5, 2, 86, 86),
                     Qt::AlignCenter, brandGlyph());

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(QStringLiteral("#73D5B0")));
    painter.drawEllipse(QPointF(75, 75), 4.5, 4.5);
    return QIcon(pixmap);
}

QString DesignThemeManager::customThemeDirectory() const
{
    return m_customThemeDirectory;
}

QString DesignThemeManager::backgroundImagePath() const
{
    return m_backgroundImagePath;
}

QString DesignThemeManager::backgroundImageFit() const
{
    return m_backgroundImageFit;
}

int DesignThemeManager::backgroundImageOpacity() const
{
    return m_backgroundImageOpacity;
}

int DesignThemeManager::backgroundImageBlur() const
{
    return m_backgroundImageBlur;
}

int DesignThemeManager::panelOpacity() const
{
    return m_panelOpacity;
}

bool DesignThemeManager::hasBackgroundImage() const
{
    return !m_backgroundImagePath.isEmpty()
        && QFile::exists(m_backgroundImagePath);
}

bool DesignThemeManager::saveCustomTheme(
    const ThemeStyleOptions& options, QString* themeId, QString* error)
{
    return saveCustomThemeInternal(options, QString(), themeId, error);
}

bool DesignThemeManager::updateCustomTheme(
    const QString& themeId, const ThemeStyleOptions& options, QString* error)
{
    const UiThemeDefinition* definition = findTheme(themeId);
    if (!definition || !definition->custom) {
        if (error) {
            *error = QStringLiteral("只能保存到已有的自定义主题。");
        }
        return false;
    }
    return saveCustomThemeInternal(options, themeId, nullptr, error);
}

bool DesignThemeManager::deleteCustomTheme(
    const QString& themeId, QString* error)
{
    const UiThemeDefinition* definition = findTheme(themeId);
    if (!definition || !definition->custom) {
        if (error) {
            *error = QStringLiteral("内置主题不能删除。");
        }
        return false;
    }

    const QString themeFile = definition->file;
    QString storedImage;
    QFile sourceFile(themeFile);
    if (sourceFile.open(QIODevice::ReadOnly)) {
        const QJsonDocument document =
            QJsonDocument::fromJson(sourceFile.readAll());
        storedImage = document.object()
            .value(QStringLiteral("custom_style")).toObject()
            .value(QStringLiteral("backgroundImage")).toString();
        // Windows 不允许删除仍被 QFile 打开的文件。
        sourceFile.close();
    }

    const bool deletingCurrent = themeId == m_currentThemeId;
    if (!QFile::remove(themeFile)) {
        if (error) {
            *error = QStringLiteral("无法删除主题文件：%1").arg(themeFile);
        }
        return false;
    }

    const QString assetDirectory = QDir(m_customThemeDirectory)
        .filePath(QStringLiteral("assets"));
    const QFileInfo imageInfo(storedImage);
    if (!storedImage.isEmpty()
        && QFileInfo(imageInfo.absolutePath()).canonicalFilePath()
            == QFileInfo(assetDirectory).canonicalFilePath()) {
        QFile::remove(storedImage);
    }

    loadManifest();
    if (!deletingCurrent) {
        return true;
    }

    QString fallback;
    for (const UiThemeDefinition& candidate : m_themes) {
        if (!candidate.custom) {
            fallback = candidate.id == QStringLiteral("nebula-dark")
                ? candidate.id : (fallback.isEmpty()
                    ? candidate.id : fallback);
        }
    }
    if (fallback.isEmpty() || !selectTheme(fallback)) {
        if (error) {
            *error = QStringLiteral("主题已删除，但没有可回退的内置主题。");
        }
        return false;
    }
    return true;
}

bool DesignThemeManager::currentThemeIsCustom() const
{
    const UiThemeDefinition* definition = findTheme(m_currentThemeId);
    return definition && definition->custom;
}

bool DesignThemeManager::saveCustomThemeInternal(
    const ThemeStyleOptions& options, const QString& replaceThemeId,
    QString* themeId, QString* error)
{
    const QString name = options.name.trimmed();
    if (name.isEmpty()) {
        if (error) {
            *error = QStringLiteral("主题名称不能为空。");
        }
        return false;
    }

    QDir customDirectory(m_customThemeDirectory);
    if (!customDirectory.mkpath(QStringLiteral("assets"))) {
        if (error) {
            *error = QStringLiteral("无法创建自定义主题目录。");
        }
        return false;
    }

    QString id = replaceThemeId.trimmed();
    if (!id.isEmpty()) {
        const UiThemeDefinition* existing = findTheme(id);
        if (!existing || !existing->custom) {
            if (error) {
                *error = QStringLiteral("不能覆盖内置主题。");
            }
            return false;
        }
    } else {
        id = QStringLiteral("custom-")
            + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    }

    QString storedImagePath;
    QString oldStoredImage;
    if (!replaceThemeId.isEmpty()) {
        QFile oldFile(customDirectory.filePath(
            replaceThemeId + QStringLiteral(".json")));
        if (oldFile.open(QIODevice::ReadOnly)) {
            oldStoredImage = QJsonDocument::fromJson(oldFile.readAll())
                .object().value(QStringLiteral("custom_style")).toObject()
                .value(QStringLiteral("backgroundImage")).toString();
        }
    }

    const QString sourcePath = options.backgroundImagePath;
    if (!sourcePath.isEmpty()) {
        if (!QFile::exists(sourcePath)) {
            if (error) {
                *error = QStringLiteral("背景图片不存在：%1").arg(sourcePath);
            }
            return false;
        }

        if (sourcePath == oldStoredImage) {
            storedImagePath = oldStoredImage;
        } else {
            QString suffix = QFileInfo(sourcePath).suffix().toLower();
            if (suffix.isEmpty()) {
                suffix = QStringLiteral("img");
            }
            storedImagePath = customDirectory.filePath(
                QStringLiteral("assets/%1-background-%2.%3")
                    .arg(id)
                    .arg(QDateTime::currentMSecsSinceEpoch())
                    .arg(suffix));

            QFile source(sourcePath);
            QSaveFile destination(storedImagePath);
            if (!source.open(QIODevice::ReadOnly)
                || !destination.open(QIODevice::WriteOnly)) {
                if (error) {
                    *error = QStringLiteral("无法复制背景图片：%1").arg(sourcePath);
                }
                return false;
            }
            const QByteArray imageBytes = source.readAll();
            if (imageBytes.isEmpty()
                || destination.write(imageBytes) != imageBytes.size()
                || !destination.commit()) {
                if (error) {
                    *error = QStringLiteral("背景图片写入失败：%1").arg(sourcePath);
                }
                return false;
            }
        }
    }

    const QColor background = options.background.isValid()
        ? options.background : color(QStringLiteral("appBackground"));
    const QColor sidebar = options.sidebar.isValid()
        ? options.sidebar : color(QStringLiteral("appSidebar"), background);
    const QColor surface = options.surface.isValid()
        ? options.surface : color(QStringLiteral("appSurface"), background);
    const QColor text = options.text.isValid()
        ? options.text : contrastText(background);
    const QColor accent = options.accent.isValid()
        ? options.accent : color(QStringLiteral("appAccent"));
    const QColor userSurface = options.userSurface.isValid()
        ? options.userSurface : mix(surface, accent, 0.12);
    const QColor codeSurface = options.codeSurface.isValid()
        ? options.codeSurface
        : mix(background, QColor(Qt::black), isDark(background) ? 0.32 : 0.06);
    const QColor success = options.success.isValid()
        ? options.success : color(QStringLiteral("appSuccess"));
    const QColor errorColor = options.error.isValid()
        ? options.error : color(QStringLiteral("appError"));
    const QColor hover = mix(surface, text, isDark(background) ? 0.08 : 0.045);
    const QColor selected = mix(surface, accent, 0.2);
    const QColor border = mix(background, text, 0.14);
    const QColor raised =
        mix(surface, isDark(background) ? QColor(Qt::white) : QColor(Qt::black),
            isDark(background) ? 0.06 : 0.025);

    QJsonObject designSystem = flattenedDesignSystem(
        m_designSystem, m_currentMode);
    overrideColor(designSystem, QStringLiteral("color.appBackground"),
                  background);
    overrideColor(designSystem, QStringLiteral("color.appSidebar"), sidebar);
    overrideColor(designSystem, QStringLiteral("color.appSurface"), surface);
    overrideColor(designSystem, QStringLiteral("color.appSurfaceRaised"),
                  raised);
    overrideColor(designSystem, QStringLiteral("color.appText"), text);
    overrideColor(designSystem, QStringLiteral("color.appTextMuted"),
                  mix(text, background, 0.45));
    overrideColor(designSystem, QStringLiteral("color.appTextFaint"),
                  mix(text, background, 0.62));
    overrideColor(designSystem, QStringLiteral("color.appBorder"), border);
    overrideColor(designSystem, QStringLiteral("color.appBorderStrong"),
                  mix(border, text, 0.22));
    overrideColor(designSystem, QStringLiteral("color.appAccent"), accent);
    overrideColor(designSystem, QStringLiteral("color.appAccentHover"),
                  accent.lighter(112));
    overrideColor(designSystem, QStringLiteral("color.appAccentPressed"),
                  accent.darker(114));
    overrideColor(designSystem, QStringLiteral("color.appAccentText"),
                  contrastText(accent));
    overrideColor(designSystem, QStringLiteral("color.appUserSurface"),
                  userSurface);
    overrideColor(designSystem, QStringLiteral("color.appUserBorder"),
                  mix(userSurface, accent, 0.42));
    overrideColor(designSystem, QStringLiteral("color.appInput"), raised);
    overrideColor(designSystem, QStringLiteral("color.appHover"), hover);
    overrideColor(designSystem, QStringLiteral("color.appSelected"), selected);
    overrideColor(designSystem, QStringLiteral("color.appSelection"),
                  mix(surface, accent, 0.36));
    overrideColor(designSystem, QStringLiteral("color.appCodeSurface"),
                  codeSurface);
    overrideColor(designSystem, QStringLiteral("color.appCodeText"),
                  mix(text, background, 0.08));
    overrideColor(designSystem, QStringLiteral("color.appError"), errorColor);
    overrideColor(designSystem, QStringLiteral("color.appErrorSurface"),
                  mix(surface, errorColor, 0.14));
    overrideColor(designSystem, QStringLiteral("color.appSuccess"), success);
    overrideColor(designSystem, QStringLiteral("color.appSuccessSurface"),
                  mix(surface, success, 0.14));
    overrideColor(designSystem, QStringLiteral("color.appScrollbar"),
                  mix(surface, text, 0.24));
    overrideColor(designSystem, QStringLiteral("color.appScrollbarHover"),
                  mix(surface, text, 0.36));
    overrideColor(designSystem, QStringLiteral("color.appDisabledText"),
                  mix(text, background, 0.68));
    overrideColor(designSystem, QStringLiteral("color.appTooltip"),
                  isDark(background)
                    ? mix(background, QColor(Qt::black), 0.22)
                    : QColor(QStringLiteral("#252C36")));
    overrideColor(designSystem, QStringLiteral("color.appTooltipText"),
                  QColor(QStringLiteral("#F7FAFE")));

    const QString sans = options.familySans.trimmed().isEmpty()
        ? QStringLiteral("Microsoft YaHei UI")
        : options.familySans.trimmed();
    const QString mono = options.familyMono.trimmed().isEmpty()
        ? QStringLiteral("Consolas")
        : options.familyMono.trimmed();
    overrideString(designSystem, QStringLiteral("typography.familySans"), sans);
    overrideString(designSystem, QStringLiteral("typography.familyMono"), mono);
    overrideString(designSystem, QStringLiteral("typography.sizeBody"),
                   QStringLiteral("%1pt").arg(qBound(8, options.bodySize, 28)));
    overrideString(designSystem, QStringLiteral("typography.sizeCode"),
                   QStringLiteral("%1pt").arg(qBound(8, options.codeSize, 28)));
    overrideString(designSystem, QStringLiteral("typography.sizeTitle"),
                   QStringLiteral("%1pt").arg(qBound(10, options.titleSize, 36)));
    overrideString(designSystem, QStringLiteral("typography.sizeSmall"),
                   QStringLiteral("%1pt").arg(
                       qMax(8, options.bodySize - 2)));
    overrideString(designSystem, QStringLiteral("dimension.radiusSmall"),
                   QStringLiteral("%1px").arg(
                       qBound(0, options.radiusSmall, 32)));
    overrideString(designSystem, QStringLiteral("dimension.radiusCard"),
                   QStringLiteral("%1px").arg(
                       qBound(0, options.radiusCard, 40)));
    overrideString(designSystem, QStringLiteral("dimension.radiusPill"),
                   QStringLiteral("%1px").arg(
                       qBound(0, options.radiusPill, 40)));

    QJsonObject customStyle;
    customStyle.insert(QStringLiteral("backgroundImage"), storedImagePath);
    customStyle.insert(QStringLiteral("backgroundImageFit"),
                       options.backgroundImageFit);
    customStyle.insert(QStringLiteral("backgroundImageOpacity"),
                       qBound(0, options.backgroundImageOpacity, 100));
    customStyle.insert(QStringLiteral("backgroundImageBlur"),
                       qBound(0, options.backgroundImageBlur, 40));
    customStyle.insert(QStringLiteral("panelOpacity"),
                       qBound(35, options.panelOpacity, 100));

    QJsonObject document;
    document.insert(QStringLiteral("theme_id"), id);
    document.insert(QStringLiteral("theme_name"), name);
    document.insert(QStringLiteral("base_theme_id"), m_currentThemeId);
    document.insert(QStringLiteral("description"),
                    QStringLiteral("由“%1”定制的界面主题。")
                        .arg(m_currentThemeName));
    document.insert(QStringLiteral("design_system"), designSystem);
    document.insert(QStringLiteral("custom_style"), customStyle);

    const QString filePath = customDirectory.filePath(id + QStringLiteral(".json"));
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QStringLiteral("无法写入主题文件：%1").arg(file.errorString());
        }
        return false;
    }
    const QByteArray data = QJsonDocument(document).toJson(
        QJsonDocument::Indented);
    if (file.write(data) != data.size() || !file.commit()) {
        if (error) {
            *error = QStringLiteral("主题文件写入失败：%1").arg(file.errorString());
        }
        return false;
    }

    const QString assetDirectory = customDirectory.filePath(
        QStringLiteral("assets"));
    if (!oldStoredImage.isEmpty()
        && oldStoredImage != storedImagePath
        && QFileInfo(QFileInfo(oldStoredImage).absolutePath()).canonicalFilePath()
            == QFileInfo(assetDirectory).canonicalFilePath()) {
        QFile::remove(oldStoredImage);
    }

    loadManifest();
    if (themeId) {
        *themeId = id;
    }
    if (!selectTheme(id)) {
        if (error) {
            *error = QStringLiteral("新主题已保存，但加载失败。");
        }
        return false;
    }
    return true;
}

bool DesignThemeManager::selectTheme(const QString& themeId)
{
    const UiThemeDefinition* definition = findTheme(themeId);
    if (!definition) {
        emit themeLoadError(
            QStringLiteral("主题不存在：%1").arg(themeId));
        return false;
    }
    if (!loadTheme(*definition)) {
        return false;
    }

    QSettings settings;
    settings.setValue(QStringLiteral("appearance/theme"), themeId);
    applyToApplication();
    emit themeChanged(themeId);
    return true;
}

bool DesignThemeManager::reloadApplicationStyle()
{
    if (!m_designSystem || m_currentThemeId.isEmpty()) {
        return false;
    }

    const bool previousSourceWasExternal = m_usingExternalStyle;
    const QString styleTemplate = readStyleTemplate();
    const QString resolved =
        m_designSystem->resolveTemplate(styleTemplate, m_currentMode);
    if (resolved.trimmed().isEmpty()) {
        emit themeLoadError(QStringLiteral("外部 app.qss 无法生成有效样式"));
        return false;
    }

    const bool changed = resolved != m_styleSheet
        || previousSourceWasExternal != m_usingExternalStyle;
    m_styleSheet = resolved;
    setupStyleWatcher();
    if (changed) {
        applyToApplication();
        emit styleTemplateChanged(m_styleTemplatePath, m_usingExternalStyle);
    }
    return true;
}

bool DesignThemeManager::loadManifest()
{
    m_themes.clear();
    QFile file(QStringLiteral(":/themes/manifest.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        emit themeLoadError(
            QStringLiteral("主题清单解析失败：%1")
                .arg(parseError.errorString()));
        return false;
    }

    // 清单允许缺省主题；无效文件条目直接跳过，避免启动时出现空选项。
    const QJsonArray themes =
        document.object().value(QStringLiteral("themes")).toArray();
    for (const QJsonValue& value : themes) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject object = value.toObject();
        UiThemeDefinition definition;
        definition.id = object.value(QStringLiteral("id")).toString().trimmed();
        definition.name = object.value(QStringLiteral("name")).toString().trimmed();
        definition.description =
            object.value(QStringLiteral("description")).toString();
        definition.file = object.value(QStringLiteral("file")).toString();
        definition.mode = object.value(QStringLiteral("mode")).toString();
        definition.backgroundImage =
            object.value(QStringLiteral("backgroundImage")).toString();
        definition.backgroundImageFit =
            object.value(QStringLiteral("backgroundImageFit")).toString();
        definition.backgroundImageOpacity =
            object.contains(QStringLiteral("backgroundImageOpacity"))
                ? object.value(QStringLiteral("backgroundImageOpacity")).toInt()
                : -1;
        definition.backgroundImageBlur =
            object.contains(QStringLiteral("backgroundImageBlur"))
                ? object.value(QStringLiteral("backgroundImageBlur")).toInt()
                : -1;
        definition.panelOpacity =
            object.contains(QStringLiteral("panelOpacity"))
                ? object.value(QStringLiteral("panelOpacity")).toInt()
                : -1;
        if (definition.id.isEmpty() || definition.name.isEmpty()
            || definition.file.isEmpty()
            || !QFile::exists(definition.file)) {
            continue;
        }
        m_themes.append(definition);
    }
    loadThemePacks();
    loadCustomThemes();
    return !m_themes.isEmpty();
}

void DesignThemeManager::loadThemePacks()
{
    if (qEnvironmentVariableIsSet("NEBULA_DISABLE_THEME_PACKS")) {
        return;
    }

    QStringList roots;
    const QString overrideDirectory =
        qEnvironmentVariable("NEBULA_THEME_PACK_DIR").trimmed();
    if (!overrideDirectory.isEmpty()) {
        roots.append(overrideDirectory);
    }
    const QString applicationDirectory =
        QCoreApplication::applicationDirPath();
    roots
        << QDir(applicationDirectory).filePath(
               QStringLiteral("plugins/themes"))
        << QDir(applicationDirectory).filePath(
               QStringLiteral("../plugins/themes"));

    QStringList errors;
    const QVector<Nebula::Theme::ThemePackTheme> packedThemes =
        Nebula::Theme::ThemePackLoader::scan(roots, &errors);
    for (const QString& error : errors) {
        emit themeLoadError(error);
    }
    for (const Nebula::Theme::ThemePackTheme& packed : packedThemes) {
        UiThemeDefinition definition;
        definition.id = packed.id;
        definition.name = packed.name;
        definition.description = packed.description;
        definition.file = packed.filePath;
        definition.mode = packed.mode;
        definition.backgroundImage = packed.backgroundImagePath;
        definition.backgroundImageFit = packed.backgroundImageFit;
        definition.backgroundImageOpacity = packed.backgroundImageOpacity;
        definition.backgroundImageBlur = packed.backgroundImageBlur;
        definition.panelOpacity = packed.panelOpacity;

        auto existing = std::find_if(
            m_themes.begin(), m_themes.end(),
            [&definition](const UiThemeDefinition& item) {
                return item.id == definition.id;
            });
        if (existing == m_themes.end()) {
            m_themes.append(definition);
        } else {
            // ThemePacks override identical qrc IDs while the embedded entry
            // remains the fallback when the external pack is absent.
            *existing = definition;
        }
    }
}

void DesignThemeManager::loadCustomThemes()
{
    QDir directory(m_customThemeDirectory);
    if (!directory.exists()) {
        return;
    }

    const QFileInfoList files = directory.entryInfoList(
        {QStringLiteral("*.json")}, QDir::Files, QDir::Time);
    for (const QFileInfo& fileInfo : files) {
        QFile file(fileInfo.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        QJsonParseError parseError;
        const QJsonDocument document =
            QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError
            || !document.isObject()) {
            continue;
        }

        const QJsonObject object = document.object();
        UiThemeDefinition definition;
        definition.id = object.value(QStringLiteral("theme_id"))
            .toString().trimmed();
        definition.name = object.value(QStringLiteral("theme_name"))
            .toString().trimmed();
        definition.description = object.value(QStringLiteral("description"))
            .toString();
        definition.file = fileInfo.absoluteFilePath();
        definition.mode = QStringLiteral("default");
        definition.custom = true;
        if (definition.id.isEmpty() || definition.name.isEmpty()
            || !object.value(QStringLiteral("design_system")).isObject()) {
            continue;
        }

        const bool duplicate = std::any_of(
            m_themes.cbegin(), m_themes.cend(),
            [&definition](const UiThemeDefinition& existing) {
                return existing.id == definition.id;
            });
        if (!duplicate) {
            m_themes.append(definition);
        }
    }
}

bool DesignThemeManager::loadTheme(const UiThemeDefinition& definition)
{
    // 主题文件可以独立存在，也可以由设计数据库导出后包装在 design_system 字段中。
    QFile file(definition.file);
    if (!file.open(QIODevice::ReadOnly)) {
        emit themeLoadError(
            QStringLiteral("无法读取主题文件：%1").arg(definition.file));
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        emit themeLoadError(
            QStringLiteral("主题 JSON 解析失败：%1")
                .arg(parseError.errorString()));
        return false;
    }

    // 项目同时存在直接 design_system 和数据库导出的双层包装格式。
    QJsonObject designSystemJson =
        document.object().value(QStringLiteral("design_system")).toObject();
    if (designSystemJson.contains(QStringLiteral("design_system"))
        && designSystemJson.value(QStringLiteral("design_system")).isObject()) {
        designSystemJson =
            designSystemJson.value(QStringLiteral("design_system")).toObject();
    }
    if (designSystemJson.isEmpty()
        || !m_designSystem->loadFromJson(designSystemJson)) {
        emit themeLoadError(
            QStringLiteral("主题缺少可用的 design_system：%1")
                .arg(definition.name));
        return false;
    }

    // 模式不存在时回退到 default，而不是留下无法解析的 token。
    QString mode = definition.mode;
    if (mode.isEmpty()) {
        mode = QStringLiteral("default");
    }
    if (!m_designSystem->availableModes().contains(mode)) {
        mode = m_designSystem->availableModes().contains(QStringLiteral("default"))
            ? QStringLiteral("default")
            : m_designSystem->availableModes().value(0, QStringLiteral("default"));
    }
    const QJsonObject customStyle =
        document.object().value(QStringLiteral("custom_style")).toObject();
    m_backgroundImagePath = definition.backgroundImage.isEmpty()
        ? customStyle.value(QStringLiteral("backgroundImage")).toString()
        : definition.backgroundImage;
    if (!m_backgroundImagePath.isEmpty()
        && !QFile::exists(m_backgroundImagePath)) {
        m_backgroundImagePath.clear();
    }
    m_backgroundImageFit = !definition.backgroundImageFit.isEmpty()
        ? definition.backgroundImageFit
        : customStyle.value(QStringLiteral("backgroundImageFit"))
            .toString(QStringLiteral("cover"));
    m_backgroundImageOpacity = definition.backgroundImageOpacity >= 0
        ? definition.backgroundImageOpacity
        : customStyle.value(QStringLiteral("backgroundImageOpacity"))
            .toInt(80);
    m_backgroundImageBlur = definition.backgroundImageBlur >= 0
        ? definition.backgroundImageBlur
        : customStyle.value(QStringLiteral("backgroundImageBlur"))
            .toInt(16);
    m_panelOpacity = definition.panelOpacity >= 0
        ? definition.panelOpacity
        : customStyle.value(QStringLiteral("panelOpacity")).toInt(90);
    m_designSystem->setCurrentMode(mode);
    // ensureSemanticTokens() 会用 m_currentMode 补齐缺失的字体、尺寸和
    // 派生颜色。必须先切换到目标 mode，否则只提供颜色的精简主题会把
    // 字体令牌补到上一个主题的 mode，最终留下未展开的 typography.*。
    m_currentMode = mode;
    // 模式只定义了颜色时，仍需把字体和尺寸默认值复制到当前模式。
    ensureModeValues(mode);
    ensureSemanticTokens();

    // EXE 同目录 app.qss 优先；文件不存在、为空或过大时回退到内置模板。
    const QString styleTemplate = readStyleTemplate();
    m_styleSheet = m_designSystem->resolveTemplate(styleTemplate, mode);

    m_currentThemeId = definition.id;
    m_currentThemeName = definition.name;
    return true;
}

QString DesignThemeManager::readStyleTemplate()
{
    QFile external(m_styleTemplatePath);
    if (external.exists()) {
        if (external.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QByteArray bytes = external.read(kMaxExternalStyleBytes + 1);
            if (bytes.size() <= kMaxExternalStyleBytes
                && !bytes.trimmed().isEmpty()) {
                m_usingExternalStyle = true;
                return QString::fromUtf8(bytes);
            }
            emit themeLoadError(
                QStringLiteral("外部 app.qss 为空或超过 2MB，已回退内置模板"));
        } else {
            emit themeLoadError(
                QStringLiteral("无法读取外部 app.qss，已回退内置模板：%1")
                    .arg(external.errorString()));
        }
    }

    m_usingExternalStyle = false;
    return QString::fromUtf8(AppStyleTemplate::value);
}

void DesignThemeManager::setupStyleWatcher()
{
    const QString directory = QFileInfo(m_styleTemplatePath).absolutePath();
    if (!m_styleWatcher->directories().contains(directory)) {
        m_styleWatcher->addPath(directory);
    }

    // 文件被编辑器原子替换或删除后，QFileSystemWatcher 会移除 file watch，
    // 因此每次重载都重新校准文件监听路径。
    const bool externalExists = QFile::exists(m_styleTemplatePath);
    const bool watchingFile =
        m_styleWatcher->files().contains(m_styleTemplatePath);
    if (externalExists && !watchingFile) {
        m_styleWatcher->addPath(m_styleTemplatePath);
    } else if (!externalExists && watchingFile) {
        m_styleWatcher->removePath(m_styleTemplatePath);
    }

    disconnect(m_styleWatcher, nullptr, this, nullptr);
    connect(m_styleWatcher, &QFileSystemWatcher::fileChanged, this,
        [this](const QString&) { m_styleReloadTimer->start(); });
    connect(m_styleWatcher, &QFileSystemWatcher::directoryChanged, this,
        [this](const QString&) { m_styleReloadTimer->start(); });
}

void DesignThemeManager::ensureModeValues(const QString& mode)
{
    if (mode.isEmpty() || mode == QStringLiteral("default")) {
        return;
    }
    const QList<DesignToken*> tokens = m_designSystem->findAllTokens();
    for (DesignToken* token : tokens) {
        if (!token->hasMode(mode) && token->hasMode(QStringLiteral("default"))) {
            token->setValue(mode, token->value(QStringLiteral("default")));
        }
    }
}

void DesignThemeManager::ensureSemanticTokens()
{
    // 以下候选路径覆盖 QDTS、旧版 Nebula 和较完整的通用设计系统。
    QColor background = firstColor(m_designSystem, {
        QStringLiteral("color.appBackground"),
        QStringLiteral("color.background"),
        QStringLiteral("color.centralWidget_background"),
        QStringLiteral("color.base.secondary.secondaryDarkColor")
    });
    if (!background.isValid()) {
        background = QColor(QStringLiteral("#101318"));
    }

    QColor surface = firstColor(m_designSystem, {
        QStringLiteral("color.appSurface"),
        QStringLiteral("color.surface"),
        QStringLiteral("color.bar_background_color"),
        QStringLiteral("color.base.secondary.secondaryColor")
    });
    if (!surface.isValid()) {
        surface = mix(background, QColor(Qt::white), isDark(background) ? 0.08 : 0.72);
    }

    QColor raised = firstColor(m_designSystem, {
        QStringLiteral("color.appSurfaceRaised"),
        QStringLiteral("color.surface_alt"),
        QStringLiteral("color.input_bg"),
        QStringLiteral("color.switch_pushbutton_checked")
    });
    if (!raised.isValid()) {
        raised = mix(background, QColor(Qt::white), isDark(background) ? 0.14 : 0.9);
    }

    QColor sidebar = firstColor(m_designSystem, {
        QStringLiteral("color.appSidebar"),
        QStringLiteral("color.navigation_background")
    });
    sidebar = opaqueOver(sidebar, background);
    if (!sidebar.isValid()) {
        sidebar = mix(background, surface, 0.45);
    }

    QColor text = firstColor(m_designSystem, {
        QStringLiteral("color.appText"),
        QStringLiteral("color.text_primary"),
        QStringLiteral("color.text_primary_color")
    });
    if (!text.isValid()) {
        text = contrastText(background);
    }

    QColor muted = firstColor(m_designSystem, {
        QStringLiteral("color.appTextMuted"),
        QStringLiteral("color.text_secondary"),
        QStringLiteral("color.text_second_color")
    });
    if (!muted.isValid()) {
        muted = mix(text, background, 0.62);
    }

    QColor border = firstColor(m_designSystem, {
        QStringLiteral("color.appBorder"),
        QStringLiteral("color.border"),
        QStringLiteral("color.card_border_color")
    });
    border = opaqueOver(border, surface);
    if (!border.isValid()) {
        border = mix(background, text, 0.15);
    }

    QColor accent = firstColor(m_designSystem, {
        QStringLiteral("color.appAccent"),
        QStringLiteral("color.primary"),
        QStringLiteral("color.viewDetailBtn_color"),
        QStringLiteral("color.edittingLabel_background_color")
    });
    if (!accent.isValid()) {
        accent = QColor(QStringLiteral("#4F8DF7"));
    }

    QColor accentHover = firstColor(m_designSystem, {
        QStringLiteral("color.appAccentHover"),
        QStringLiteral("color.primary_hover")
    });
    if (!accentHover.isValid()) {
        accentHover = accent.lighter(112);
    }

    QColor accentPressed = firstColor(m_designSystem, {
        QStringLiteral("color.appAccentPressed"),
        QStringLiteral("color.primary_pressed")
    });
    if (!accentPressed.isValid()) {
        accentPressed = accent.darker(114);
    }

    QColor accentText = firstColor(m_designSystem, {
        QStringLiteral("color.appAccentText"),
        QStringLiteral("color.text_on_primary")
    });
    if (!accentText.isValid()) {
        accentText = contrastText(accent);
    }

    QColor success = firstColor(m_designSystem, {
        QStringLiteral("color.appSuccess"),
        QStringLiteral("color.success.500"),
        QStringLiteral("color.primary.500")
    });
    if (!success.isValid()) {
        success = QColor(QStringLiteral("#56C7A0"));
    }

    QColor error = firstColor(m_designSystem, {
        QStringLiteral("color.appError"),
        QStringLiteral("color.error.500"),
        QStringLiteral("color.base.semantic.danger")
    });
    if (!error.isValid()) {
        error = QColor(QStringLiteral("#E36A68"));
    }

    // 派生状态色保持与背景的对比度，同时不覆盖主题显式提供的颜色。
    const QColor textFaint = mix(muted, background, 0.55);
    const QColor borderStrong = mix(border, text, 0.2);
    const QColor input = raised;
    const QColor hover = firstColor(m_designSystem, {
        QStringLiteral("color.appHover"),
        QStringLiteral("color.list_item_hover"),
        QStringLiteral("color.toolBtn_hover_background")
    }).isValid()
        ? firstColor(m_designSystem, {
              QStringLiteral("color.appHover"),
              QStringLiteral("color.list_item_hover"),
              QStringLiteral("color.toolBtn_hover_background")})
        : mix(surface, text, isDark(background) ? 0.1 : 0.05);
    const QColor selected = firstColor(m_designSystem, {
        QStringLiteral("color.appSelected"),
        QStringLiteral("color.list_item_selected"),
        QStringLiteral("color.currentModeLabel_background_color")
    }).isValid()
        ? firstColor(m_designSystem, {
              QStringLiteral("color.appSelected"),
              QStringLiteral("color.list_item_selected"),
              QStringLiteral("color.currentModeLabel_background_color")})
        : mix(surface, accent, 0.2);
    const QColor scrollbar = firstColor(m_designSystem, {
        QStringLiteral("color.appScrollbar"),
        QStringLiteral("color.scrollbar")
    }).isValid()
        ? firstColor(m_designSystem, {
              QStringLiteral("color.appScrollbar"),
              QStringLiteral("color.scrollbar")})
        : mix(surface, text, 0.24);
    const QColor scrollbarHover = firstColor(m_designSystem, {
        QStringLiteral("color.appScrollbarHover"),
        QStringLiteral("color.scrollbar_hover")
    }).isValid()
        ? firstColor(m_designSystem, {
              QStringLiteral("color.appScrollbarHover"),
              QStringLiteral("color.scrollbar_hover")})
        : mix(scrollbar, text, 0.25);

    // 派生令牌只在原主题缺失时加入，因此完整主题仍拥有最终设计控制权。
    const QString mode = m_currentMode;
    addColorToken(m_designSystem, QStringLiteral("appBackground"), background, mode);
    addColorToken(m_designSystem, QStringLiteral("appSidebar"), sidebar, mode);
    addColorToken(m_designSystem, QStringLiteral("appSurface"), surface, mode);
    addColorToken(m_designSystem, QStringLiteral("appSurfaceRaised"), raised, mode);
    addColorToken(m_designSystem, QStringLiteral("appText"), text, mode);
    addColorToken(m_designSystem, QStringLiteral("appTextMuted"), muted, mode);
    addColorToken(m_designSystem, QStringLiteral("appTextFaint"), textFaint, mode);
    addColorToken(m_designSystem, QStringLiteral("appBorder"), border, mode);
    addColorToken(m_designSystem, QStringLiteral("appBorderStrong"), borderStrong, mode);
    addColorToken(m_designSystem, QStringLiteral("appAccent"), accent, mode);
    addColorToken(m_designSystem, QStringLiteral("appAccentHover"), accentHover, mode);
    addColorToken(m_designSystem, QStringLiteral("appAccentPressed"), accentPressed, mode);
    addColorToken(m_designSystem, QStringLiteral("appAccentText"), accentText, mode);
    addColorToken(m_designSystem, QStringLiteral("appUserSurface"),
                  mix(surface, accent, isDark(background) ? 0.14 : 0.1), mode);
    addColorToken(m_designSystem, QStringLiteral("appUserBorder"),
                  mix(border, accent, 0.38), mode);
    addColorToken(m_designSystem, QStringLiteral("appInput"), input, mode);
    addColorToken(m_designSystem, QStringLiteral("appHover"), hover, mode);
    addColorToken(m_designSystem, QStringLiteral("appSelected"), selected, mode);
    addColorToken(m_designSystem, QStringLiteral("appSelection"),
                  mix(surface, accent, 0.38), mode);
    addColorToken(m_designSystem, QStringLiteral("appCodeSurface"),
                  mix(background, QColor(Qt::black), isDark(background) ? 0.32 : 0.06),
                  mode);
    addColorToken(m_designSystem, QStringLiteral("appCodeText"),
                  mix(text, background, 0.08), mode);
    addColorToken(m_designSystem, QStringLiteral("appError"), error, mode);
    addColorToken(m_designSystem, QStringLiteral("appErrorSurface"),
                  mix(surface, error, 0.14), mode);
    addColorToken(m_designSystem, QStringLiteral("appSuccess"), success, mode);
    addColorToken(m_designSystem, QStringLiteral("appSuccessSurface"),
                  mix(surface, success, 0.14), mode);
    addColorToken(m_designSystem, QStringLiteral("appScrollbar"), scrollbar, mode);
    addColorToken(m_designSystem, QStringLiteral("appScrollbarHover"),
                  scrollbarHover, mode);
    addColorToken(m_designSystem, QStringLiteral("appDisabledText"),
                  mix(muted, background, 0.55), mode);
    addColorToken(m_designSystem, QStringLiteral("appTooltip"),
                  mix(background, QColor(Qt::black), isDark(background) ? 0.2 : 0.82),
                  mode);
    addColorToken(m_designSystem, QStringLiteral("appTooltipText"),
                  contrastText(mix(background, QColor(Qt::black),
                                   isDark(background) ? 0.2 : 0.82)),
                  mode);

    // 字体和尺寸是跨主题回退契约；各主题可通过同名 token 覆盖。
    const QString sans = QStringLiteral("Microsoft YaHei UI");
    const QString mono = QFontDatabase::systemFont(
        QFontDatabase::FixedFont).family();
    addTextToken(m_designSystem, QStringLiteral("typography"),
                 QStringLiteral("familySans"), QStringLiteral("string"),
                 sans, mode);
    addTextToken(m_designSystem, QStringLiteral("typography"),
                 QStringLiteral("familyMono"), QStringLiteral("string"),
                 mono, mode);
    addTextToken(m_designSystem, QStringLiteral("typography"),
                 QStringLiteral("sizeBody"), QStringLiteral("string"),
                 QStringLiteral("10pt"), mode);
    addTextToken(m_designSystem, QStringLiteral("typography"),
                 QStringLiteral("sizeSmall"), QStringLiteral("string"),
                 QStringLiteral("8.5pt"), mode);
    addTextToken(m_designSystem, QStringLiteral("typography"),
                 QStringLiteral("sizeCode"), QStringLiteral("string"),
                 QStringLiteral("10pt"), mode);
    addTextToken(m_designSystem, QStringLiteral("typography"),
                 QStringLiteral("sizeTitle"), QStringLiteral("string"),
                 QStringLiteral("14pt"), mode);
    addTextToken(m_designSystem, QStringLiteral("typography"),
                 QStringLiteral("sizeEmptyTitle"), QStringLiteral("string"),
                 QStringLiteral("21pt"), mode);
    addTextToken(m_designSystem, QStringLiteral("typography"),
                 QStringLiteral("sizeBrand"), QStringLiteral("string"),
                 QStringLiteral("12pt"), mode);
    addTextToken(m_designSystem, QStringLiteral("typography"),
                 QStringLiteral("sizeLogo"), QStringLiteral("string"),
                 QStringLiteral("17pt"), mode);

    addTextToken(m_designSystem, QStringLiteral("dimension"),
                 QStringLiteral("radiusSmall"), QStringLiteral("dimension"),
                 QStringLiteral("8px"), mode);
    addTextToken(m_designSystem, QStringLiteral("dimension"),
                 QStringLiteral("radiusCard"), QStringLiteral("dimension"),
                 QStringLiteral("13px"), mode);
    addTextToken(m_designSystem, QStringLiteral("dimension"),
                 QStringLiteral("radiusPill"), QStringLiteral("dimension"),
                 QStringLiteral("10px"), mode);
    addTextToken(m_designSystem, QStringLiteral("dimension"),
                 QStringLiteral("controlHeight"), QStringLiteral("dimension"),
                 QStringLiteral("32px"), mode);

    ensureGroup(m_designSystem, QStringLiteral("asset"));
    TokenGroup* assetGroup = m_designSystem->group(QStringLiteral("asset"));
    if (!assetGroup->containsSubgroup(QStringLiteral("image"))) {
        assetGroup->addSubgroup(
            new TokenGroup(QStringLiteral("image"), assetGroup));
    }
    TokenGroup* imageGroup = assetGroup->subgroup(QStringLiteral("image"));
    auto ensureAsset = [mode, imageGroup](const QString& name,
                                          const QString& value) {
        if (imageGroup->containsToken(name)) {
            return;
        }
        DesignToken* token =
            imageGroup->findOrCreateToken(name, QStringLiteral("asset"));
        const DesignTokenValue assetValue = DesignTokenValue::fromAsset(value);
        token->setValue(QStringLiteral("default"), assetValue);
        token->setValue(mode, assetValue);
    };
    ensureAsset(QStringLiteral("appName"), QStringLiteral("NEBULA"));
    ensureAsset(QStringLiteral("brandGlyph"), QStringLiteral("N"));
}

void DesignThemeManager::applyToApplication()
{
    if (!qApp) {
        return;
    }
    QPalette palette = qApp->palette();
    const QColor background = color(QStringLiteral("appBackground"));
    const QColor surface = color(QStringLiteral("appSurfaceRaised"));
    const QColor text = color(QStringLiteral("appText"));
    const QColor muted = color(QStringLiteral("appTextMuted"));
    const QColor accent = color(QStringLiteral("appAccent"));
    const QColor accentText = color(QStringLiteral("appAccentText"));
    const QColor tooltip = color(QStringLiteral("appTooltip"));
    const QColor tooltipText = color(QStringLiteral("appTooltipText"));

    palette.setColor(QPalette::Window, background);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, surface);
    palette.setColor(QPalette::AlternateBase, color(QStringLiteral("appSurface")));
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::Button, color(QStringLiteral("appSurfaceRaised")));
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, accentText);
    palette.setColor(QPalette::PlaceholderText, muted);
    palette.setColor(QPalette::ToolTipBase, tooltip);
    palette.setColor(QPalette::ToolTipText, tooltipText);
    // QSS 负责主要视觉，QPalette 负责原生菜单、选择框等默认绘制路径。
    qApp->setPalette(palette);

    const QString family = stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
    QFont appFont(family);
    appFont.setPointSize(pointSizeFromToken(
        m_designSystem, QStringLiteral("typography.sizeBody"), 10));
    qApp->setFont(appFont);

    // 有背景图时让主窗口和消息区透出底层图片，同时给侧栏、标题栏和输入区
    // 保留半透明主题表面，确保文字对比度不被图片破坏。
    QString applicationStyle = m_styleSheet;
    if (hasBackgroundImage()) {
        const int panelAlpha = qRound(m_panelOpacity * 2.55);
        const QColor panelBase = color(QStringLiteral("appBackground"));
        const QColor sidebarBase = color(QStringLiteral("appSidebar"), panelBase);
        applicationStyle += QStringLiteral(
            "\nQMainWindow { background-color: transparent; }"
            "\nQWidget#appRoot { background-color: transparent; }"
            "\nQFrame#conversationPane { background-color: %1; }"
            "\nQFrame#topBar { background-color: %2; }"
            "\nQFrame#composerArea { background-color: %2; }"
            "\nQFrame#sidebar { background-color: %3; }"
            "\nQGraphicsView#chatView { background: transparent; }")
            .arg(rgbaCss(panelBase, panelAlpha),
                 rgbaCss(panelBase, qMin(255, panelAlpha + 8)),
                 rgbaCss(sidebarBase, qMin(255, panelAlpha + 14)));
    }

    // 模板已经展开为完整 QSS；Qt 会增量重绘受影响控件，无需手动遍历 polish。
    qApp->setStyleSheet(applicationStyle);
    qApp->setWindowIcon(applicationIcon());
}

const UiThemeDefinition* DesignThemeManager::findTheme(
    const QString& themeId) const
{
    for (const UiThemeDefinition& theme : m_themes) {
        if (theme.id == themeId) {
            return &theme;
        }
    }
    return nullptr;
}



