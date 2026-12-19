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
    QPixmap pixmap(560, 300);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF card(12, 12, 536, 276);
    QLinearGradient background(card.topLeft(), card.bottomRight());
    background.setColorAt(0.0, QColor(QStringLiteral("#142033")));
    background.setColorAt(1.0, QColor(QStringLiteral("#0A111C")));
    painter.setPen(QPen(QColor(QStringLiteral("#355278")), 1));
    painter.setBrush(background);
    painter.drawRoundedRect(card, 18, 18);

    const QRectF icon(42, 54, 64, 64);
    QLinearGradient iconGradient(icon.topLeft(), icon.bottomRight());
    iconGradient.setColorAt(0.0, QColor(QStringLiteral("#5AA9FF")));
    iconGradient.setColorAt(1.0, QColor(QStringLiteral("#245DB5")));
    painter.setPen(Qt::NoPen);
    painter.setBrush(iconGradient);
    painter.drawRoundedRect(icon, 16, 16);
    painter.setPen(Qt::white);
    QFont markFont = painter.font();
    markFont.setPointSize(28);
    markFont.setBold(true);
    painter.setFont(markFont);
    painter.drawText(icon, Qt::AlignCenter, QStringLiteral("N"));

    painter.setPen(QColor(QStringLiteral("#F0F5FC")));
    QFont titleFont = painter.font();
    titleFont.setPointSize(18);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.drawText(
        QRectF(126, 48, 360, 36),
        Qt::AlignLeft | Qt::AlignVCenter,
        QStringLiteral("NEBULA Markdown Editor"));

    painter.setPen(QColor(QStringLiteral("#94A8C2")));
    QFont subtitleFont = painter.font();
    subtitleFont.setPointSize(10);
    subtitleFont.setBold(false);
    painter.setFont(subtitleFont);
    painter.drawText(
        QRectF(127, 88, 360, 28),
        Qt::AlignLeft | Qt::AlignVCenter,
        QObject::tr("正在恢复工作区..."));

    painter.setPen(QColor(QStringLiteral("#40536B")));
    painter.drawLine(QPointF(42, 158), QPointF(518, 158));
    painter.setPen(QColor(QStringLiteral("#6E849F")));
    painter.drawText(
        QRectF(42, 172, 476, 68),
        Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
        QObject::tr(
            "轻量界面即将显示，文档内容会在窗口出现后继续加载。"));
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
    // QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    // QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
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
