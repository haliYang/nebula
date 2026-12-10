#include "novel/NovelWorkbenchPanel.h"

#include <nebula/novel/NovelProject.h>

#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

class NovelWorkbenchTest final : public QObject
{
    Q_OBJECT

private slots:
    void appliesSuccessfulRunWithoutConfirmation();
};

void NovelWorkbenchTest::appliesSuccessfulRunWithoutConfirmation()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    Nebula::Novel::Project project;
    QString error;
    QVERIFY2(
        project.create(
            temporary.filePath(QStringLiteral("novel")),
            QStringLiteral("Auto Apply Novel"),
            QStringLiteral("A premise."),
            QStringLiteral("fantasy"),
            QStringLiteral("adult"),
            QStringLiteral("20k"),
            &error),
        qPrintable(error));
    QVERIFY2(project.beginRun(&error), qPrintable(error));
    const QString relative =
        QStringLiteral("02_人物/自动角色.md");
    QVERIFY2(
        project.stageFile(
            relative,
            QStringLiteral(
                "---\n"
                "type: character\n"
                "status: canon\n"
                "---\n\n"
                "# 自动角色\n"),
            &error),
        qPrintable(error));

    NovelWorkbenchPanel panel(&project);
    QVERIFY(panel.applyActiveRunAutomatically());
    QVERIFY(project.activeRunApplied());
    QVERIFY(QFileInfo::exists(
        QDir(project.rootPath()).filePath(relative)));
}

QTEST_MAIN(NovelWorkbenchTest)

#include "tst_novel_workbench.moc"
