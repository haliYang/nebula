#include "MainWindow.h"
#include "../../shared/NativeWindowFrame.h"
#include "nebula/theme/widget/DesignThemeManager.h"

#include "nebula/icons/IconCatalog.h"

#include <QApplication>
#include <QComboBox>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleFactory>
#include <QTimer>
#include <QToolButton>

int main(int argc, char* argv[])
{
    // Qt 5 必须在 QApplication 构造前启用高 DPI，否则部分 Windows 缩放环境中
    // 字体和图形场景会出现模糊或尺寸不一致。
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    //QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("Nebula"));
    QApplication::setApplicationName(QStringLiteral("Nebula Chat"));
    QApplication::setApplicationVersion(QStringLiteral(NEBULA_VERSION));
    Nebula::Icons::initialize();
    //QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    // 主题管理器负责第一帧之前的全局 QSS、调色板和窗口图标。
    DesignThemeManager::instance()->initialize();

    const QStringList arguments = app.arguments();
    const int themeIndex = arguments.indexOf(QStringLiteral("--theme"));
    if (themeIndex >= 0 && themeIndex + 1 < arguments.size()) {
        DesignThemeManager::instance()->selectTheme(arguments.at(themeIndex + 1));
    }

    QString conversationFile;
    const int dataFileIndex = arguments.indexOf(QStringLiteral("--data-file"));
    if (dataFileIndex >= 0 && dataFileIndex + 1 < arguments.size()) {
        conversationFile = arguments.at(dataFileIndex + 1);
    }

    MainWindow window(conversationFile);
    // --maximize/--screenshot 主要供视觉回归和文档截图使用。
    if (arguments.contains(QStringLiteral("--maximize"))) {
        window.showMaximized();
    } else {
        window.show();
    }
    nebula::ui::applyNativeWindowFrame(
        window.winId(),
        DesignThemeManager::instance()->color(
            QStringLiteral("appBorderStrong"),
            QColor(QStringLiteral("#D5D5D0"))));
    QObject::connect(
        DesignThemeManager::instance(), &DesignThemeManager::themeChanged,
        &window, [&window](const QString&) {
            nebula::ui::applyNativeWindowFrame(
                window.winId(),
                DesignThemeManager::instance()->color(
                    QStringLiteral("appBorderStrong"),
                    QColor(QStringLiteral("#D5D5D0"))));
        });

    const int switchThemeIndex =
        arguments.indexOf(QStringLiteral("--switch-theme"));
    if (switchThemeIndex >= 0 && switchThemeIndex + 1 < arguments.size()) {
        const QString targetTheme = arguments.at(switchThemeIndex + 1);
        QTimer::singleShot(250, &window, [&window, targetTheme]() {
            QComboBox* combo =
                window.findChild<QComboBox*>(QStringLiteral("themeCombo"));
            if (!combo) {
                return;
            }
            const int index = combo->findData(targetTheme);
            if (index >= 0) {
                combo->setCurrentIndex(index);
            }
        });
    }
    if (arguments.contains(QStringLiteral("--collapse-sidebar"))) {
        QTimer::singleShot(250, &window, [&window]() {
            auto* button = window.findChild<QToolButton*>(
                QStringLiteral("sidebarToggle"));
            if (button) {
                button->click();
            }
        });
    }

    const bool openSettings =
        arguments.contains(QStringLiteral("--open-settings"));
    if (openSettings) {
        QTimer::singleShot(250, &window, [&window]() {
            auto* button =
                window.findChild<QPushButton*>(QStringLiteral("settingsButton"));
            if (button) {
                button->click();
            }
        });
        const int pageIndex = arguments.indexOf(QStringLiteral("--settings-page"));
        if (pageIndex >= 0 && pageIndex + 1 < arguments.size()) {
            const int targetPage =
                qBound(0, arguments.at(pageIndex + 1).toInt(), 3);
            QTimer::singleShot(700, &window, [targetPage, &window]() {
                QWidget* settingsRoot = QApplication::activeModalWidget();
                if (!settingsRoot) {
                    settingsRoot = &window;
                }
                auto* categories = settingsRoot->findChild<QListWidget*>(
                    QStringLiteral("settingsCategoryList"));
                if (categories) {
                    categories->setCurrentRow(targetPage);
                }
            });
        }
        if (arguments.contains(QStringLiteral("--settings-scroll-bottom"))) {
            QTimer::singleShot(950, &window, [&window]() {
                QWidget* settingsRoot = QApplication::activeModalWidget();
                if (!settingsRoot) {
                    settingsRoot = &window;
                }
                auto* scroll = settingsRoot->findChild<QScrollArea*>(
                    QStringLiteral("settingsScroll"));
                if (scroll) {
                    scroll->verticalScrollBar()->setValue(
                        scroll->verticalScrollBar()->maximum());
                }
            });
        }
    }

    const int screenshotIndex = arguments.indexOf(QStringLiteral("--screenshot"));
    if (screenshotIndex >= 0 && screenshotIndex + 1 < arguments.size()) {
        const QString screenshotPath = arguments.at(screenshotIndex + 1);
        int screenshotDelay = 700;
        const int delayIndex =
            arguments.indexOf(QStringLiteral("--screenshot-delay"));
        if (delayIndex >= 0 && delayIndex + 1 < arguments.size()) {
            screenshotDelay = arguments.at(delayIndex + 1).toInt();
            screenshotDelay = qBound(250, screenshotDelay, 10000);
        }
        // 等待首轮布局和主题绘制完成后再抓图，并主动 close 触发会话保存。
        QTimer::singleShot(screenshotDelay, &window, [&window, screenshotPath]() {
            QWidget* target = QApplication::activeModalWidget();
            if (!target) {
                target = &window;
            }
            target->grab().save(screenshotPath);
            if (target != &window) {
                target->close();
            }
            window.close();
        });
    }
    return app.exec();
}



