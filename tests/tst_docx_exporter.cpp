#include <nebula/docx_export/DocxExporter.h>

#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using Nebula::DocxExport::Exporter;

class DocxExporterTests final : public QObject
{
    Q_OBJECT

private slots:
    void exportsEditorBufferAndReportsWarnings()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString output =
            directory.filePath(QStringLiteral("报告.docx"));
        Exporter exporter;
        QSignalSpy completed(
            &exporter, &Exporter::completed);
        QSignalSpy failed(&exporter, &Exporter::failed);

        QVERIFY(exporter.exportMarkdown(
            QStringLiteral(
                "# 导出测试\n\n"
                "正文包含 **粗体** 和 [链接](https://example.com)。\n\n"
                "```mermaid\n"
                "graph TD\nA-->B\n"
                "```\n"),
            directory.filePath(QStringLiteral("报告.md")),
            output));

        QTRY_VERIFY_WITH_TIMEOUT(
            completed.count() + failed.count() == 1, 30000);
        QVERIFY2(
            failed.isEmpty(),
            failed.isEmpty()
                ? ""
                : qPrintable(
                    failed.first().at(1).toString()));
        QCOMPARE(completed.count(), 1);
        QCOMPARE(
            completed.first().at(0).toString(), output);
        QVERIFY(
            completed.first().at(1).toStringList().join(QLatin1Char('\n'))
                .contains(QStringLiteral("Mermaid")));
        QVERIFY(QFileInfo(output).size() > 1000);
    }

    void rejectsUnavailableRuntimeWithActionableError()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QByteArray previous =
            qgetenv("NEBULA_DOCX_WORKER");
        qputenv(
            "NEBULA_DOCX_WORKER",
            directory.filePath(QStringLiteral("missing-worker.exe"))
                .toUtf8());
        Exporter exporter;
        QSignalSpy failed(&exporter, &Exporter::failed);
        QVERIFY(!exporter.exportMarkdown(
            QStringLiteral("text"),
            QString(),
            directory.filePath(QStringLiteral("out.docx"))));
        QCOMPARE(failed.count(), 1);
        QVERIFY(
            failed.first().at(1).toString().contains(
                QStringLiteral("未找到内置 Word 导出组件")));
        if (previous.isNull()) {
            qunsetenv("NEBULA_DOCX_WORKER");
        } else {
            qputenv("NEBULA_DOCX_WORKER", previous);
        }
    }
};

QTEST_GUILESS_MAIN(DocxExporterTests)

#include "tst_docx_exporter.moc"
