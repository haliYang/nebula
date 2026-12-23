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
                .contains(QStringLiteral("图表未取得")));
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

    void passesPreparedMermaidImagesToWorker()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString output =
            directory.filePath(QStringLiteral("diagram.docx"));
        const QString source = QStringLiteral(
            "graph TD\nA --> B");
        Nebula::DocxExport::MermaidDiagram diagram;
        diagram.source = source;
        diagram.pngBase64 = QStringLiteral(
            "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwC"
            "AAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=");
        Exporter exporter;
        QSignalSpy completed(
            &exporter, &Exporter::completed);
        QSignalSpy failed(&exporter, &Exporter::failed);

        QVERIFY(exporter.exportMarkdown(
            QStringLiteral("```mermaid\n%1\n```").arg(source),
            directory.filePath(QStringLiteral("diagram.md")),
            output,
            {diagram}));

        QTRY_VERIFY_WITH_TIMEOUT(
            completed.count() + failed.count() == 1, 30000);
        QVERIFY2(
            failed.isEmpty(),
            failed.isEmpty()
                ? ""
                : qPrintable(failed.first().at(1).toString()));
        QVERIFY(
            completed.first().at(1).toStringList().isEmpty());
        QVERIFY(QFileInfo(output).size() > 1000);
    }

    void cancellingDistinguishesUserActionFromFailure()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString output =
            directory.filePath(QStringLiteral("cancelled.docx"));
        Exporter exporter;
        QSignalSpy canceled(&exporter, &Exporter::canceled);
        QSignalSpy failed(&exporter, &Exporter::failed);
        QSignalSpy completed(&exporter, &Exporter::completed);

        QVERIFY(exporter.exportMarkdown(
            QStringLiteral("# Large conversion\n\n") + QString(100000, 'x'),
            directory.filePath(QStringLiteral("large.md")),
            output));
        exporter.cancel();

        QTRY_VERIFY_WITH_TIMEOUT(
            canceled.count() + failed.count() + completed.count() == 1,
            10000);
        QCOMPARE(canceled.count(), 1);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(completed.count(), 0);
        QVERIFY(!exporter.isRunning());
    }
};

QTEST_GUILESS_MAIN(DocxExporterTests)

#include "tst_docx_exporter.moc"
