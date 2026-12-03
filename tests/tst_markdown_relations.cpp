#include <QtTest>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "links/MarkdownRelations.h"

#include <algorithm>

class MarkdownRelationsTest final : public QObject
{
    Q_OBJECT

private slots:
    void collectsUnsavedOutlinksAndBacklinks();
    void reusesUnchangedFileIndex();

private:
    static void writeFile(
        const QString& path, const QString& content);
};

void MarkdownRelationsTest::writeFile(
    const QString& path, const QString& content)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(content.toUtf8()),
             content.toUtf8().size());
}

void MarkdownRelationsTest::collectsUnsavedOutlinksAndBacklinks()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.path();
    const QString pathA =
        QDir(root).filePath(QStringLiteral("A.md"));
    const QString pathB =
        QDir(root).filePath(QStringLiteral("B.md"));
    const QString pathC =
        QDir(root).filePath(QStringLiteral("C.md"));
    writeFile(pathA, QStringLiteral(
        "# Note A\n\n[[B]]\n"));
    writeFile(pathB, QStringLiteral(
        "# Note B\n\n[[A]]\n"));
    writeFile(pathC, QStringLiteral(
        "# Note C\n\nNo links.\n"));

    const QString liveContent = QStringLiteral(
        "# Note A live\n\n"
        "[[B|Bee]]\n"
        "[C](C.md#Heading)\n"
        "[Missing](D.md)\n"
        "[[B]]\n"
        "[Top](#note-a)\n"
        "[Web](https://example.com)\n");
    const MarkdownRelationsResult result =
        collectMarkdownRelations(
            {root}, pathA, QStringLiteral("Note A live"),
            liveContent);

    QCOMPARE(result.scannedNotes, 3);
    QCOMPARE(result.currentTitle,
             QStringLiteral("Note A live"));
    QCOMPARE(result.backlinks.size(), 1);
    QCOMPARE(result.backlinks.first().notePath, pathB);
    QCOMPARE(result.backlinks.first().title,
             QStringLiteral("Note B"));
    QCOMPARE(result.backlinks.first().line, 3);

    QCOMPARE(result.outlinks.size(), 3);
    QCOMPARE(result.unresolvedOutlinks(), 1);
    const auto findEntry =
        [&result](const QString& fileName) {
            return std::find_if(
                result.outlinks.cbegin(),
                result.outlinks.cend(),
                [&fileName](
                    const MarkdownRelationEntry& entry) {
                    return QFileInfo(entry.notePath).fileName()
                        == fileName;
                });
        };
    const auto noteB = findEntry(QStringLiteral("B.md"));
    const auto noteC = findEntry(QStringLiteral("C.md"));
    QVERIFY(noteB != result.outlinks.cend());
    QVERIFY(noteC != result.outlinks.cend());
    QCOMPARE(noteB->occurrences, 2);
    QCOMPARE(noteB->references.size(), 2);
    QCOMPARE(noteB->references.at(0).line, 3);
    QCOMPARE(noteB->references.at(1).line, 6);
    QCOMPARE(noteB->line, 3);
    QVERIFY(noteC->resolved);
    QCOMPARE(noteC->fragment, QStringLiteral("Heading"));
    QCOMPARE(noteC->line, 4);

    const auto missing = std::find_if(
        result.outlinks.cbegin(), result.outlinks.cend(),
        [](const MarkdownRelationEntry& entry) {
            return !entry.resolved;
        });
    QVERIFY(missing != result.outlinks.cend());
    QCOMPARE(missing->label, QStringLiteral("Missing"));
    QCOMPARE(missing->line, 5);
}

void MarkdownRelationsTest::reusesUnchangedFileIndex()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.path();
    const QString pathA =
        QDir(root).filePath(QStringLiteral("A.md"));
    const QString pathB =
        QDir(root).filePath(QStringLiteral("B.md"));
    const QString pathC =
        QDir(root).filePath(QStringLiteral("C.md"));
    writeFile(pathA, QStringLiteral(
        "# Note A\n\n[[B]]\n"));
    writeFile(pathB, QStringLiteral(
        "# Note B\n\n[[A]]\n"));
    writeFile(pathC, QStringLiteral(
        "# Note C\n\nNo links.\n"));

    MarkdownRelationsIndex index;
    const QString contentA =
        QStringLiteral("# Note A\n\n[[B]]\n");
    const MarkdownRelationsResult first =
        index.refresh(
            {root}, pathA, QStringLiteral("Note A"),
            contentA);
    QCOMPARE(first.scannedNotes, 3);
    QCOMPARE(first.parsedNotes, 3);
    QCOMPARE(first.reusedNotes, 0);
    QCOMPARE(first.backlinks.size(), 1);
    QCOMPARE(first.outlinks.size(), 1);

    const MarkdownRelationsResult second =
        index.refresh(
            {root}, pathA, QStringLiteral("Note A"),
            contentA);
    QCOMPARE(second.parsedNotes, 0);
    QCOMPARE(second.reusedNotes, 3);
    QCOMPARE(second.backlinks.size(), 1);
    QCOMPARE(second.outlinks.size(), 1);

    writeFile(pathC, QStringLiteral(
        "# Note C changed\n\n[[A]]\n"));
    const MarkdownRelationsResult changed =
        index.refresh(
            {root}, pathA, QStringLiteral("Note A"),
            contentA);
    QCOMPARE(changed.parsedNotes, 1);
    QCOMPARE(changed.reusedNotes, 2);
    QCOMPARE(changed.backlinks.size(), 2);

    const QString liveA = QStringLiteral(
        "# Note A live\n\n[[C]]\n");
    const MarkdownRelationsResult live =
        index.refresh(
            {root}, pathA, QStringLiteral("Note A live"),
            liveA);
    QCOMPARE(live.currentTitle, QStringLiteral("Note A live"));
    QCOMPARE(live.outlinks.size(), 1);
    QCOMPARE(live.outlinks.first().notePath, pathC);

    auto cancelled = std::make_shared<std::atomic_bool>(true);
    const MarkdownRelationsResult stopped =
        index.refresh(
            {root}, pathA, QStringLiteral("Note A"),
            contentA, cancelled);
    QVERIFY(stopped.cancelled);
}

int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    MarkdownRelationsTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_markdown_relations.moc"
