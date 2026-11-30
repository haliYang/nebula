#include <nebula/skills/SkillRuntime.h>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

namespace {
QString createSkill(
    const QString& root,
    const QString& id,
    const QString& name,
    const QString& version)
{
    const QString directory = QDir(root).filePath(id);
    QDir().mkpath(directory);
    QJsonObject publisher;
    publisher.insert(QStringLiteral("id"), QStringLiteral("tests"));
    publisher.insert(QStringLiteral("name"), QStringLiteral("Tests"));
    QJsonObject manifest;
    manifest.insert(QStringLiteral("schemaVersion"), 1);
    manifest.insert(QStringLiteral("id"), id);
    manifest.insert(QStringLiteral("name"), name);
    manifest.insert(QStringLiteral("version"), version);
    manifest.insert(
        QStringLiteral("description"), QStringLiteral("Test skill"));
    manifest.insert(QStringLiteral("publisher"), publisher);
    QJsonObject editorAction;
    editorAction.insert(QStringLiteral("id"), QStringLiteral("review"));
    editorAction.insert(QStringLiteral("label"), QStringLiteral("Review"));
    editorAction.insert(
        QStringLiteral("scopes"),
        QJsonArray{
            QStringLiteral("selection"),
            QStringLiteral("document")});
    editorAction.insert(QStringLiteral("output"), QStringLiteral("review"));
    editorAction.insert(QStringLiteral("write"), false);
    QJsonObject editor;
    editor.insert(
        QStringLiteral("actions"), QJsonArray{editorAction});
    manifest.insert(QStringLiteral("editor"), editor);
    QFile manifestFile(
        QDir(directory).filePath(QStringLiteral("manifest.json")));
    if (!manifestFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return QString();
    }
    manifestFile.write(
        QJsonDocument(manifest).toJson(QJsonDocument::Indented));
    manifestFile.close();
    QFile instructions(
        QDir(directory).filePath(QStringLiteral("SKILL.md")));
    if (!instructions.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return QString();
    }
    instructions.write(
        QStringLiteral("# %1\n\nFollow %1 instructions.")
            .arg(name).toUtf8());
    return directory;
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    return file.readAll();
}

QByteArray skillBundle(const QString& directory)
{
    QJsonObject files;
    files.insert(
        QStringLiteral("manifest.json"),
        QString::fromLatin1(
            readFile(
                QDir(directory).filePath(
                    QStringLiteral("manifest.json")))
                .toBase64()));
    files.insert(
        QStringLiteral("SKILL.md"),
        QString::fromLatin1(
            readFile(
                QDir(directory).filePath(
                    QStringLiteral("SKILL.md")))
                .toBase64()));
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("files"), files);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}
}

class SkillRuntimeTest final : public QObject
{
    Q_OBJECT

private slots:
    void managesLocalSkills();
};

