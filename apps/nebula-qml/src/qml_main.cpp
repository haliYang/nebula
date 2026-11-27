#include "QmlChatController.h"
#include "../../shared/NativeWindowFrame.h"
#include "nebula/theme/widget/DesignThemeManager.h"

#include "nebula/icons/IconCatalog.h"

#include <QApplication>
#include <QFile>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <QVariant>

namespace {
QString argumentValue(const QStringList& arguments, const QString& name)
{
    const int index = arguments.indexOf(name);
    return index >= 0 && index + 1 < arguments.size()
        ? arguments.at(index + 1) : QString();
}
}

int main(int argc, char* argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("Nebula"));
    QApplication::setApplicationName(QStringLiteral("Nebula Chat"));
    QApplication::setApplicationVersion(QStringLiteral(NEBULA_VERSION));

    Nebula::Icons::initialize();
    DesignThemeManager::instance()->initialize();
    const QString themeId = argumentValue(
        app.arguments(), QStringLiteral("--theme"));
    if (!themeId.isEmpty()) {
        DesignThemeManager::instance()->selectTheme(themeId);
    }

    const QString dataFile = argumentValue(
        app.arguments(), QStringLiteral("--data-file"));
    QmlChatController controller(dataFile);
    QObject::connect(&app, &QCoreApplication::aboutToQuit,
                     &controller, &QmlChatController::saveNow);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(
        QStringLiteral("chatController"), &controller);
    engine.rootContext()->setContextProperty(
        QStringLiteral("openSettingsOnStart"),
        app.arguments().contains(QStringLiteral("--open-settings")));
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 2;
    }

    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    if (window) {
        window->setIcon(DesignThemeManager::instance()->applicationIcon());
        nebula::ui::applyNativeWindowFrame(
            window->winId(),
            DesignThemeManager::instance()->color(
                QStringLiteral("appBorderStrong"),
                QColor(QStringLiteral("#D5D5D0"))));
        QObject::connect(
            DesignThemeManager::instance(), &DesignThemeManager::themeChanged,
            window, [window](const QString&) {
                nebula::ui::applyNativeWindowFrame(
                    window->winId(),
                    DesignThemeManager::instance()->color(
                        QStringLiteral("appBorderStrong"),
                        QColor(QStringLiteral("#D5D5D0"))));
            });
        controller.setThemeSnapshotWindow(window);
        const QString handlePath = argumentValue(
            app.arguments(), QStringLiteral("--dump-window-handle"));
        if (!handlePath.isEmpty()) {
            QTimer::singleShot(1000, &app, [window, handlePath]() {
                QFile file(handlePath);
                if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    file.write(QByteArray::number(
                        static_cast<qulonglong>(window->winId())));
                }
            });
        }
    }

    const QString switchTheme = argumentValue(
        app.arguments(), QStringLiteral("--switch-theme"));
    if (!switchTheme.isEmpty()) {
        QTimer::singleShot(260, &controller,
            [&controller, switchTheme]() {
                controller.requestThemeSwitchPreview(switchTheme);
            });
    }

    const QString screenshotPath = argumentValue(
        app.arguments(), QStringLiteral("--screenshot"));
    if (!screenshotPath.isEmpty()) {
        int delay = argumentValue(
            app.arguments(), QStringLiteral("--screenshot-delay")).toInt();
        delay = qBound(500, delay > 0 ? delay : 1800, 15000);
        QTimer::singleShot(delay, &app,
            [&app, window, screenshotPath]() {
                if (window) {
                    window->grabWindow().save(screenshotPath);
                }
                app.quit();
            });
    }

    return app.exec();
}


