#include "MarkdownEditorWindow.h"

#include "HeadingTreeWidget.h"
#include "ai/SharedAiConfig.h"
#include "app/AppLanguage.h"
#include "app/SingleInstanceController.h"
#include "app/StartupTrace.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentTypes.h"

#include "nebula/icons/IconCatalog.h"
#include "nebula/theme/widget/DesignThemeManager.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QBrush>
#include <QConicalGradient>
#include <QCoreApplication>
#include <QDebug>
#include <QEventLoop>
#include <QFileInfo>
#include <QImageWriter>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRadialGradient>
#include <QSplashScreen>
#include <QTimer>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QTranslator>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QWidget>

namespace {
QString argumentValue(const QStringList& arguments, const QString& name)
{
    const int index = arguments.indexOf(name);
    return index >= 0 && index + 1 < arguments.size()
        ? arguments.at(index + 1) : QString();
}

QStringList documentPathsFromArguments(const QStringList& arguments)
{
    static const QStringList valueOptions = {
        QStringLiteral("--theme"),
        QStringLiteral("--language"),
        QStringLiteral("--switch-theme"),
        QStringLiteral("--write-app-icon"),
        QStringLiteral("--write-splash-pixmap"),
        QStringLiteral("--auto-close"),
        QStringLiteral("--new-tabs"),
        QStringLiteral("--export-html"),
        QStringLiteral("--export-pdf"),
        QStringLiteral("--render-mode"),
        QStringLiteral("--jump-heading"),
        QStringLiteral("--tab-index"),
        QStringLiteral("--navigation-page"),
        QStringLiteral("--search-query"),
        QStringLiteral("--screenshot"),
        QStringLiteral("--screenshot-delay"),
        QStringLiteral("--show-initial-readme")
    };

    QStringList paths;
    for (int index = 1; index < arguments.size(); ++index) {
        const QString argument = arguments.at(index);
        if (valueOptions.contains(argument)) {
            ++index;
            continue;
        }
        if (argument.startsWith(QStringLiteral("--"))) {
            continue;
        }
        const QFileInfo fileInfo(argument);
        if (!fileInfo.isFile()) {
            continue;
        }
        const QString path = fileInfo.canonicalFilePath().isEmpty()
            ? fileInfo.absoluteFilePath()
            : fileInfo.canonicalFilePath();
        if (!paths.contains(path)) {
            paths.append(path);
        }
    }
    return paths;
}

bool requiresIsolatedProcess(const QStringList& arguments)
{
    static const QStringList isolatedOptions = {
        QStringLiteral("--new-instance"),
        QStringLiteral("--show-initial-readme"),
        QStringLiteral("--screenshot"),
        QStringLiteral("--write-app-icon"),
        QStringLiteral("--auto-close"),
        QStringLiteral("--new-tabs"),
        QStringLiteral("--close-tab"),
        QStringLiteral("--switch-theme"),
        QStringLiteral("--export-html"),
        QStringLiteral("--export-pdf")
    };
    for (const QString& option : isolatedOptions) {
        if (arguments.contains(option)) {
            return true;
        }
    }
    return false;
}

QTreeWidgetItem* headingItemAt(QTreeWidgetItem* root, int* index)
{
    if (!root
        || !root->data(
                0, MarkdownHeadingItem::IndexRole).isValid()) {
        return nullptr;
    }
    if ((*index)-- == 0) {
        return root;
    }
    for (int child = 0; child < root->childCount(); ++child) {
        if (QTreeWidgetItem* item =
                headingItemAt(root->child(child), index)) {
            return item;
        }
    }
    return nullptr;
}

QTreeWidgetItem* headingItem(QTreeWidget* tree, int index)
{
    for (int top = 0; top < tree->topLevelItemCount(); ++top) {
        if (QTreeWidgetItem* item =
                headingItemAt(tree->topLevelItem(top), &index)) {
            return item;
        }
    }
    return nullptr;
}

QPixmap startupSplashPixmap()
{
    QPixmap pixmap(720, 420);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    const QRectF card(18, 18, 684, 378);
    const qreal cardRadius = 30.0;

    // Layered outer shadow keeps the frameless splash readable on both bright
    // white and dark desktops without adding a system window frame.
    painter.setPen(Qt::NoPen);
    for (int spread = 16; spread >= 2; spread -= 2) {
        const int alpha = qMax(2, 18 - spread);
        painter.setBrush(QColor(0, 0, 0, alpha));
        painter.drawRoundedRect(
            card.adjusted(
                -spread, -spread + 5, spread, spread + 5),
            cardRadius + spread, cardRadius + spread);
    }

    QPainterPath cardPath;
    cardPath.addRoundedRect(card, cardRadius, cardRadius);

    QLinearGradient background(card.topLeft(), card.bottomRight());
    background.setColorAt(0.0, QColor(QStringLiteral("#202328")));
    background.setColorAt(0.46, QColor(QStringLiteral("#111419")));
    background.setColorAt(1.0, QColor(QStringLiteral("#07090D")));
    painter.setPen(Qt::NoPen);
    painter.setBrush(background);
    painter.drawPath(cardPath);

    painter.save();
    painter.setClipPath(cardPath);

    // Warm light from the cube balances a cool violet/cyan rim on the right.
    QRadialGradient warmGlow(
        QPointF(180, 208), 190);
    warmGlow.setColorAt(
        0.0, QColor(238, 183, 80, 76));
    warmGlow.setColorAt(
        0.42, QColor(210, 142, 48, 28));
    warmGlow.setColorAt(1.0, QColor(210, 142, 48, 0));
    painter.setBrush(warmGlow);
    painter.drawEllipse(QPointF(180, 208), 190, 190);

    QRadialGradient coolGlow(
        QPointF(616, 62), 230);
    coolGlow.setColorAt(
        0.0, QColor(103, 111, 255, 54));
    coolGlow.setColorAt(
        0.50, QColor(58, 108, 194, 22));
    coolGlow.setColorAt(1.0, QColor(58, 108, 194, 0));
    painter.setBrush(coolGlow);
    painter.drawEllipse(QPointF(616, 62), 230, 230);

    QRadialGradient lowerGlow(
        QPointF(604, 382), 170);
    lowerGlow.setColorAt(
        0.0, QColor(82, 205, 190, 34));
    lowerGlow.setColorAt(1.0, QColor(82, 205, 190, 0));
    painter.setBrush(lowerGlow);
    painter.drawEllipse(QPointF(604, 382), 170, 170);

    // Fine orbital arcs turn the cube into the visual center of a small
    // knowledge constellation rather than a plain raster logo.
    const QPointF orbitCenter(180, 208);
    for (const qreal radius : {112.0, 130.0}) {
        QConicalGradient orbit(
            orbitCenter, -38.0);
        orbit.setColorAt(
            0.0, QColor(249, 213, 139, 0));
        orbit.setColorAt(
            0.18, QColor(249, 213, 139, 84));
        orbit.setColorAt(
            0.42, QColor(110, 147, 255, 28));
        orbit.setColorAt(
            0.70, QColor(249, 213, 139, 0));
        orbit.setColorAt(1.0, QColor(249, 213, 139, 0));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QBrush(orbit), radius > 120 ? 1.0 : 1.3));
        painter.drawEllipse(orbitCenter, radius, radius);
    }
    painter.setPen(QPen(QColor(248, 207, 122, 86), 1.0));
    painter.drawArc(
        QRectF(72, 100, 216, 216), 204 * 16, 76 * 16);
    painter.setPen(QPen(QColor(122, 160, 255, 68), 1.0));
    painter.drawArc(
        QRectF(88, 116, 184, 184), 24 * 16, 58 * 16);

    const struct {
        QPointF position;
        qreal radius;
        QColor color;
    } stars[] = {
        {QPointF(74, 176), 1.6, QColor(250, 216, 146, 210)},
        {QPointF(281, 140), 1.4, QColor(139, 172, 255, 190)},
        {QPointF(266, 273), 1.8, QColor(255, 225, 159, 185)},
        {QPointF(92, 248), 1.2, QColor(137, 225, 211, 155)}
    };
    painter.setPen(Qt::NoPen);
    for (const auto& star : stars) {
        QRadialGradient halo(
            star.position, star.radius * 5.0);
        QColor center = star.color;
        halo.setColorAt(0.0, center);
        center.setAlpha(0);
        halo.setColorAt(1.0, center);
        painter.setBrush(halo);
        painter.drawEllipse(
            star.position, star.radius * 5.0, star.radius * 5.0);
        painter.setBrush(star.color);
        painter.drawEllipse(
            star.position, star.radius, star.radius);
    }

    // Icon shadow, amber aura, then the untouched transparent cube.
    QRadialGradient iconShadow(
        QPointF(186, 239), 114);
    iconShadow.setColorAt(
        0.0, QColor(0, 0, 0, 205));
    iconShadow.setColorAt(
        0.58, QColor(0, 0, 0, 78));
    iconShadow.setColorAt(1.0, QColor(0, 0, 0, 0));
    painter.setBrush(iconShadow);
    painter.drawEllipse(QPointF(186, 239), 114, 78);

    QRadialGradient iconGlow(
        QPointF(184, 208), 118);
    iconGlow.setColorAt(
        0.0, QColor(255, 210, 116, 54));
    iconGlow.setColorAt(
        0.58, QColor(244, 173, 64, 22));
    iconGlow.setColorAt(1.0, QColor(244, 173, 64, 0));
    painter.setBrush(iconGlow);
    painter.drawEllipse(QPointF(184, 208), 118, 118);

    const QPixmap applicationIcon(
        QStringLiteral(":/markdown-editor/resources/app-icon.png"));
    if (!applicationIcon.isNull()) {
        const QPixmap scaledIcon = applicationIcon.scaled(
            236, 236,
            Qt::KeepAspectRatio,
            Qt::SmoothTransformation);
        painter.drawPixmap(
            QPointF(
                184.0 - scaledIcon.width() / 2.0,
                208.0 - scaledIcon.height() / 2.0),
            scaledIcon);
    }

    // A thin light seam separates the artwork and brand column.
    QLinearGradient seam(301, 72, 301, 342);
    seam.setColorAt(0.0, QColor(255, 218, 142, 0));
    seam.setColorAt(0.42, QColor(255, 218, 142, 62));
    seam.setColorAt(0.72, QColor(128, 158, 255, 44));
    seam.setColorAt(1.0, QColor(128, 158, 255, 0));
    painter.setPen(QPen(QBrush(seam), 1.0));
    painter.drawLine(QPointF(301, 72), QPointF(301, 342));

    QFont brandFont(QStringLiteral("Segoe UI"));
    brandFont.setPixelSize(34);
    brandFont.setWeight(QFont::DemiBold);
    brandFont.setLetterSpacing(
        QFont::AbsoluteSpacing, 4.6);
    painter.setFont(brandFont);
    QLinearGradient brandFill(336, 72, 560, 112);
    brandFill.setColorAt(
        0.0, QColor(QStringLiteral("#FFF9EE")));
    brandFill.setColorAt(
        0.55, QColor(QStringLiteral("#FFE0A0")));
    brandFill.setColorAt(
        1.0, QColor(QStringLiteral("#C8D8FF")));
    painter.setPen(QPen(QBrush(brandFill), 1.0));
    painter.drawText(
        QRectF(330, 65, 340, 52),
        Qt::AlignLeft | Qt::AlignVCenter,
        QStringLiteral("NEBULA"));

    QFont productFont(QStringLiteral("Segoe UI"));
    productFont.setPixelSize(11);
    productFont.setWeight(QFont::DemiBold);
    productFont.setLetterSpacing(
        QFont::AbsoluteSpacing, 3.4);
    painter.setFont(productFont);
    painter.setPen(QColor(214, 186, 132, 210));
    painter.drawText(
        QRectF(333, 112, 330, 24),
        Qt::AlignLeft | Qt::AlignVCenter,
        QStringLiteral("MARKDOWN EDITOR"));

    QLinearGradient rule(330, 147, 662, 147);
    rule.setColorAt(0.0, QColor(248, 206, 126, 100));
    rule.setColorAt(0.45, QColor(248, 206, 126, 34));
    rule.setColorAt(1.0, QColor(248, 206, 126, 0));
    painter.setPen(QPen(QBrush(rule), 1.0));
    painter.drawLine(QPointF(330, 147), QPointF(662, 147));

    const QRectF statusCard(330, 165, 332, 58);
    painter.setPen(QPen(QColor(246, 207, 133, 42), 1.0));
    painter.setBrush(QColor(255, 255, 255, 13));
    painter.drawRoundedRect(statusCard, 17, 17);

    QRadialGradient statusAura(
        QPointF(354, 194), 18);
    statusAura.setColorAt(
        0.0, QColor(255, 209, 112, 126));
    statusAura.setColorAt(
        0.35, QColor(255, 194, 83, 46));
    statusAura.setColorAt(1.0, QColor(255, 194, 83, 0));
    painter.setPen(Qt::NoPen);
    painter.setBrush(statusAura);
    painter.drawEllipse(QPointF(354, 194), 18, 18);
    painter.setBrush(QColor(QStringLiteral("#FFD476")));
    painter.drawEllipse(QPointF(354, 194), 3.8, 3.8);

    QFont statusFont(QStringLiteral("Microsoft YaHei UI"));
    statusFont.setPixelSize(14);
    statusFont.setWeight(QFont::Medium);
    painter.setFont(statusFont);
    painter.setPen(QColor(241, 243, 249, 230));
    painter.drawText(
        QRectF(373, 170, 272, 48),
        Qt::AlignLeft | Qt::AlignVCenter,
        QObject::tr("正在恢复工作区..."));

    QFont taglineFont(QStringLiteral("Microsoft YaHei UI"));
    taglineFont.setPixelSize(16);
    taglineFont.setWeight(QFont::DemiBold);
    painter.setFont(taglineFont);
    painter.setPen(QColor(249, 235, 209, 238));
    painter.drawText(
        QRectF(332, 239, 330, 30),
        Qt::AlignLeft | Qt::AlignVCenter,
        QObject::tr("星河汇聚，灵感正在点亮。"));

    QFont bodyFont(QStringLiteral("Microsoft YaHei UI"));
    bodyFont.setPixelSize(12);
    bodyFont.setWeight(QFont::Normal);
    painter.setFont(bodyFont);
    painter.setPen(QColor(166, 177, 196, 208));
    painter.drawText(
        QRectF(332, 272, 320, 48),
        Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
        QObject::tr("正在准备编辑器、主题与本地知识工作区。"));

    const QRectF progressTrack(332, 350, 330, 5);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(255, 255, 255, 24));
    painter.drawRoundedRect(progressTrack, 2.5, 2.5);
    const QRectF progressFill(
        progressTrack.left(), progressTrack.top(),
        progressTrack.width() * 0.72, progressTrack.height());
    QLinearGradient progressGradient(
        progressFill.topLeft(), progressFill.topRight());
    progressGradient.setColorAt(
        0.0, QColor(QStringLiteral("#A36E24")));
    progressGradient.setColorAt(
        0.48, QColor(QStringLiteral("#F5CE7D")));
    progressGradient.setColorAt(
        1.0, QColor(QStringLiteral("#91DDD0")));
    painter.setBrush(progressGradient);
    painter.drawRoundedRect(progressFill, 2.5, 2.5);

    QRadialGradient progressGlow(
        QPointF(progressFill.right(), progressFill.center().y()), 18);
    progressGlow.setColorAt(
        0.0, QColor(255, 221, 150, 122));
    progressGlow.setColorAt(1.0, QColor(255, 221, 150, 0));
    painter.setBrush(progressGlow);
    painter.drawEllipse(
        QPointF(progressFill.right(), progressFill.center().y()),
        18, 10);
    painter.setBrush(QColor(QStringLiteral("#FFF1C3")));
    painter.drawEllipse(
        QPointF(progressFill.right(), progressFill.center().y()),
        2.3, 2.3);

    QFont footerFont(QStringLiteral("Segoe UI"));
    footerFont.setPixelSize(9);
    footerFont.setWeight(QFont::DemiBold);
    footerFont.setLetterSpacing(
        QFont::AbsoluteSpacing, 1.4);
    painter.setFont(footerFont);
    painter.setPen(QColor(141, 153, 173, 165));
    painter.drawText(
        QRectF(332, 369, 220, 18),
        Qt::AlignLeft | Qt::AlignVCenter,
        QStringLiteral("LOCAL-FIRST · PRIVATE BY DESIGN"));
    painter.setPen(QColor(190, 176, 149, 180));
    painter.drawText(
        QRectF(566, 369, 96, 18),
        Qt::AlignRight | Qt::AlignVCenter,
        QStringLiteral("v%1").arg(
            QCoreApplication::applicationVersion()));

    painter.restore();

    QLinearGradient border(
        card.topLeft(), card.bottomRight());
    border.setColorAt(
        0.0, QColor(255, 232, 180, 90));
    border.setColorAt(
        0.36, QColor(150, 159, 181, 52));
    border.setColorAt(
        0.72, QColor(99, 126, 213, 72));
    border.setColorAt(
        1.0, QColor(119, 212, 196, 66));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QBrush(border), 1.25));
    painter.drawPath(cardPath);
    return pixmap;
}
}

