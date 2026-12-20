#include "nebula/settings/widget/SettingsDialog.h"

#include <QComboBox>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

#include "app/AppLanguage.h"

class SettingsDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void providesRoomForMarkdownRendererRow();
    void persistsInterfaceLanguagePreference();
};

void SettingsDialogTest::providesRoomForMarkdownRendererRow()
{
    SettingsDialog dialog(AppConfig{});

    // 分栏布局需要同时容纳左侧分类和右侧独立页面。
    QVERIFY(dialog.width() >= 940);
    QVERIFY(dialog.height() >= 700);
    QVERIFY(dialog.minimumHeight() >= 620);

    auto* prompt = dialog.findChild<QPlainTextEdit*>();
    QVERIFY(prompt);
    QVERIFY(prompt->minimumHeight() >= 110);

    auto* categories =
        dialog.findChild<QListWidget*>(QStringLiteral("settingsCategoryList"));
    auto* pages =
        dialog.findChild<QStackedWidget*>(QStringLiteral("settingsPages"));
    QVERIFY(categories);
    QVERIFY(pages);
    QCOMPARE(categories->count(), 4);
    QCOMPARE(pages->count(), 4);

    auto* language = dialog.findChild<QComboBox*>(
        QStringLiteral("InterfaceLanguageSelector"));
    QVERIFY(language);
    QCOMPARE(language->count(), 3);
    QCOMPARE(language->itemData(0).toString(), QStringLiteral("system"));
    QCOMPARE(language->itemData(1).toString(), QStringLiteral("zh_CN"));
    QCOMPARE(language->itemData(2).toString(), QStringLiteral("en_US"));
    QCOMPARE(AppPresets::normalizeInterfaceLanguage(
                 QStringLiteral("EN-us")),
             QStringLiteral("en_US"));
    QCOMPARE(AppPresets::normalizeInterfaceLanguage(
                 QStringLiteral("zh-hans")),
             QStringLiteral("zh_CN"));

    qputenv("NEBULA_TRANSLATIONS_DIR", TEST_TRANSLATIONS_DIR);
    QTranslator translator;
    QVERIFY(AppLanguage::install(translator, QStringLiteral("en_US")));
    QCOMPARE(QCoreApplication::translate(
                 "SettingsDialog", "设置"),
             QStringLiteral("Settings"));
    QVERIFY(QCoreApplication::removeTranslator(&translator));

    AppConfig configuredLanguage;
    configuredLanguage.interfaceLanguage = QStringLiteral("en_US");
    SettingsDialog englishDialog(configuredLanguage);
    auto* englishLanguage = englishDialog.findChild<QComboBox*>(
        QStringLiteral("InterfaceLanguageSelector"));
    QVERIFY(englishLanguage);
    QCOMPARE(englishLanguage->currentData().toString(),
             QStringLiteral("en_US"));
    QCOMPARE(englishDialog.config().interfaceLanguage,
             QStringLiteral("en_US"));

    QStringList themeActions;
    for (QPushButton* button : dialog.findChildren<QPushButton*>()) {
        themeActions.append(button->text());
    }
    QVERIFY(themeActions.contains(QStringLiteral("保存修改"))
            || themeActions.contains(QStringLiteral("保存为自定义主题")));
    QVERIFY(themeActions.contains(QStringLiteral("新增主题")));
    QVERIFY(themeActions.contains(QStringLiteral("删除主题")));

    QSignalSpy configChanged(
        &dialog, &SettingsDialog::configChanged);
    language->setCurrentIndex(
        language->findData(QStringLiteral("en_US")));
    QTRY_VERIFY(!configChanged.isEmpty());
    QCOMPARE(
        dialog.config().interfaceLanguage,
        QStringLiteral("en_US"));
}

void SettingsDialogTest::persistsInterfaceLanguagePreference()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QSettings::Format previousFormat = QSettings::defaultFormat();
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(
        QSettings::IniFormat, QSettings::UserScope,
        directory.path());

    AppConfig saved;
    saved.interfaceLanguage = QStringLiteral("en_US");
    saveAppConfig(saved);
    QCOMPARE(loadAppConfig().interfaceLanguage,
             QStringLiteral("en_US"));

    QSettings::setDefaultFormat(previousFormat);
}

QTEST_MAIN(SettingsDialogTest)

#include "tst_settingsdialog.moc"

