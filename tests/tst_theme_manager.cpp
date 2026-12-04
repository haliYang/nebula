#include "nebula/theme/widget/DesignThemeManager.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStyleFactory>
#include <QtTest>

class ThemeManagerTest : public QObject
{
    Q_OBJECT

private slots:
    // Build the manager once with isolated QSettings and bundled resources.
    void initTestCase();
    // Switch through all built-in themes in one process to catch lifecycle bugs.
    void switchesAllThemes();
    // The original QDTS JSON uses different token names and needs semantic aliases.
    void qdtsLegacyTokensAreMapped();
    void widgetChromeFollowsRuntimeTheme();
    void externalStyleTemplateOverridesAndFallsBack();
    void createsCustomThemeWithBackgroundImage();
    void cleanupTestCase();
};

void ThemeManagerTest::initTestCase()
{
    QCoreApplication::setOrganizationName(QStringLiteral("NebulaTests"));
    QCoreApplication::setApplicationName(QStringLiteral("ThemeManagerTest"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(
        QSettings::IniFormat, QSettings::UserScope,
        QDir::tempPath() + QStringLiteral("/nebula-theme-tests"));
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    DesignThemeManager* manager = DesignThemeManager::instance();
    QDir(manager->customThemeDirectory()).removeRecursively();
    QVERIFY(manager->initialize());
    QCOMPARE(manager->themes().size(), 27);
}

void ThemeManagerTest::switchesAllThemes()
{
    DesignThemeManager* manager = DesignThemeManager::instance();
    const auto themes = manager->themes();
    const QStringList orderedIds = {
        QStringLiteral("nebula-dark"),
        QStringLiteral("nebula-dark-bg-img"),
        QStringLiteral("nebula-light"),
        QStringLiteral("nebula-light-bg-img"),
        QStringLiteral("nebula-forest"),
        QStringLiteral("nebula-forest-bg-img"),
        QStringLiteral("nebula-ocean"),
        QStringLiteral("nebula-ocean-bg-img"),
        QStringLiteral("neon-circuit"),
        QStringLiteral("neon-circuit-bg-img"),
        QStringLiteral("synthwave"),
        QStringLiteral("synthwave-bg-img"),
        QStringLiteral("aurora-lab"),
        QStringLiteral("aurora-lab-bg-img"),
        QStringLiteral("solar-flare"),
        QStringLiteral("matrix-terminal"),
        QStringLiteral("matrix-terminal-bg-img"),
        QStringLiteral("sakura-pulse"),
        QStringLiteral("qdts-light"),
        QStringLiteral("ember-noir"),
        QStringLiteral("ember-noir-bg-img"),
        QStringLiteral("visual-studio-dark"),
        QStringLiteral("visual-studio-light"),
        QStringLiteral("visual-studio-blue"),
        QStringLiteral("vscode-dark-modern"),
        QStringLiteral("vscode-light-modern"),
        QStringLiteral("vscode-blue")
    };
    QSet<QString> uniqueStyleSheets;
    QSet<QString> uniqueBackgrounds;
    QSet<QString> uniqueAccents;
    int baseThemeCount = 0;

    for (const QString& id : orderedIds) {
        QVERIFY2(manager->selectTheme(id), qPrintable(id));
        QCOMPARE(manager->currentThemeId(), id);
        QVERIFY(manager->color(QStringLiteral("appBackground")).isValid());
        QVERIFY(manager->color(QStringLiteral("appText")).isValid());
        QVERIFY(manager->color(QStringLiteral("appAccent")).isValid());
        QVERIFY(manager->applicationStyleSheet().size() > 1000);
        if (id.endsWith(QStringLiteral("-bg-img"))) {
            QVERIFY(manager->hasBackgroundImage());
        } else {
            QVERIFY(!manager->hasBackgroundImage());
            ++baseThemeCount;
            uniqueStyleSheets.insert(manager->applicationStyleSheet());
            uniqueBackgrounds.insert(
                manager->color(QStringLiteral("appBackground")).name());
            uniqueAccents.insert(
                manager->color(QStringLiteral("appAccent")).name());
        }
        const QRegularExpression tokenPattern(QStringLiteral(
            "\\{(color|dimension|typography|asset)\\.[^}]+\\}"));
        QStringList unresolved;
        auto matches =
            tokenPattern.globalMatch(manager->applicationStyleSheet());
        while (matches.hasNext()) {
            unresolved.append(matches.next().captured());
        }
        QVERIFY2(unresolved.isEmpty(),
                 qPrintable(QStringLiteral("%1：%2")
                     .arg(id, unresolved.join(QStringLiteral(", ")))));
        QVERIFY(qApp->styleSheet().size() > 1000);
    }

    QCOMPARE(uniqueStyleSheets.size(), baseThemeCount);
    QCOMPARE(uniqueBackgrounds.size(), baseThemeCount);
    QCOMPARE(uniqueAccents.size(), baseThemeCount);
    QCOMPARE(themes.size(), orderedIds.size());
    QVERIFY(manager->selectTheme(QStringLiteral("nebula-dark")));
}

void ThemeManagerTest::qdtsLegacyTokensAreMapped()
{
    DesignThemeManager* manager = DesignThemeManager::instance();
    QVERIFY(manager->selectTheme(QStringLiteral("qdts-light")));
    const QColor background =
        manager->color(QStringLiteral("appBackground"));
    const QColor codeBackground =
        manager->color(QStringLiteral("appCodeSurface"));
    QVERIFY(background.isValid());
    QVERIFY(codeBackground.isValid());
    QVERIFY(background.lightness() > 200);
    QVERIFY(codeBackground.lightness() > 180);
    QVERIFY(manager->selectTheme(QStringLiteral("nebula-dark")));
}

void ThemeManagerTest::widgetChromeFollowsRuntimeTheme()
{
    DesignThemeManager* manager = DesignThemeManager::instance();
    QVERIFY(manager->selectTheme(QStringLiteral("nebula-dark")));

    QWidget chrome;
    chrome.setObjectName(QStringLiteral("appRoot"));
    chrome.setAttribute(Qt::WA_DontShowOnScreen, true);
    chrome.resize(320, 180);
    chrome.show();
    QCoreApplication::processEvents();

    auto renderedColor = [&chrome]() {
        QImage image(chrome.size(), QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        chrome.render(&painter);
        return image.pixelColor(12, 12);
    };

    const QColor darkBackground = renderedColor();
    QVERIFY(manager->selectTheme(QStringLiteral("nebula-light")));
    QCoreApplication::processEvents();
    const QColor lightBackground = renderedColor();

    QVERIFY(darkBackground.lightness() < 100);
    QVERIFY(lightBackground.lightness() > 200);
    QVERIFY(manager->selectTheme(QStringLiteral("nebula-dark")));
}

void ThemeManagerTest::externalStyleTemplateOverridesAndFallsBack()
{
    DesignThemeManager* manager = DesignThemeManager::instance();
    const QString stylePath = QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("app.qss"));
    QFile backupFile(stylePath + QStringLiteral(".test-backup"));
    QFile::remove(backupFile.fileName());
    if (QFile::exists(stylePath)) {
        QVERIFY(QFile::rename(stylePath, backupFile.fileName()));
    }

    QFile external(stylePath);
    QVERIFY(external.open(QIODevice::WriteOnly | QIODevice::Text));
    const QByteArray customStyle =
        "QWidget#externalStyleProbe { color: {color.appText}; }\n";
    QCOMPARE(external.write(customStyle), customStyle.size());
    external.close();

    // The directory watcher must discover a newly-created external template;
    // direct reload would not exercise the runtime hot-reload path.
    QTRY_VERIFY_WITH_TIMEOUT(manager->usesExternalStyleTemplate(), 1500);
    QVERIFY(manager->applicationStyleSheet().contains(
        QStringLiteral("externalStyleProbe")));

    QVERIFY(QFile::remove(stylePath));
    QTRY_VERIFY_WITH_TIMEOUT(!manager->usesExternalStyleTemplate(), 1500);
    QVERIFY(!manager->applicationStyleSheet().contains(
        QStringLiteral("externalStyleProbe")));

    if (QFile::exists(backupFile.fileName())) {
        QVERIFY(QFile::rename(backupFile.fileName(), stylePath));
    }
}

void ThemeManagerTest::createsCustomThemeWithBackgroundImage()
{
    DesignThemeManager* manager = DesignThemeManager::instance();
    const QString sourceImage =
        QDir::temp().filePath(QStringLiteral("nebula-theme-background.png"));
    QImage image(64, 48, QImage::Format_ARGB32);
    image.fill(QColor(QStringLiteral("#203A78")));
    QVERIFY(image.save(sourceImage));

    ThemeStyleOptions options;
    options.name = QStringLiteral("Test Custom Aurora");
    options.background = QColor(QStringLiteral("#08131F"));
    options.sidebar = QColor(QStringLiteral("#0C1D2E"));
    options.surface = QColor(QStringLiteral("#11283C"));
    options.userSurface = QColor(QStringLiteral("#173B55"));
    options.codeSurface = QColor(QStringLiteral("#030810"));
    options.text = QColor(QStringLiteral("#F2FBFF"));
    options.accent = QColor(QStringLiteral("#48E8FF"));
    options.success = QColor(QStringLiteral("#71FFB7"));
    options.error = QColor(QStringLiteral("#FF7B93"));
    options.familySans = QStringLiteral("Microsoft YaHei UI");
    options.familyMono = QStringLiteral("Consolas");
    options.bodySize = 11;
    options.codeSize = 11;
    options.titleSize = 16;
    options.radiusSmall = 6;
    options.radiusCard = 18;
    options.radiusPill = 12;
    options.backgroundImagePath = sourceImage;
    options.backgroundImageFit = QStringLiteral("cover");
    options.backgroundImageOpacity = 72;
    options.backgroundImageBlur = 18;
    options.panelOpacity = 78;

    QString themeId;
    QString error;
    QVERIFY2(manager->saveCustomTheme(options, &themeId, &error),
             qPrintable(error));
    QVERIFY(themeId.startsWith(QStringLiteral("custom-")));
    QCOMPARE(manager->currentThemeId(), themeId);
    QVERIFY(manager->hasBackgroundImage());
    QVERIFY(QFileInfo::exists(manager->backgroundImagePath()));
    QVERIFY(manager->backgroundImagePath() != sourceImage);
    QCOMPARE(manager->backgroundImageOpacity(), 72);
    QCOMPARE(manager->backgroundImageBlur(), 18);
    QCOMPARE(manager->panelOpacity(), 78);
    QCOMPARE(manager->themes().size(), 28);
    QVERIFY(qApp->styleSheet().contains(
        QStringLiteral("QFrame#sidebar")));
    QVERIFY(qApp->styleSheet().contains(QStringLiteral("rgba(")));

    const QString firstStoredImage = manager->backgroundImagePath();
    ThemeStyleOptions updated = options;
    updated.name = QStringLiteral("Test Custom Aurora Updated");
    updated.accent = QColor(QStringLiteral("#58FFA8"));
    QVERIFY2(manager->updateCustomTheme(themeId, updated, &error),
             qPrintable(error));
    QCOMPARE(manager->currentThemeId(), themeId);
    QCOMPARE(manager->currentThemeName(), updated.name);
    QCOMPARE(manager->color(QStringLiteral("appAccent")).name(),
             updated.accent.name());
    QVERIFY(manager->hasBackgroundImage());
    const QString updatedStoredImage = manager->backgroundImagePath();
    QVERIFY(updatedStoredImage != firstStoredImage);
    QVERIFY(!QFile::exists(firstStoredImage));

    QVERIFY2(manager->deleteCustomTheme(themeId, &error), qPrintable(error));
    QCOMPARE(manager->currentThemeId(), QStringLiteral("nebula-dark"));
    QCOMPARE(manager->themes().size(), 27);
    QVERIFY(!QFile::exists(updatedStoredImage));
    QVERIFY(!QFile::exists(manager->customThemeDirectory()
        + QStringLiteral("/") + themeId + QStringLiteral(".json")));
}

void ThemeManagerTest::cleanupTestCase()
{
    DesignThemeManager* manager = DesignThemeManager::instance();
    QDir(manager->customThemeDirectory()).removeRecursively();
    QFile::remove(
        QDir::temp().filePath(QStringLiteral("nebula-theme-background.png")));
}

QTEST_MAIN(ThemeManagerTest)

#include "tst_theme_manager.moc"