void SkillRuntimeTest::managesLocalSkills()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString builtIn =
        directory.filePath(QStringLiteral("builtin"));
    const QString user =
        directory.filePath(QStringLiteral("user"));
    const QString workspace =
        directory.filePath(QStringLiteral("workspace"));
    const QString state =
        directory.filePath(QStringLiteral("state/enabled.json"));
    QDir().mkpath(user);
    QDir().mkpath(workspace);

    createSkill(
        builtIn, QStringLiteral("reviewer"),
        QStringLiteral("Built-in Reviewer"), QStringLiteral("1.0.0"));
    const QString builtInReference = QDir(builtIn)
        .filePath(QStringLiteral("reviewer/references/checklist.md"));
    QDir().mkpath(QFileInfo(builtInReference).absolutePath());
    QFile referenceFile(builtInReference);
    QVERIFY(referenceFile.open(
        QIODevice::WriteOnly | QIODevice::Truncate));
    referenceFile.write(
        QByteArrayLiteral("# Review Checklist\n\nCheck every step."));
    referenceFile.close();
    const QString installedSource = createSkill(
        directory.filePath(QStringLiteral("incoming")),
        QStringLiteral("writer"),
        QStringLiteral("Writer"), QStringLiteral("1.0.0"));
    QVERIFY(!installedSource.isEmpty());
    const QString bundledSource = createSkill(
        directory.filePath(QStringLiteral("market-incoming")),
        QStringLiteral("market-skill"),
        QStringLiteral("Market Skill"), QStringLiteral("1.0.0"));
    QVERIFY(!bundledSource.isEmpty());

    Nebula::Skills::Runtime runtime(
        builtIn, user, state);
    QString error;
    QVERIFY2(runtime.refresh({}, &error), qPrintable(error));
    QCOMPARE(runtime.skills().size(), 1);
    QCOMPARE(runtime.skills().first().source,
             Nebula::Skills::Source::BuiltIn);
    QCOMPARE(
        runtime.skills().first().editorActions.size(), 1);
    QCOMPARE(
        runtime.skills().first().editorActions.first().id,
        QStringLiteral("review"));
    QCOMPARE(runtime.skills().first().resources.size(), 1);
    QCOMPARE(
        runtime.skills().first().resources.first().kind,
        Nebula::Skills::ResourceKind::Reference);
    QCOMPARE(
        runtime.skills().first().resources.first().title,
        QStringLiteral("Review Checklist"));
    QCOMPARE(
        runtime.readResource(
            QStringLiteral("reviewer"),
            QStringLiteral("references/checklist.md")),
        QStringLiteral(
            "# Review Checklist\n\nCheck every step."));
    QVERIFY(runtime.instructionsWithReferences(
        QStringLiteral("reviewer"))
                .contains(QStringLiteral("Check every step.")));
    QVERIFY(runtime.readResource(
        QStringLiteral("reviewer"),
        QStringLiteral("../outside.md"))
                .isEmpty());
    QVERIFY(runtime.setEnabled(
        QStringLiteral("reviewer"), true, &error));
    QVERIFY(runtime.contextForEnabledSkills().contains(
        QStringLiteral("Built-in Reviewer")));

    QVERIFY2(runtime.installFromDirectory(
                 installedSource, &error),
             qPrintable(error));
    QCOMPARE(runtime.skills().size(), 2);
    const Nebula::Skills::Skill* writer =
        runtime.find(QStringLiteral("writer"));
    QVERIFY(writer);
    QCOMPARE(writer->source, Nebula::Skills::Source::User);

    QVERIFY2(
        runtime.installFromBundle(
            skillBundle(bundledSource),
            QStringLiteral("market-skill"), &error),
        qPrintable(error));
    const Nebula::Skills::Skill* market =
        runtime.find(QStringLiteral("market-skill"));
    QVERIFY(market);
    QCOMPARE(market->source, Nebula::Skills::Source::User);
    QVERIFY(runtime.setEnabled(
        QStringLiteral("market-skill"), true, &error));
    const QString updatedSource = createSkill(
        directory.filePath(QStringLiteral("market-v2")),
        QStringLiteral("market-skill"),
        QStringLiteral("Market Skill"), QStringLiteral("2.0.0"));
    QVERIFY(!updatedSource.isEmpty());
    QVERIFY2(
        runtime.updateFromBundle(
            skillBundle(updatedSource),
            QStringLiteral("market-skill"), &error),
        qPrintable(error));
    market = runtime.find(QStringLiteral("market-skill"));
    QVERIFY(market);
    QCOMPARE(market->version, QStringLiteral("2.0.0"));
    QVERIFY(market->enabled);
    QVERIFY(!runtime.updateFromBundle(
        skillBundle(bundledSource),
        QStringLiteral("market-skill"), &error));
    QVERIFY(error.contains(QStringLiteral("不高于")));

    createSkill(
        workspace, QStringLiteral("reviewer"),
        QStringLiteral("Workspace Reviewer"), QStringLiteral("3.0.0"));
    QVERIFY(runtime.refresh({workspace}, &error));
    const Nebula::Skills::Skill* reviewer =
        runtime.find(QStringLiteral("reviewer"));
    QVERIFY(reviewer);
    QCOMPARE(reviewer->source, Nebula::Skills::Source::Workspace);
    QCOMPARE(reviewer->name, QStringLiteral("Workspace Reviewer"));
    QVERIFY(reviewer->enabled);

    QVERIFY2(runtime.removeSkill(
                 QStringLiteral("writer"), &error),
             qPrintable(error));
    QVERIFY(!runtime.find(QStringLiteral("writer")));

    Nebula::Skills::Runtime restored(
        builtIn, user, state);
    QVERIFY(restored.refresh({}, &error));
    const Nebula::Skills::Skill* restoredReviewer =
        restored.find(QStringLiteral("reviewer"));
    QVERIFY(restoredReviewer);
    QVERIFY(restoredReviewer->enabled);
}

QTEST_MAIN(SkillRuntimeTest)

#include "tst_skill_runtime.moc"