int main(int argc, char* argv[])
{
    bool startupTrace = !qEnvironmentVariableIsEmpty(
        "NEBULA_STARTUP_TRACE");
    for (int index = 1; index < argc; ++index) {
        if (QString::fromLocal8Bit(argv[index])
            == QStringLiteral("--startup-trace")) {
            startupTrace = true;
            break;
        }
    }
    StartupTrace::setEnabled(startupTrace);
    StartupTrace::mark(QStringLiteral("main.enter"));

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Disable Qt's automatic high-DPI scaling so window sizing follows the
    // native pixel dimensions instead of resolution-dependent adaptation.
 /*    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
     QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);*/
#endif
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    if (qEnvironmentVariableIsEmpty(
            "QT_MULTIMEDIA_PREFERRED_PLUGINS")) {
        qputenv(
            "QT_MULTIMEDIA_PREFERRED_PLUGINS",
            QByteArrayLiteral("windowsmediafoundation"));
    }
#endif

    QApplication app(argc, argv);
    StartupTrace::mark(QStringLiteral("qapplication.ready"));
    QCoreApplication::setApplicationName(QStringLiteral("Nebula Markdown Editor"));
    QCoreApplication::setApplicationVersion(QStringLiteral(NEBULA_VERSION));
    QCoreApplication::setOrganizationName(QStringLiteral("Nebula"));
    const QString languageOverride =
        argumentValue(app.arguments(), QStringLiteral("--language"));
    const QString languagePreference = languageOverride.isEmpty()
        ? SharedAiConfig::load().interfaceLanguage : languageOverride;
    QTranslator applicationTranslator;
    AppLanguage::install(applicationTranslator, languagePreference);
    app.setProperty(
        "nebula.markdownEditor.sessionEnabled",
        (!app.arguments().contains(QStringLiteral("--screenshot"))
             || app.arguments().contains(QStringLiteral("--keep-session")))
            && !app.arguments().contains(QStringLiteral("--no-session")));

    const QStringList startupFiles =
        documentPathsFromArguments(app.arguments());
    StartupTrace::mark(QStringLiteral("arguments.parsed"));
    app.setProperty(
        "nebula.markdownEditor.hasStartupDocuments",
        !startupFiles.isEmpty());
    app.setProperty(
        "nebula.markdownEditor.forceInitialReadme",
        app.arguments().contains(
            QStringLiteral("--show-initial-readme")));
    const QString splashPreviewPath = argumentValue(
        app.arguments(), QStringLiteral("--write-splash-pixmap"));
    if (!splashPreviewPath.isEmpty()) {
        const bool written =
            startupSplashPixmap().save(splashPreviewPath, "PNG");
        return written ? 0 : 3;
    }
    const bool enforceSingleInstance =
        !requiresIsolatedProcess(app.arguments());
    SingleInstanceController singleInstance;
    if (enforceSingleInstance) {
        const SingleInstanceController::StartResult instanceResult =
            singleInstance.start(startupFiles);
        if (instanceResult
            == SingleInstanceController::StartResult::Forwarded) {
            StartupTrace::mark(QStringLiteral("single_instance.forwarded"));
            return 0;
        }
        if (instanceResult
            == SingleInstanceController::StartResult::Failed) {
            QMessageBox::critical(
                nullptr,
                QObject::tr("Nebula Markdown Editor"),
                QObject::tr(
                    "无法连接已运行的编辑器实例，"
                    "请关闭残留进程后重试。"));
            return 2;
        }
    }

    QSplashScreen splash(startupSplashPixmap());
    splash.show();
    app.processEvents(QEventLoop::ExcludeUserInputEvents);

    Nebula::Icons::initialize();
    StartupTrace::mark(QStringLiteral("icons.ready"));
    DesignThemeManager::instance()->initialize();
    StartupTrace::mark(QStringLiteral("theme.ready"));
    const QString requestedTheme = argumentValue(
        app.arguments(), QStringLiteral("--theme"));
    if (!requestedTheme.isEmpty()) {
        app.setProperty(
            "nebula.markdownEditor.themeOverride", true);
        DesignThemeManager::instance()->selectTheme(requestedTheme);
    }

    StartupTrace::mark(QStringLiteral("window.construct.begin"));
    MarkdownEditorWindow window;
    StartupTrace::mark(QStringLiteral("window.construct.end"));
    window.resize(1280, 820);
    for (const QString& filePath : startupFiles) {
        window.openMarkdownFile(filePath);
    }
    if (enforceSingleInstance) {
        QObject::connect(
            &singleInstance,
            &SingleInstanceController::filesReceived,
            &window,
            [&window](const QStringList& filePaths) {
                if (window.isMinimized()) {
                    window.showNormal();
                }
                for (const QString& filePath : filePaths) {
                    window.openMarkdownFile(filePath);
                }
                window.show();
                window.raise();
                window.activateWindow();
            });
    }
    window.show();
    StartupTrace::mark(QStringLiteral("window.show"));
    splash.finish(&window);
    StartupTrace::mark(QStringLiteral("splash.finished"));
    QTimer::singleShot(0, &window, [&window] {
        StartupTrace::mark(QStringLiteral("event_loop.first_turn"));
        window.finishStartupPresentation();
    });

    const QString applicationIconPath = argumentValue(
        app.arguments(), QStringLiteral("--write-app-icon"));
    if (!applicationIconPath.isEmpty()) {
        QTimer::singleShot(150, &app, [&app, &window, applicationIconPath] {
            const QImage image = window.windowIcon().pixmap(256).toImage();
            const QString suffix =
                QFileInfo(applicationIconPath).suffix().toLower();
            bool written = false;
            QString error;
            if (suffix == QStringLiteral("png")) {
                written = image.save(applicationIconPath, "PNG");
            } else {
                QImageWriter writer(applicationIconPath, "ico");
                written = writer.write(image);
                error = writer.errorString();
            }
            if (!written) {
                qWarning("Could not write application icon: %s",
                         qPrintable(error));
            }
            app.exit(written ? 0 : 3);
        });
    }

    const QString switchTheme = argumentValue(
        app.arguments(), QStringLiteral("--switch-theme"));
    if (!switchTheme.isEmpty()) {
        QTimer::singleShot(0, &window, [&window, switchTheme] {
            if (QMenu* menu = window.findChild<QMenu*>(
                    QStringLiteral("ThemeMenu"))) {
                for (QAction* action : menu->actions()) {
                    if (action->data().toString() == switchTheme) {
                        action->trigger();
                        break;
                    }
                }
            }
        });
    }

    const QString autoClose = argumentValue(
        app.arguments(), QStringLiteral("--auto-close"));
    if (!autoClose.isEmpty()) {
        QTimer::singleShot(
            qBound(100, autoClose.toInt(), 15000), &window,
            &QWidget::close);
    }

    if (app.arguments().contains(QStringLiteral("--hide-source"))) {
        if (QAction* action = window.findChild<QAction*>(
                QStringLiteral("PreviewModeAction"))) {
            action->trigger();
        }
    }
    if (app.arguments().contains(QStringLiteral("--hide-preview"))) {
        if (QAction* action = window.findChild<QAction*>(
                QStringLiteral("EditModeAction"))) {
            action->trigger();
        }
    }
    if (app.arguments().contains(QStringLiteral("--live-mode"))) {
        QTimer::singleShot(420, &window, [&window] {
            if (QAction* action = window.findChild<QAction*>(
                    QStringLiteral("LiveModeAction"))) {
                action->trigger();
            }
        });
    }
    const QString newTabs = argumentValue(
        app.arguments(), QStringLiteral("--new-tabs"));
    if (!newTabs.isEmpty()) {
        app.setProperty(
            "nebula.markdownEditor.nonInteractiveNewDocument", true);
        QTimer::singleShot(120, &window, [&window, newTabs] {
            QAction* action = window.findChild<QAction*>(
                QStringLiteral("NewDocumentAction"));
            const int count = qBound(0, newTabs.toInt(), 20);
            for (int index = 0; action && index < count; ++index) {
                action->trigger();
            }
        });
    }
    if (app.arguments().contains(QStringLiteral("--close-tab"))) {
        QTimer::singleShot(260, &window, [&window] {
            if (QAction* action = window.findChild<QAction*>(
                    QStringLiteral("CloseTabAction"))) {
                action->trigger();
            }
        });
    }
    if (app.arguments().contains(QStringLiteral("--open-settings"))) {
        QTimer::singleShot(220, &window, [&window] {
            if (QAction* action = window.findChild<QAction*>(
                    QStringLiteral("SettingsAction"))) {
                action->trigger();
            }
        });
    }
    if (app.arguments().contains(QStringLiteral("--open-graph"))) {
        QTimer::singleShot(320, &window, [&window] {
            if (QAction* action = window.findChild<QAction*>(
                    QStringLiteral("RelationshipGraphAction"))) {
                action->trigger();
            }
        });
    }
    if (app.arguments().contains(
            QStringLiteral("--open-ai-extensions"))) {
        QTimer::singleShot(320, &window, [&window] {
            if (QAction* action = window.findChild<QAction*>(
                    QStringLiteral("AiExtensionsAction"))) {
                action->trigger();
            }
        });
    }
    if (app.arguments().contains(QStringLiteral("--open-mcp"))) {
        QTimer::singleShot(520, &window, [&window] {
            if (auto* tabs = window.findChild<QTabWidget*>(
                    QStringLiteral("AiExtensionsTabs"))) {
                tabs->setCurrentIndex(1);
            }
        });
    }
    if (app.arguments().contains(
            QStringLiteral("--open-skill-market"))) {
        QTimer::singleShot(900, &window, [&window] {
            if (auto* tabs = window.findChild<QTabWidget*>(
                    QStringLiteral("AiExtensionsTabs"))) {
                tabs->setCurrentIndex(2);
            }
        });
    }
    if (app.arguments().contains(
            QStringLiteral("--open-document-skill"))) {
        QTimer::singleShot(700, &window, [&window] {
            if (QAction* action = window.findChild<QAction*>(
                    QStringLiteral("DocumentSkillAction"))) {
                action->trigger();
            }
        });
    }

    const QString exportHtmlPath = argumentValue(
        app.arguments(), QStringLiteral("--export-html"));
    if (!exportHtmlPath.isEmpty()) {
        QTimer::singleShot(500, &window, [&window, exportHtmlPath] {
            window.exportCurrentDocumentToHtml(exportHtmlPath);
        });
    }
    const QString exportPdfPath = argumentValue(
        app.arguments(), QStringLiteral("--export-pdf"));
    if (!exportPdfPath.isEmpty()) {
        QTimer::singleShot(500, &window, [&window, exportPdfPath] {
            window.exportCurrentDocumentToPdf(exportPdfPath);
        });
    }

    const QString renderMode = argumentValue(
        app.arguments(), QStringLiteral("--render-mode"));
    if (!renderMode.isEmpty()) {
        QTimer::singleShot(120, &window, [&window, renderMode] {
            if (QActionGroup* group = window.findChild<QActionGroup*>(
                    QStringLiteral("RenderModeGroup"))) {
                for (QAction* action : group->actions()) {
                    if (action->data().toInt() == renderMode.toInt()) {
                        action->trigger();
                        break;
                    }
                }
            }
        });
    }

    const QString jumpHeading = argumentValue(
        app.arguments(), QStringLiteral("--jump-heading"));
    if (!jumpHeading.isEmpty()) {
        const int jumpDelay = renderMode.isEmpty() ? 220 : 700;
        QTimer::singleShot(jumpDelay, &window, [&window, jumpHeading] {
            if (QTreeWidget* tree = window.findChild<QTreeWidget*>(
                    QStringLiteral("HeadingOutline"))) {
                if (QTreeWidgetItem* item =
                        headingItem(tree, jumpHeading.toInt())) {
                    tree->setCurrentItem(item);
                }
            }
        });
    }

    const QString tabIndex = argumentValue(
        app.arguments(), QStringLiteral("--tab-index"));
    if (!tabIndex.isEmpty()) {
        QTimer::singleShot(320, &window, [&window, tabIndex] {
            if (DocumentTabsController* tabs =
                    window.findChild<DocumentTabsController*>(
                        QStringLiteral("DocumentTabsController"))) {
                const int index = tabIndex.toInt();
                if (index >= 0) {
                    tabs->selectTab(index);
                }
            }
        });
    }

    const QString navigationPage = argumentValue(
        app.arguments(), QStringLiteral("--navigation-page"));
    if (!navigationPage.isEmpty()) {
        QTimer::singleShot(360, &window, [&window, navigationPage] {
            const QString objectName =
                navigationPage == QStringLiteral("outline")
                    ? QStringLiteral("OutlineNavAction")
                    : (navigationPage == QStringLiteral("ai")
                           ? QStringLiteral("AiNavAction")
                           : (navigationPage == QStringLiteral("search")
                                  ? QStringLiteral("SearchNavAction")
                                  : QStringLiteral("NotebooksNavAction")));
            if (QAction* action =
                    window.findChild<QAction*>(objectName)) {
                action->trigger();
            }
        });
    }

    const QString searchQuery = argumentValue(
        app.arguments(), QStringLiteral("--search-query"));
    if (!searchQuery.isEmpty()) {
        QTimer::singleShot(720, &window, [&window, searchQuery] {
            if (auto* edit = window.findChild<QLineEdit*>(
                    QStringLiteral("SearchQueryEdit"))) {
                edit->setText(searchQuery);
                edit->setFocus();
            }
        });
    }

    if (app.arguments().contains(
            QStringLiteral("--open-versions"))) {
        QTimer::singleShot(650, &window, [&window] {
            if (auto* button =
                    window.findChild<QToolButton*>(
                        QStringLiteral(
                            "NavigationVersionButton"))) {
                button->click();
            }
        });
    }

    if (app.arguments().contains(
            QStringLiteral("--open-backlinks"))) {
        QTimer::singleShot(650, &window, [&window] {
            if (auto* button =
                    window.findChild<QToolButton*>(
                        QStringLiteral(
                            "BacklinksTitleButton"))) {
                button->click();
            }
        });
    }
    if (app.arguments().contains(
            QStringLiteral("--open-outlinks"))) {
        QTimer::singleShot(650, &window, [&window] {
            if (auto* button =
                    window.findChild<QToolButton*>(
                        QStringLiteral(
                            "OutlinksTitleButton"))) {
                button->click();
            }
        });
    }
    if (app.arguments().contains(
            QStringLiteral("--relation-graph"))) {
        QTimer::singleShot(1200, &window, [&window] {
            const auto buttons =
                window.findChildren<QToolButton*>(
                    QStringLiteral(
                        "RelationGraphModeButton"));
            for (QToolButton* button : buttons) {
                if (button->isVisible()) {
                    button->click();
                    break;
                }
            }
        });
    }
    if (app.arguments().contains(
            QStringLiteral("--relation-click-first"))) {
        QTimer::singleShot(3500, &window, [&window] {
            const auto trees =
                window.findChildren<QTreeWidget*>(
                    QStringLiteral("RelationDrawerTree"));
            for (QTreeWidget* tree : trees) {
                if (!tree->isVisible()) {
                    continue;
                }
                QTreeWidgetItem* drawer = tree->topLevelItem(0);
                if (!drawer || drawer->childCount() == 0) {
                    continue;
                }
                tree->expandAll();
                QTreeWidgetItem* occurrence = drawer->child(0);
                const QPoint position =
                    tree->visualItemRect(occurrence).center();
                QMouseEvent press(
                    QEvent::MouseButtonPress, position,
                    tree->viewport()->mapToGlobal(position),
                    Qt::LeftButton, Qt::LeftButton,
                    Qt::NoModifier);
                QApplication::sendEvent(
                    tree->viewport(), &press);
                QMouseEvent release(
                    QEvent::MouseButtonRelease, position,
                    tree->viewport()->mapToGlobal(position),
                    Qt::LeftButton, Qt::NoButton,
                    Qt::NoModifier);
                QApplication::sendEvent(
                    tree->viewport(), &release);
                break;
            }
        });
    }

    const QString screenshotPath = argumentValue(
        app.arguments(), QStringLiteral("--screenshot"));
    if (!screenshotPath.isEmpty()) {
        int delay = argumentValue(
            app.arguments(), QStringLiteral("--screenshot-delay")).toInt();
        delay = qBound(500, delay > 0 ? delay : 2200, 15000);
        QTimer::singleShot(delay, &app,
                           [&app, &window, screenshotPath] {
            QWidget* target = &window;
            if (app.arguments().contains(
                    QStringLiteral("--open-versions"))) {
                for (QWidget* widget :
                     QApplication::topLevelWidgets()) {
                    if (widget->objectName()
                            == QStringLiteral(
                                "VersionManagerDialog")
                        && widget->isVisible()) {
                        target = widget;
                        break;
                    }
                }
            }
            target->grab().save(screenshotPath);
            app.quit();
        });
    }

    return app.exec();
}
