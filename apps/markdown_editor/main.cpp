#include "MarkdownEditorWindow.h"

#include "app/SingleInstanceController.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentTypes.h"

#include "nebula/icons/IconCatalog.h"
#include "nebula/theme/widget/DesignThemeManager.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QFileInfo>
#include <QImageWriter>
#include <QMenu>
#include <QMessageBox>
#include <QTimer>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>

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
        if (!fileInfo.isFile()
            || !DocumentTypes::isSupportedPath(
                fileInfo.absoluteFilePath())) {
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
    if (!root || !root->data(0, Qt::UserRole + 1).isValid()) {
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
}

int main(int argc, char* argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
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
    QCoreApplication::setApplicationName(QStringLiteral("Nebula Markdown Editor"));
    QCoreApplication::setApplicationVersion(QStringLiteral(NEBULA_VERSION));
    QCoreApplication::setOrganizationName(QStringLiteral("Nebula"));
    app.setProperty(
        "nebula.markdownEditor.sessionEnabled",
        (!app.arguments().contains(QStringLiteral("--screenshot"))
             || app.arguments().contains(QStringLiteral("--keep-session")))
            && !app.arguments().contains(QStringLiteral("--no-session")));

    const QStringList startupFiles =
        documentPathsFromArguments(app.arguments());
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

    Nebula::Icons::initialize();
    DesignThemeManager::instance()->initialize();
    const QString requestedTheme = argumentValue(
        app.arguments(), QStringLiteral("--theme"));
    if (!requestedTheme.isEmpty()) {
        app.setProperty(
            "nebula.markdownEditor.themeOverride", true);
        DesignThemeManager::instance()->selectTheme(requestedTheme);
    }

    MarkdownEditorWindow window;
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
    if (app.arguments().contains(QStringLiteral("--hide-toolbar"))) {
        if (QAction* action = window.findChild<QAction*>(
                QStringLiteral("ToggleToolBarAction"))) {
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
                           : QStringLiteral("NotebooksNavAction"));
            if (QAction* action =
                    window.findChild<QAction*>(objectName)) {
                action->trigger();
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
            window.grab().save(screenshotPath);
            app.quit();
        });
    }

    return app.exec();
}
