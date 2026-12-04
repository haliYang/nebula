#include "nebula/markdown/MarkdownRenderer.h"

#include <QImage>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QtTest>

class MarkdownRendererTest : public QObject
{
    Q_OBJECT

private slots:
    void rendersGfmStructures();
    void rendersFootnotes();
    void marksLatexMathForTheDisplayLayer();
    void rendersSafeRawHtmlAndSanitizesScripts();
    void rendersEqualsHighlight();
    void allowsOnlyExistingLocalImagesWhenRequested();
    void allowsSafeEmbeddedImagesWhenRequested();
    void roundTripsBackendIds();
    void qtMarkdownBackendBuildsDocument();
};

void MarkdownRendererTest::rendersGfmStructures()
{
    const QString markdown = QStringLiteral(
        "## 标题\n\n"
        "| A | B |\n|---|---|\n| 1 | 2 |\n\n"
        "~~删除~~\n\n"
        "- [x] 完成\n- [ ] 待办\n\n"
        "```cpp {2-3}\nint value = 42;\n```\n");
    const QString html = MarkdownRenderer::toHtml(markdown);

    QVERIFY(html.contains(QStringLiteral("<table>")));
    QVERIFY(html.contains(QStringLiteral("<h2>")));
    QVERIFY(html.contains(QStringLiteral("text-decoration: line-through")));
    QVERIFY(html.contains(QStringLiteral("☑")));
    QVERIFY(html.contains(QStringLiteral("☐")));
    QVERIFY(html.contains(
        QStringLiteral("class=\"task-checkbox is-checked\"")));
    QVERIFY(html.contains(QStringLiteral("language-cpp")));
    QVERIFY(html.contains(QStringLiteral("data-info=\"cpp {2-3}\"")));
    QVERIFY(html.contains(QStringLiteral("int value = 42;")));
}

void MarkdownRendererTest::rendersFootnotes()
{
    const QString html = MarkdownRenderer::toHtml(QStringLiteral(
        "正文[^说明]。\n\n[^说明]: 脚注内容。"));

    QVERIFY(html.contains(QStringLiteral("id=\"fnref-1-1\"")));
    QVERIFY(html.contains(QStringLiteral("id=\"fn-1\"")));
    QVERIFY(html.contains(QStringLiteral("class=\"footnote-backref\"")));
}

void MarkdownRendererTest::marksLatexMathForTheDisplayLayer()
{
    const QString markdown = QStringLiteral(
        "行内公式 $E = mc^2$。\n\n"
        "$$\n"
        "\\int_0^1 x^2 \\, dx = \\frac{1}{3}\n"
        "$$");
    const QString html = MarkdownRenderer::toHtml(markdown);

    // WebEngine 层依赖这两个语义节点调用 KaTeX；如果 md4c flag 被误删，
    // 页面虽然仍可显示 Markdown，但公式会退化成难以阅读的源码。
    QVERIFY(html.contains(QStringLiteral("<x-equation>")));
    QVERIFY(html.contains(
        QStringLiteral("<x-equation type=\"display\">")));
}

void MarkdownRendererTest::rendersSafeRawHtmlAndSanitizesScripts()
{
    const QString markdown = QStringLiteral(
        "<div class=\"notice\">安全 HTML</div>\n\n"
        "<script>alert('x')</script>\n\n"
        "<a href=\"javascript:alert(1)\" onclick=\"alert(2)\">危险链接</a>\n\n"
        "![local](file:///C:/secret.png)\n\n"
        "[safe](https://example.com)");
    const QString html = MarkdownRenderer::toHtml(markdown);

    QVERIFY(html.contains(QStringLiteral("<div class=\"notice\">"),
                          Qt::CaseInsensitive));
    QVERIFY(!html.contains(QStringLiteral("<script>"),
                           Qt::CaseInsensitive));
    QVERIFY(!html.contains(QStringLiteral("onclick"),
                           Qt::CaseInsensitive));
    QVERIFY(!html.contains(QStringLiteral("javascript:"),
                           Qt::CaseInsensitive));
    QVERIFY(!html.contains(QStringLiteral("<img"),
                           Qt::CaseInsensitive));
    QVERIFY(!html.contains(QStringLiteral("file:///C:/secret.png"),
                           Qt::CaseInsensitive));
    QVERIFY(html.contains(QStringLiteral("https://example.com")));
}

void MarkdownRendererTest::rendersEqualsHighlight()
{
    const QString html = MarkdownRenderer::toHtml(
        QStringLiteral("这是 ==需要高亮== 的文字。"));

    QVERIFY(html.contains(QStringLiteral("<mark>"),
                          Qt::CaseInsensitive));
    QVERIFY(html.contains(QStringLiteral("需要高亮")));
}

