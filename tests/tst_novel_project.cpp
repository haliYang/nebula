#include <nebula/novel/NovelProject.h>
#include <nebula/skills/SkillRuntime.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

class NovelProjectTest final : public QObject
{
    Q_OBJECT

private slots:
    void createsIndexesAndAppliesStagedFiles();
    void rejectsUnsafePaths();
};

void NovelProjectTest::createsIndexesAndAppliesStagedFiles()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    const QString root =
        temporary.filePath(QStringLiteral("星河旧梦"));

    Nebula::Novel::Project project;
    QString error;
    QVERIFY2(
        project.create(
            root,
            QStringLiteral("星河旧梦"),
            QStringLiteral("失去记忆的领航员发现自己的过去会毁灭星城。"),
            QStringLiteral("科幻悬疑"),
            QStringLiteral("青年"),
            QStringLiteral("80 万字"),
            &error),
        qPrintable(error));
    QVERIFY(project.isValid());
    QVERIFY(QFileInfo::exists(
        QDir(root).filePath(QStringLiteral(".nebula/novel.json"))));
    QVERIFY(QFileInfo::exists(
        QDir(root).filePath(
            QStringLiteral("00_项目/故事圣经.md"))));
    QVERIFY(project.notes().size() >= 15);
    Nebula::Skills::Runtime skills(
        QString(),
        temporary.filePath(QStringLiteral("user-skills")),
        temporary.filePath(QStringLiteral("enabled.json")));
    QVERIFY2(
        skills.refresh(
            {QDir(root).filePath(QStringLiteral(".nebula/skills"))},
            &error),
        qPrintable(error));
    QVERIFY(skills.find(QStringLiteral("novel-project")));

    const Nebula::Novel::Note* bible =
        project.findNote(QStringLiteral("故事圣经"));
    QVERIFY(bible);
    QCOMPARE(bible->status, QStringLiteral("canon"));
    const QVector<Nebula::Novel::Relation> relations =
        project.relations(bible->path, 2, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!relations.isEmpty());
    bool hasOutlink = false;
    for (const Nebula::Novel::Relation& relation : relations) {
        if (relation.direction == QStringLiteral("outlink")
            && relation.resolved) {
            hasOutlink = true;
        }
    }
    QVERIFY(hasOutlink);

    const QVector<Nebula::Novel::SearchHit> hits =
        project.search(QStringLiteral("领航员"), QStringLiteral("concept"));
    QVERIFY(!hits.isEmpty());
    QVERIFY(project.read(hits.first().note.path).contains(
        QStringLiteral("领航员")));
    const QVector<Nebula::Novel::SearchHit> broadHits =
        project.search(QStringLiteral(
            "原始构想 故事承诺 世界规则 主线 章节大纲"));
    QVERIFY(broadHits.size() >= 4);
    bool foundOriginalConcept = false;
    for (const Nebula::Novel::SearchHit& hit : broadHits) {
        if (hit.note.path
            == QStringLiteral("01_构思/原始构想.md")) {
            foundOriginalConcept = true;
            break;
        }
    }
    QVERIFY(foundOriginalConcept);

    QVERIFY2(project.beginRun(&error), qPrintable(error));
    const QString character =
        QStringLiteral("02_人物/林遥.md");
    QVERIFY2(
        project.stageFile(
            character,
            QStringLiteral(
                "---\n"
                "type: character\n"
                "status: canon\n"
                "aliases: [阿遥]\n"
                "---\n\n"
                "# 林遥\n\n"
                "林遥与[[顾长风]]共同追查旧航线。\n"),
            &error),
        qPrintable(error));
    QVERIFY2(
        project.stageSkill(
            QStringLiteral("novel-lin-yao-voice"),
            QStringLiteral("林遥语言风格"),
            QStringLiteral("写作林遥对话时使用。"),
            QStringLiteral(
                "# 林遥语言风格\n\n"
                "回答简短，避免直接承认恐惧。\n"),
            &error),
        qPrintable(error));
    const QVector<Nebula::Novel::StagedFile> staged =
        project.stagedFiles(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(staged.size(), 3);

    QVERIFY2(project.applyActiveRun(&error), qPrintable(error));
    QVERIFY(project.activeRunApplied());
    QVERIFY(QFileInfo::exists(
        QDir(root).filePath(character)));
    QVERIFY(QFileInfo::exists(
        QDir(root).filePath(
            QStringLiteral(
                ".nebula/skills/novel-lin-yao-voice/SKILL.md"))));
    QVERIFY2(
        skills.refresh(
            {QDir(root).filePath(QStringLiteral(".nebula/skills"))},
            &error),
        qPrintable(error));
    QVERIFY(skills.find(QStringLiteral("novel-lin-yao-voice")));
    QVERIFY(project.findNote(QStringLiteral("林遥")));

    QVERIFY2(project.beginRun(&error), qPrintable(error));
    QVERIFY2(
        project.stageFile(
            character,
            QStringLiteral(
                "---\n"
                "type: character\n"
                "status: canon\n"
                "---\n\n"
                "# 林遥\n\n"
                "修订后的林遥人物小传。\n"),
            &error),
        qPrintable(error));
    QVERIFY2(project.applyActiveRun(&error), qPrintable(error));
    QVERIFY(QFileInfo::exists(
        QDir(root).filePath(
            QStringLiteral(".nebula/backups/%1/%2")
                .arg(project.activeRunId(), character))));
}

void NovelProjectTest::rejectsUnsafePaths()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    const QString root =
        temporary.filePath(QStringLiteral("safe-project"));
    Nebula::Novel::Project project;
    QString error;
    QVERIFY2(
        project.create(
            root,
            QStringLiteral("安全测试"),
            QStringLiteral("测试路径边界。"),
            QString(),
            QString(),
            QString(),
            &error),
        qPrintable(error));
    QVERIFY2(project.beginRun(&error), qPrintable(error));
    QVERIFY(!project.stageFile(
        QStringLiteral("../outside.md"),
        QStringLiteral("# outside"),
        &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!project.stageFile(
        QStringLiteral(".nebula/novel.json"),
        QStringLiteral("{}"),
        &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!project.stageSkill(
        QStringLiteral("../bad"),
        QStringLiteral("Bad"),
        QStringLiteral("Bad id"),
        QStringLiteral("# Bad"),
        &error));
    QVERIFY(!error.isEmpty());
}

QTEST_MAIN(NovelProjectTest)

#include "tst_novel_project.moc"
