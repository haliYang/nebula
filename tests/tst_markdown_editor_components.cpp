#include "notebooks/NotebookRepository.h"
#include "preview/OutlineParser.h"
#include "preview/PreviewDocumentBuilder.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

class MarkdownEditorComponentsTest : public QObject
{
    Q_OBJECT

private slots:
    void parsesMarkdownHeadings();
    void ignoresHeadingsInsideFences();
    void injectsSequentialHeadingAnchors();
    void persistsNotebookRepositoryState();
};

void MarkdownEditorComponentsTest::parsesMarkdownHeadings()
{
    const auto entries = MarkdownOutline::parse(
        QStringLiteral(
            "# Alpha\n\n"
            "## **Beta**\n\n"
            "Gamma\n"
            "-----\n"),
        QStringLiteral("Untitled"));

    QCOMPARE(entries.size(), 3);
    QCOMPARE(entries.at(0).line, 0);
    QCOMPARE(entries.at(0).level, 1);
    QCOMPARE(entries.at(0).text, QStringLiteral("Alpha"));
    QCOMPARE(entries.at(1).line, 2);
    QCOMPARE(entries.at(1).level, 2);
    QCOMPARE(entries.at(1).text, QStringLiteral("Beta"));
    QCOMPARE(entries.at(2).line, 4);
    QCOMPARE(entries.at(2).level, 2);
    QCOMPARE(entries.at(2).text, QStringLiteral("Gamma"));
}

void MarkdownEditorComponentsTest::ignoresHeadingsInsideFences()
{
    const auto entries = MarkdownOutline::parse(
        QStringLiteral(
            "# Visible\n"
            "```markdown\n"
            "# Hidden\n"
            "```\n"
            "## Also visible\n"),
        QStringLiteral("Untitled"));

    QCOMPARE(entries.size(), 2);
    QCOMPARE(entries.at(0).text, QStringLiteral("Visible"));
    QCOMPARE(entries.at(1).text, QStringLiteral("Also visible"));
    QCOMPARE(entries.at(1).line, 4);
}

void MarkdownEditorComponentsTest::injectsSequentialHeadingAnchors()
{
    int nextHeading = 3;
    const QString anchored =
        PreviewDocumentBuilder::injectHeadingAnchors(
            QStringLiteral("<h1>One</h1><h2>Two</h2>"),
            &nextHeading);

    QVERIFY(anchored.contains(
        QStringLiteral("<a name=\"md-heading-3\"></a><h1 id=\"md-heading-3\">")));
    QVERIFY(anchored.contains(
        QStringLiteral("<a name=\"md-heading-4\"></a><h2 id=\"md-heading-4\">")));
    QCOMPARE(nextHeading, 5);
}

void MarkdownEditorComponentsTest::persistsNotebookRepositoryState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString metadataPath =
        directory.filePath(QStringLiteral("state/notebooks.json"));
    const QString defaultRoot =
        directory.filePath(QStringLiteral("notebooks"));

    NotebookRepository repository(metadataPath, defaultRoot);
    QString error;
    QVERIFY2(repository.load(QStringLiteral("My Notes"), &error),
             qPrintable(error));
    QCOMPARE(repository.notebooks().size(), 1);
    QVERIFY(QDir(repository.notebooks().first().rootPath).exists());

    const QString extraRoot =
        directory.filePath(QStringLiteral("extra"));
    QVERIFY(QDir().mkpath(extraRoot));
    repository.append(QStringLiteral("Extra"), extraRoot);
    NotebookInfo* extra = repository.findRoot(extraRoot);
    QVERIFY(extra);
    extra->name = QStringLiteral("Renamed");
    QVERIFY2(repository.save(&error), qPrintable(error));

    NotebookRepository restored(metadataPath, defaultRoot);
    QVERIFY2(restored.load(QStringLiteral("My Notes"), &error),
             qPrintable(error));
    QCOMPARE(restored.notebooks().size(), 2);
    const NotebookInfo* renamed = restored.findRoot(extraRoot);
    QVERIFY(renamed);
    QCOMPARE(renamed->name, QStringLiteral("Renamed"));
}

QTEST_MAIN(MarkdownEditorComponentsTest)

#include "tst_markdown_editor_components.moc"
