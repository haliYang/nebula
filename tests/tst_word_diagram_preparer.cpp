#include "export/WordDiagramPreparer.h"

#include <nebula/markdown/MarkdownRuntime.h>

#include <QApplication>
#include <QEventLoop>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QWidget>
#include <QtTest>

class WordDiagramPreparerTests final : public QObject
{
    Q_OBJECT

private slots:
    void rendersOfflineMermaidAsPrintPng()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        MarkdownRuntime runtime(
            QCoreApplication::applicationDirPath());
        QWidget parent;
        MarkdownRenderer::RenderOptions options;
        options.baseUrl = QUrl::fromLocalFile(
            directory.filePath(QStringLiteral("diagram.md")));
        const QString source = QStringLiteral(
            "graph TD\nA[开始] --> B[结束]");
        const QString rendered = runtime.renderHtml(
            QStringLiteral("```mermaid\n%1\n```").arg(source));
        QVERIFY2(
            rendered.contains(QStringLiteral("language-mermaid")),
            qPrintable(rendered));

        bool called = false;
        QString error;
        QList<PreparedMermaidDiagram> diagrams;
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        WordDiagramPreparer::prepare(
            &runtime,
            QStringLiteral("```mermaid\n%1\n```").arg(source),
            options,
            &parent,
            [&](const QList<PreparedMermaidDiagram>& values,
                const QString& message) {
                called = true;
                diagrams = values;
                error = message;
                loop.quit();
            });
        timeout.start(30000);
        if (!called) {
            loop.exec();
        }

        QVERIFY2(called, "Mermaid preparation timed out");
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(diagrams.size(), 1);
        QVERIFY(
            diagrams.first().source.contains(
                QStringLiteral("graph TD")));
        const QByteArray png = QByteArray::fromBase64(
            diagrams.first().pngBase64.toLatin1());
        QVERIFY(png.startsWith("\x89PNG\r\n\x1a\n"));
        const QImage image = QImage::fromData(png, "PNG");
        QVERIFY(!image.isNull());
        QVERIFY2(
            image.width() >= 32,
            qPrintable(QStringLiteral("%1x%2").arg(image.width()).arg(image.height())));
        QVERIFY(image.height() >= 16);
    }
};

QTEST_MAIN(WordDiagramPreparerTests)

#include "tst_word_diagram_preparer.moc"
