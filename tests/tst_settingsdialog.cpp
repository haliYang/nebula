#include "nebula/settings/widget/SettingsDialog.h"

#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QtTest>

class SettingsDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void providesRoomForMarkdownRendererRow();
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

    QStringList themeActions;
    for (QPushButton* button : dialog.findChildren<QPushButton*>()) {
        themeActions.append(button->text());
    }
    QVERIFY(themeActions.contains(QStringLiteral("保存修改"))
            || themeActions.contains(QStringLiteral("保存为自定义主题")));
    QVERIFY(themeActions.contains(QStringLiteral("新增主题")));
    QVERIFY(themeActions.contains(QStringLiteral("删除主题")));
}

QTEST_MAIN(SettingsDialogTest)

#include "tst_settingsdialog.moc"