void MarkdownRendererTest::allowsOnlyExistingLocalImagesWhenRequested()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath =
        directory.filePath(QStringLiteral("preview.png"));
    QImage image(8, 8, QImage::Format_ARGB32);
    image.fill(Qt::cyan);
    QVERIFY(image.save(imagePath));

    const QString markdown = QStringLiteral(
        "![local](preview.png \"320x180\")\n\n"
        "![remote](https://example.com/image.png)\n\n"
        "![missing](missing.png)");

    const QString stripped = MarkdownRenderer::toHtml(markdown);
    QVERIFY(!stripped.contains(QStringLiteral("<img")));

    MarkdownRenderer::RenderOptions options;
    options.imagePolicy = MarkdownRenderer::ImagePolicy::AllowLocalFiles;
    options.baseUrl = QUrl::fromLocalFile(
        directory.path() + QLatin1Char('/'));
    const QString html = MarkdownRenderer::toHtml(markdown, options);
    QVERIFY(html.contains(QStringLiteral("<img")));
    QVERIFY(html.contains(
        QUrl::fromLocalFile(imagePath).toString(QUrl::FullyEncoded)));
    QVERIFY(html.contains(QStringLiteral("alt=\"local\"")));
    QVERIFY(html.contains(QStringLiteral("title=\"320x180\"")));
    QCOMPARE(html.count(QStringLiteral("<img")), 1);
    QVERIFY(!html.contains(QStringLiteral("example.com/image.png")));
    QVERIFY(!html.contains(QStringLiteral("missing.png")));
}

void MarkdownRendererTest::allowsSafeEmbeddedImagesWhenRequested()
{
    const QString embedded =
        QStringLiteral(
            "data:image/png;base64,"
            "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwC"
            "AAAAC0lEQVR42mP8/x8AAusB9Y9Z4QAAAABJRU5ErkJggg==");
    const QString markdown = QStringLiteral(
        "![embedded](%1)\n\n"
        "![unsafe](data:text/html;base64,PHNjcmlwdD4=)\n\n"
        "![remote](https://example.com/image.png)")
        .arg(embedded);

    MarkdownRenderer::RenderOptions localOnly;
    localOnly.imagePolicy =
        MarkdownRenderer::ImagePolicy::AllowLocalFiles;
    QVERIFY(!MarkdownRenderer::toHtml(markdown, localOnly)
                 .contains(embedded));

    MarkdownRenderer::RenderOptions options;
    options.imagePolicy =
        MarkdownRenderer::ImagePolicy::AllowLocalFilesAndData;
    const QString html =
        MarkdownRenderer::toHtml(markdown, options);
    QVERIFY(html.contains(embedded));
    QVERIFY(!html.contains(QStringLiteral("data:text/html")));
    QVERIFY(!html.contains(QStringLiteral("example.com/image.png")));
    QCOMPARE(html.count(QStringLiteral("<img")), 1);
}

void MarkdownRendererTest::roundTripsBackendIds()
{
    const QList<MarkdownRenderer::Backend> backends = {
        MarkdownRenderer::Backend::Md4c,
        MarkdownRenderer::Backend::QtMarkdown,
        MarkdownRenderer::Backend::WebEngine,
        MarkdownRenderer::Backend::QmlNative
    };
    for (MarkdownRenderer::Backend backend : backends) {
        QCOMPARE(
            MarkdownRenderer::backendFromId(
                MarkdownRenderer::backendId(backend)),
            backend);
        MarkdownRenderer::setActiveBackend(backend);
        QCOMPARE(MarkdownRenderer::activeBackend(), backend);
    }
    // qml 是持久化到 QSettings 的稳定标识，不能随显示名称或实现调整而变化。
    QCOMPARE(
        MarkdownRenderer::backendId(MarkdownRenderer::Backend::QmlNative),
        QStringLiteral("qml"));
    QCOMPARE(
        MarkdownRenderer::backendFromId(QStringLiteral("qml")),
        MarkdownRenderer::Backend::QmlNative);
    MarkdownRenderer::setActiveBackend(MarkdownRenderer::Backend::Md4c);
}

void MarkdownRendererTest::qtMarkdownBackendBuildsDocument()
{
    QTextDocument document;
    MarkdownRenderer::renderQtMarkdown(
        &document, QStringLiteral("# Qt 标题\n\n**粗体**"));
    QVERIFY(document.toPlainText().contains(QStringLiteral("Qt 标题")));
    QVERIFY(document.toPlainText().contains(QStringLiteral("粗体")));
}

QTEST_APPLESS_MAIN(MarkdownRendererTest)

#include "tst_markdownrenderer.moc"


