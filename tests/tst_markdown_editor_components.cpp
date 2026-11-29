#include "ai/ConversationController.h"
#include "ai/ConversationPanel.h"
#include "ai/SharedAiConfig.h"
#include "HtmlHighlighter.h"
#include "MarkdownHighlighter.h"
#include "StructuredDataHighlighter.h"
#include "document/DocumentSessionStore.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentWorkspace.h"
#include "document/DocumentTypes.h"
#include "document/StructuredSourceFormatter.h"
#include "editor/MarkdownEditorCommands.h"
#include "editor/WebEngineMarkdownEditor.h"
#include "notebooks/NotebookRepository.h"
#include "notebooks/NotebookPanel.h"
#include "notebooks/NewNoteDialog.h"
#include "preview/OutlineParser.h"
#include "preview/MarkdownPreviewWidgets.h"
#include "preview/PreviewDocumentBuilder.h"
#include "ui/EditorViewActions.h"
#include "ui/FormattingToolBar.h"

#include <QAction>
#include <QActionGroup>
#include <QComboBox>
#include <QColor>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QImage>
#include <QMainWindow>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QQuickItem>
#include <QQuickView>
#include <QQuickWidget>
#include <QSignalSpy>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QStandardPaths>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QVariantMap>

namespace {
QTextCharFormat formatAt(
    QTextDocument* document, int blockNumber, int offset)
{
    const QTextBlock block = document->findBlockByNumber(blockNumber);
    QTextCharFormat result;
    if (!block.isValid() || !block.layout()) {
        return result;
    }
    for (const QTextLayout::FormatRange& range : block.layout()->formats()) {
        if (offset >= range.start
            && offset < range.start + range.length) {
            result = range.format;
        }
    }
    return result;
}

QByteArray minimalPdfDocument()
{
    QByteArray document = QByteArrayLiteral("%PDF-1.4\n");
    QVector<int> offsets(6, -1);
    auto addObject = [&document, &offsets](
                         int number, const QByteArray& body) {
        offsets[number] = document.size();
        document += QByteArray::number(number);
        document += QByteArrayLiteral(" 0 obj\n");
        document += body;
        document += QByteArrayLiteral("\nendobj\n");
    };

    addObject(1, QByteArrayLiteral(
        "<< /Type /Catalog /Pages 2 0 R >>"));
    addObject(2, QByteArrayLiteral(
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>"));
    addObject(3, QByteArrayLiteral(
        "<< /Type /Page /Parent 2 0 R "
        "/MediaBox [0 0 612 792] "
        "/Resources << /Font << /F1 5 0 R >> >> "
        "/Contents 4 0 R >>"));
    const QByteArray stream =
        QByteArrayLiteral(
            "BT /F1 24 Tf 72 720 Td "
            "(Nebula PDF preview) Tj ET");
    QByteArray streamObject =
        QByteArrayLiteral("<< /Length ")
        + QByteArray::number(stream.size())
        + QByteArrayLiteral(" >>\nstream\n")
        + stream + QByteArrayLiteral("\nendstream");
    addObject(4, streamObject);
    addObject(5, QByteArrayLiteral(
        "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"));

    const int xrefOffset = document.size();
    document += QByteArrayLiteral("xref\n0 6\n");
    document += QByteArrayLiteral("0000000000 65535 f \n");
    for (int index = 1; index < offsets.size(); ++index) {
        document += QStringLiteral("%1 00000 n \n")
            .arg(offsets.at(index), 10, 10, QLatin1Char('0'))
            .toLatin1();
    }
    document += QByteArrayLiteral(
        "trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n");
    document += QByteArray::number(xrefOffset);
    document += QByteArrayLiteral("\n%%EOF\n");
    return document;
}
}

class MarkdownEditorComponentsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void parsesMarkdownHeadings();
    void ignoresHeadingsInsideFences();
    void injectsSequentialHeadingAnchors();
    void loadsPreviewResources();
    void highlightsRichMarkdownSyntax();
    void keepsCodeFencesSemantic();
    void recognizesDocumentTypes();
    void newNoteDialogOffersDocumentTypes();
    void highlightsHtmlSource();
    void highlightsStructuredSource();
    void formatsStructuredSource();
    void foldsCodeBlocks();
    void loadsCodeMirrorLiveEditor();
    void previewsInteractiveHtmlAndNavigates();
    void displaysPdfInWebEngine();
    void loadsImageViewer();
    void loadsVideoViewer();
    void playsVideoWhenProvided();
    void persistsNotebookRepositoryState();
    void roundTripsDocumentSession();
    void managesConversationSelection();
    void buildsConversationPanel();
    void resolvesSharedConversationPathOverride();
    void selectsNotebookDirectory();
    void tracksDocumentWorkspaceState();
    void controlsDocumentTabs();
    void buildsEditorViewActions();
    void buildsFormattingToolbar();
};

void MarkdownEditorComponentsTest::initTestCase()
{
    if (qEnvironmentVariableIsEmpty(
            "QT_MULTIMEDIA_PREFERRED_PLUGINS")) {
        qputenv(
            "QT_MULTIMEDIA_PREFERRED_PLUGINS",
            QByteArrayLiteral("windowsmediafoundation"));
    }
}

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

void MarkdownEditorComponentsTest::loadsPreviewResources()
{
    const QString document =
        PreviewDocumentBuilder::webDocument(
            QStringLiteral("<p>preview</p>"));
    QVERIFY(document.contains(QStringLiteral("--md-background")));
    QVERIFY(document.contains(QStringLiteral("copyWithFallback")));
    QVERIFY(document.contains(
        QStringLiteral("nebulaReplaceMarkdownContent")));

    const QString fast =
        PreviewDocumentBuilder::fastWebDocument(QString());
    QVERIFY(fast.contains(
        QStringLiteral("nebulaAppendMarkdownContent")));
}

void MarkdownEditorComponentsTest::highlightsRichMarkdownSyntax()
{
    QTextDocument document;
    QFont editorFont(QStringLiteral("Consolas"));
    editorFont.setPointSize(10);
    document.setDefaultFont(editorFont);
    MarkdownHighlighter highlighter(&document);
    document.setPlainText(QStringLiteral(
        "# Heading\n"
        "**bold** `code` [link](https://example.com)\n"
        "- [x] done\n"
        "> quoted\n"
        "| Name | Value |\n"
        "| --- | :---: |\n"
        "| A | 1 |\n"));
    highlighter.rehighlight();

    const QTextCharFormat heading = formatAt(&document, 0, 2);
    QVERIFY(heading.fontWeight() >= QFont::DemiBold);
    QVERIFY(heading.fontPointSize() > editorFont.pointSizeF());
    QVERIFY(heading.background().color().alpha() > 0);

    const QString inlineLine = document.findBlockByNumber(1).text();
    const int boldOffset = inlineLine.indexOf(QStringLiteral("bold"));
    QCOMPARE(formatAt(&document, 1, boldOffset).fontWeight(), QFont::Bold);
    const int codeOffset = inlineLine.indexOf(QStringLiteral("code"));
    const QTextCharFormat inlineCode =
        formatAt(&document, 1, codeOffset);
    QVERIFY(inlineCode.fontFixedPitch());
    QVERIFY(inlineCode.background().color().alpha() > 0);
    const int linkOffset = inlineLine.indexOf(QStringLiteral("https:"));
    QVERIFY(formatAt(&document, 1, linkOffset).fontFixedPitch());

    const QTextCharFormat task = formatAt(&document, 2, 2);
    QVERIFY(task.fontWeight() >= QFont::DemiBold);
    QVERIFY(task.background().color().alpha() > 0);
    QVERIFY(formatAt(&document, 3, 0).background().color().alpha() > 0);

    const QTextCharFormat tableHeader = formatAt(&document, 4, 2);
    QVERIFY(tableHeader.fontWeight() >= QFont::DemiBold);
    QVERIFY(tableHeader.background().color().alpha() > 0);
    QVERIFY(formatAt(&document, 5, 2).fontFixedPitch());
    QVERIFY(formatAt(&document, 6, 2).background().color().alpha() > 0);
}

void MarkdownEditorComponentsTest::keepsCodeFencesSemantic()
{
    QTextDocument document;
    MarkdownHighlighter highlighter(&document);
    document.setPlainText(QStringLiteral(
        "```cpp\n"
        "#include <QString>\n"
        "int value = 42; // note\n"
        "# not a Markdown heading\n"
        "```\n"));
    highlighter.rehighlight();

    const QTextCharFormat include =
        formatAt(&document, 1, 0);
    QVERIFY(include.fontFixedPitch());
    QVERIFY(include.background().color().alpha() > 0);
    QVERIFY(include.fontWeight() >= QFont::DemiBold);

    const QString code = document.findBlockByNumber(2).text();
    const int numberOffset = code.indexOf(QStringLiteral("42"));
    QVERIFY(formatAt(&document, 2, numberOffset)
        .background().color().alpha() > 0);
    const int commentOffset = code.indexOf(QStringLiteral("//"));
    QVERIFY(formatAt(&document, 2, commentOffset).fontItalic());

    const QTextCharFormat commentLine =
        formatAt(&document, 3, 2);
    QVERIFY(commentLine.fontFixedPitch());
    QVERIFY(commentLine.fontPointSize() <= 0
            || commentLine.fontPointSize() <= 10.0);
    QVERIFY(!document.findBlockByNumber(3)
        .blockFormat().headingLevel());
}

void MarkdownEditorComponentsTest::recognizesDocumentTypes()
{
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("note.md")),
        DocumentWorkspace::Type::Markdown);
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("page.html")),
        DocumentWorkspace::Type::Html);
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("readme.txt")),
        DocumentWorkspace::Type::Text);
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("manual.PDF")),
        DocumentWorkspace::Type::Pdf);
    QCOMPARE(
        DocumentTypes::fromId(QStringLiteral("pdf")),
        DocumentWorkspace::Type::Pdf);
    QVERIFY(!DocumentTypes::isEditable(
        DocumentWorkspace::Type::Pdf));
    QVERIFY(DocumentTypes::isPdf(
        DocumentWorkspace::Type::Pdf));
    QCOMPARE(
        DocumentTypes::extension(DocumentWorkspace::Type::Pdf),
        QStringLiteral(".pdf"));
    QVERIFY(DocumentTypes::defaultContent(
        DocumentWorkspace::Type::Pdf, QStringLiteral("Preview"))
                .isEmpty());
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("photo.JPEG")),
        DocumentWorkspace::Type::Image);
    QCOMPARE(
        DocumentTypes::fromId(QStringLiteral("image")),
        DocumentWorkspace::Type::Image);
    QVERIFY(DocumentTypes::isImage(
        DocumentWorkspace::Type::Image));
    QVERIFY(DocumentTypes::isReadOnlyFile(
        DocumentWorkspace::Type::Image));
    QVERIFY(DocumentTypes::isSupportedExtension(
        QStringLiteral("animated.gif")));
    QVERIFY(DocumentTypes::isSupportedExtension(
        QStringLiteral("vector.svg")));
    QVERIFY(!DocumentTypes::isEditable(
        DocumentWorkspace::Type::Image));
    QVERIFY(DocumentTypes::fileFilter().contains(
        QStringLiteral("*.webp")));
    QVERIFY(DocumentTypes::fileFilter().contains(
        QStringLiteral("*.svg")));
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("clip.MP4")),
        DocumentWorkspace::Type::Video);
    QCOMPARE(
        DocumentTypes::fromId(QStringLiteral("video")),
        DocumentWorkspace::Type::Video);
    QVERIFY(DocumentTypes::isVideo(
        DocumentWorkspace::Type::Video));
    QVERIFY(DocumentTypes::isReadOnlyFile(
        DocumentWorkspace::Type::Video));
    QVERIFY(!DocumentTypes::isEditable(
        DocumentWorkspace::Type::Video));
    QVERIFY(DocumentTypes::isSupportedExtension(
        QStringLiteral("clip.webm")));
    QVERIFY(DocumentTypes::fileFilter().contains(
        QStringLiteral("*.mp4")));
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("settings.json")),
        DocumentWorkspace::Type::Json);
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("layout.xml")),
        DocumentWorkspace::Type::Xml);
    QVERIFY(DocumentTypes::isStructuredSource(
        DocumentWorkspace::Type::Json));
    QVERIFY(DocumentTypes::isStructuredSource(
        DocumentWorkspace::Type::Xml));
    QVERIFY(DocumentTypes::isEditable(
        DocumentWorkspace::Type::Json));
    QVERIFY(DocumentTypes::isEditable(
        DocumentWorkspace::Type::Xml));
    QVERIFY(DocumentTypes::isSupportedExtension(
        QStringLiteral("data.json")));
    QVERIFY(DocumentTypes::isSupportedExtension(
        QStringLiteral("data.xml")));
    QVERIFY(DocumentTypes::fileFilter().contains(
        QStringLiteral("*.json")));
    QVERIFY(DocumentTypes::fileFilter().contains(
        QStringLiteral("*.xml")));
    QCOMPARE(
        DocumentTypes::normalizedFileName(
            QStringLiteral("page.md"), DocumentWorkspace::Type::Html),
        QStringLiteral("page.html"));
    QCOMPARE(
        DocumentTypes::normalizedFileName(
            QStringLiteral("notes"), DocumentWorkspace::Type::Text),
        QStringLiteral("notes.txt"));
    const QString html = DocumentTypes::defaultContent(
        DocumentWorkspace::Type::Html, QStringLiteral("Demo"));
    QVERIFY(html.startsWith(QStringLiteral("<!doctype html>")));
    QVERIFY(html.contains(QStringLiteral("<h1>Demo</h1>")));
}

void MarkdownEditorComponentsTest::newNoteDialogOffersDocumentTypes()
{
    NewNoteDialog dialog(QStringLiteral("新笔记"));
    auto* nameEdit =
        dialog.findChild<QLineEdit*>(QStringLiteral("NewNoteName"));
    auto* typeCombo =
        dialog.findChild<QComboBox*>(QStringLiteral("NewNoteType"));
    QVERIFY(nameEdit);
    QVERIFY(typeCombo);
    QCOMPARE(typeCombo->count(), 5);
    QCOMPARE(dialog.noteType(), DocumentWorkspace::Type::Markdown);
    typeCombo->setCurrentIndex(1);
    QCOMPARE(dialog.noteType(), DocumentWorkspace::Type::Html);
    QCOMPARE(dialog.noteName(), QStringLiteral("新笔记.html"));
    typeCombo->setCurrentIndex(2);
    QCOMPARE(dialog.noteType(), DocumentWorkspace::Type::Text);
    QCOMPARE(dialog.noteName(), QStringLiteral("新笔记.txt"));
    typeCombo->setCurrentIndex(3);
    QCOMPARE(dialog.noteType(), DocumentWorkspace::Type::Json);
    QCOMPARE(dialog.noteName(), QStringLiteral("新笔记.json"));
    typeCombo->setCurrentIndex(4);
    QCOMPARE(dialog.noteType(), DocumentWorkspace::Type::Xml);
    QCOMPARE(dialog.noteName(), QStringLiteral("新笔记.xml"));
}

void MarkdownEditorComponentsTest::highlightsHtmlSource()
{
    QTextDocument document;
    HtmlHighlighter highlighter(&document);
    document.setPlainText(QStringLiteral(
        "<!doctype html>\n"
        "<style>\n"
        "  color: red;\n"
        "</style>\n"
        "<h1 class=\"title\">Hello</h1>\n"));
    highlighter.rehighlight();

    QVERIFY(formatAt(&document, 0, 2).fontFixedPitch());
    QVERIFY(formatAt(&document, 2, 2).fontWeight()
            >= QFont::DemiBold);
    const QTextCharFormat tag = formatAt(&document, 4, 1);
    QVERIFY(tag.fontFixedPitch());
    QVERIFY(tag.fontWeight() >= QFont::DemiBold);
    QVERIFY(tag.foreground().color().isValid());
}

void MarkdownEditorComponentsTest::highlightsStructuredSource()
{
    QTextDocument jsonDocument;
    StructuredDataHighlighter jsonHighlighter(
        StructuredDataHighlighter::Mode::Json, &jsonDocument);
    jsonDocument.setPlainText(QStringLiteral(
        "{\n"
        "  \"name\": \"Nebula\",\n"
        "  \"count\": 42,\n"
        "  \"active\": true\n"
        "}\n"));
    jsonHighlighter.rehighlight();
    QVERIFY(formatAt(&jsonDocument, 1, 3).fontWeight()
            >= QFont::DemiBold);
    const QString countLine =
        jsonDocument.findBlockByNumber(2).text();
    const int numberOffset = countLine.indexOf(QStringLiteral("42"));
    QVERIFY(formatAt(&jsonDocument, 2, numberOffset)
        .foreground().color().isValid());

    QTextDocument xmlDocument;
    StructuredDataHighlighter xmlHighlighter(
        StructuredDataHighlighter::Mode::Xml, &xmlDocument);
    xmlDocument.setPlainText(QStringLiteral(
        "<root id=\"1\">\n"
        "  <item>value</item><!-- note -->\n"
        "</root>\n"));
    xmlHighlighter.rehighlight();
    QVERIFY(formatAt(&xmlDocument, 0, 1).fontWeight()
            >= QFont::DemiBold);
    QVERIFY(formatAt(&xmlDocument, 1, 25).fontItalic());
}

void MarkdownEditorComponentsTest::formatsStructuredSource()
{
    const StructuredSourceAnalysis json =
        StructuredSourceFormatter::analyze(
            DocumentWorkspace::Type::Json,
            QStringLiteral("{\"name\":\"Nebula\",\"items\":[1,2]}"));
    QVERIFY(json.valid);
    QVERIFY(json.preview.contains(
        QStringLiteral("\"name\": \"Nebula\"")));
    QVERIFY(json.preview.contains(QStringLiteral("\n")));
    QVERIFY(json.diagnostic.contains(QStringLiteral("有效")));
    const StructuredSourceAnalysis defaultJson =
        StructuredSourceFormatter::analyze(
            DocumentWorkspace::Type::Json,
            DocumentTypes::defaultContent(
                DocumentWorkspace::Type::Json,
                QStringLiteral("Demo")));
    QVERIFY(defaultJson.valid);

    const StructuredSourceAnalysis badJson =
        StructuredSourceFormatter::analyze(
            DocumentWorkspace::Type::Json,
            QStringLiteral("{\"name\":}"));
    QVERIFY(!badJson.valid);
    QVERIFY(badJson.diagnostic.contains(
        QStringLiteral("第 1 行")));

    const StructuredSourceAnalysis xml =
        StructuredSourceFormatter::analyze(
            DocumentWorkspace::Type::Xml,
            QStringLiteral("<root><item>value</item></root>"));
    QVERIFY(xml.valid);
    QVERIFY(xml.preview.contains(
        QStringLiteral("\n  <item>value</item>")));
    const StructuredSourceAnalysis defaultXml =
        StructuredSourceFormatter::analyze(
            DocumentWorkspace::Type::Xml,
            DocumentTypes::defaultContent(
                DocumentWorkspace::Type::Xml,
                QStringLiteral("Demo")));
    QVERIFY(defaultXml.valid);

    const StructuredSourceAnalysis badXml =
        StructuredSourceFormatter::analyze(
            DocumentWorkspace::Type::Xml,
            QStringLiteral("<root><item></root>"));
    QVERIFY(!badXml.valid);
    QVERIFY(badXml.diagnostic.contains(QStringLiteral("XML")));
}

void MarkdownEditorComponentsTest::foldsCodeBlocks()
{
    const QString appData =
        QStandardPaths::writableLocation(
            QStandardPaths::AppLocalDataLocation);
    QVERIFY(QDir().mkpath(
        appData + QStringLiteral("/QtWebEngine/Default")));

    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.show();
    QWebEngineView view(&parent);
    auto* page = new SafeMarkdownWebPage(&view);
    page->setNavigationMode(
        PreviewNavigationMode::HtmlDocument);
    view.setPage(page);
    view.settings()->setAttribute(
        QWebEngineSettings::JavascriptEnabled, true);
    view.resize(720, 520);
    view.show();

    QSignalSpy loaded(page, &QWebEnginePage::loadFinished);
    view.setHtml(
        PreviewDocumentBuilder::webDocument(QStringLiteral(
            "<pre><code class=\"language-json\">"
            "{\n"
            "  \"outer\": {\n"
            "    \"name\": \"Nebula\",\n"
            "    \"enabled\": true\n"
            "  },\n"
            "  \"items\": [1, 2]\n"
            "}"
            "</code></pre>")),
        QUrl(QStringLiteral("qrc:/markdown-editor/")));
    QTRY_VERIFY_WITH_TIMEOUT(loaded.count() > 0, 5000);
    QVERIFY(loaded.takeLast().at(0).toBool());
    QTest::qWait(250);

    bool inspected = false;
    QVariantMap result;
    page->runJavaScript(
        QStringLiteral(
            "(function(){"
            "var shell=document.querySelector('.code-shell');"
            "var code=document.querySelector('pre code');"
            "var fold=document.querySelector('.code-fold');"
            "var lineFold=document.querySelector('.code-line-fold');"
            "var attr=document.createElement('span');"
            "attr.className='hljs-attr';code.appendChild(attr);"
            "var stringValue=document.createElement('span');"
            "stringValue.className='hljs-string';code.appendChild(stringValue);"
            "var before={attr:getComputedStyle(attr).color,"
            "string:getComputedStyle(stringValue).color};"
            "var lineTexts=Array.from("
            "document.querySelectorAll('.code-line-text'));"
            "var sampleText=lineTexts[1]?lineTexts[1].textContent:'';"
            "var sampleStyle=lineTexts[1]"
            "?getComputedStyle(lineTexts[1]):null;"
            "var sampleWidth=lineTexts[1]"
            "?lineTexts[1].getBoundingClientRect().width:0;"
            "if(lineFold)lineFold.click();"
            "var hidden=document.querySelectorAll("
            "'.code-line.is-fold-hidden').length;"
            "var summary=document.querySelector('.code-fold-summary');"
            "var languageElement=document.querySelector('.code-language');"
            "if(fold)fold.click();"
            "return {hasShell:!!shell,hasFold:!!fold,"
            "hasLineFold:!!lineFold,"
            "collapsed:!!shell&&shell.classList.contains('is-collapsed'),"
            "expanded:fold?fold.getAttribute('aria-expanded'):'',"
            "language:languageElement?languageElement.textContent:'',"
            "lineFolded:hidden>0,lineSummary:summary.textContent,"
            "sampleText:sampleText,"
            "sampleDisplay:sampleStyle?sampleStyle.display:'',"
            "sampleVisibility:sampleStyle?sampleStyle.visibility:'',"
            "sampleWidth:sampleWidth,"
            "separateFold:lineFold.parentElement.classList.contains("
            "'code-line-fold-slot'),"
            "copyClean:!!code&&(code._nebulaSource||'').indexOf('⌄')<0,"
            "attr:before.attr,string:before.string};"
            "})();"),
        [&inspected, &result](const QVariant& value) {
            result = value.toMap();
            inspected = !result.isEmpty();
        });
    QTRY_VERIFY_WITH_TIMEOUT(inspected, 3000);
    QCOMPARE(result.value(QStringLiteral("hasShell")).toBool(), true);
    QCOMPARE(result.value(QStringLiteral("hasFold")).toBool(), true);
    QCOMPARE(result.value(QStringLiteral("hasLineFold")).toBool(), true);
    QVERIFY(result.value(QStringLiteral("sampleText")).toString()
        .contains(QStringLiteral("outer")));
    QVERIFY(result.value(QStringLiteral("sampleWidth")).toDouble()
        > 1);
    QCOMPARE(result.value(QStringLiteral("collapsed")).toBool(), true);
    QCOMPARE(
        result.value(QStringLiteral("expanded")).toString(),
        QStringLiteral("false"));
    QVERIFY(result.value(QStringLiteral("language")).toString()
        .contains(QStringLiteral("已折叠")));
    QCOMPARE(
        result.value(QStringLiteral("lineFolded")).toBool(), true);
    QVERIFY(result.value(QStringLiteral("lineSummary")).toString()
        .contains(QStringLiteral("行")));
    QCOMPARE(
        result.value(QStringLiteral("separateFold")).toBool(), true);
    QCOMPARE(
        result.value(QStringLiteral("copyClean")).toBool(), true);
    QCOMPARE(
        result.value(QStringLiteral("attr")).toString(),
        QStringLiteral("rgb(180, 126, 229)"));
    QCOMPARE(
        result.value(QStringLiteral("string")).toString(),
        QStringLiteral("rgb(209, 154, 102)"));
}

void MarkdownEditorComponentsTest::loadsCodeMirrorLiveEditor()
{
    const QString appData =
        QStandardPaths::writableLocation(
            QStandardPaths::AppLocalDataLocation);
    QVERIFY(QDir().mkpath(
        appData + QStringLiteral("/QtWebEngine/Default")));

    QWidget parent;
    parent.resize(900, 700);
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.show();
    WebEngineMarkdownEditor editor(&parent);
    editor.widget()->setGeometry(parent.rect());
    editor.widget()->show();
    QSignalSpy ready(
        &editor, &WebEngineMarkdownEditor::ready);
    QSignalSpy changed(
        &editor, &WebEngineMarkdownEditor::textChanged);
    editor.setDocument(
        QStringLiteral("tab-a"),
        QStringLiteral("# Live\n\n**bold** and *italic*"),
        QUrl::fromLocalFile(QDir::tempPath()),
        QJsonObject());
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 5000);
    QTest::qWait(250);

    auto readEditorContent = [&editor]() -> QString {
        QString result;
        bool finished = false;
        editor.view()->page()->runJavaScript(
            QStringLiteral(
                "window.NebulaCodeMirror"
                " ? window.NebulaCodeMirror.getContent() : ''"),
            [&result, &finished](const QVariant& value) {
                result = value.toString();
                finished = true;
            });
        QElapsedTimer timer;
        timer.start();
        while (!finished && timer.elapsed() < 3000) {
            QTest::qWait(20);
        }
        return result;
    };

    const QString initialContent = readEditorContent();
    QVERIFY(!initialContent.isEmpty());
    QCOMPARE(
        initialContent,
        QStringLiteral("# Live\n\n**bold** and *italic*"));

    editor.view()->page()->runJavaScript(QStringLiteral(
        "document.querySelector("
        "'[data-live-command=\"bold\"]').click();"));
    QTRY_VERIFY_WITH_TIMEOUT(changed.count() > 0, 3000);
    const QList<QVariant> changeEvent = changed.takeFirst();
    QCOMPARE(
        changeEvent.at(0).toString(),
        QStringLiteral("tab-a"));
    QVERIFY(changeEvent.at(1).toString()
        .contains(QStringLiteral("**粗体**")));
    const QString firstContent = readEditorContent();
    QVERIFY(firstContent.contains(QStringLiteral("**粗体**")));

    editor.setDocument(
        QStringLiteral("tab-b"),
        QStringLiteral("## Second tab"),
        QUrl::fromLocalFile(QDir::tempPath()),
        QJsonObject());
    QTRY_COMPARE_WITH_TIMEOUT(
        readEditorContent(),
        QStringLiteral("## Second tab"),
        3000);
    editor.setDocument(
        QStringLiteral("tab-a"),
        firstContent,
        QUrl::fromLocalFile(QDir::tempPath()),
        QJsonObject());
    QTRY_COMPARE_WITH_TIMEOUT(
        readEditorContent(), firstContent, 3000);

    const QString widgetContent = QStringLiteral(
        "# Widgets\n\n"
        "| A | B |\n"
        "| --- | --- |\n"
        "| 1 | 2 |\n\n"
        "$$\n"
        "x^2\n"
        "$$\n\n"
        "```mermaid\n"
        "flowchart LR\n"
        "    A --> B\n"
        "```\n");
    editor.setDocument(
        QStringLiteral("widgets"),
        widgetContent,
        QUrl::fromLocalFile(QDir::tempPath()),
        QJsonObject());
    QTRY_COMPARE_WITH_TIMEOUT(
        readEditorContent(), widgetContent, 3000);

    bool widgetsInspected = false;
    QVariantMap widgetCounts;
    editor.view()->page()->runJavaScript(
        QStringLiteral(
            "(function(){"
            "return {"
            "tables:document.querySelectorAll('.cm-lp-table-widget').length,"
            "math:document.querySelectorAll('.cm-lp-math-widget').length,"
            "mermaid:document.querySelectorAll('.cm-lp-mermaid-widget').length"
            "};})();"),
        [&widgetsInspected, &widgetCounts](const QVariant& value) {
            widgetCounts = value.toMap();
            widgetsInspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(widgetsInspected, 3000);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("tables")).toInt(), 1);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("math")).toInt(), 1);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("mermaid")).toInt(), 1);

    const QString pointerContent =
        QStringLiteral("line one\nline two\nline three");
    editor.setDocument(
        QStringLiteral("pointer"),
        pointerContent,
        QUrl::fromLocalFile(QDir::tempPath()),
        QJsonObject());
    QTRY_COMPARE_WITH_TIMEOUT(
        readEditorContent(), pointerContent, 3000);
    QTest::qWait(100);

    bool linesMeasured = false;
    QVariantList lineRects;
    editor.view()->page()->runJavaScript(
        QStringLiteral(
            "(function(){"
            "return Array.from(document.querySelectorAll('.cm-line'))"
            ".slice(0,3).map(function(line){"
            "var rect=line.getBoundingClientRect();"
            "return {left:rect.left,top:rect.top,"
            "width:rect.width,height:rect.height};"
            "});})();"),
        [&linesMeasured, &lineRects](const QVariant& value) {
            lineRects = value.toList();
            linesMeasured = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(linesMeasured, 3000);
    QCOMPARE(lineRects.size(), 3);

    bool pointerMapped = false;
    int mappedLine = 0;
    editor.view()->page()->runJavaScript(
        QStringLiteral(
            "(function(){"
            "var lines=document.querySelectorAll('.cm-line');"
            "var rect=lines[1].getBoundingClientRect();"
            "var x=rect.left+rect.width/2;"
            "var y=rect.top+rect.height/2;"
            "var content=document.querySelector('.cm-content');"
            "var view=content.cmTile.view;"
            "var position=view.posAtCoords({x:x,y:y},true);"
            "return view.state.doc.lineAt(position).number;"
            "})();"),
        [&pointerMapped, &mappedLine](const QVariant& value) {
            mappedLine = value.toInt();
            pointerMapped = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(pointerMapped, 3000);
    QCOMPARE(mappedLine, 2);
}

void MarkdownEditorComponentsTest::previewsInteractiveHtmlAndNavigates()
{
    const QString appData =
        QStandardPaths::writableLocation(
            QStandardPaths::AppLocalDataLocation);
    QVERIFY(QDir().mkpath(
        appData + QStringLiteral("/QtWebEngine/Default")));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString firstPage =
        directory.filePath(QStringLiteral("html-interactive.html"));
    const QString secondPage =
        directory.filePath(
            QStringLiteral("html-interactive-second.html"));
    QVERIFY(QFile::copy(
        QStringLiteral(TEST_SOURCE_DIR)
            + QStringLiteral("/tests/data/html-interactive.html"),
        firstPage));
    QVERIFY(QFile::copy(
        QStringLiteral(TEST_SOURCE_DIR)
            + QStringLiteral(
                "/tests/data/html-interactive-second.html"),
        secondPage));

    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    connect(&server, &QTcpServer::newConnection, &server,
            [&server, this] {
        QTcpSocket* socket = server.nextPendingConnection();
        connect(socket, &QTcpSocket::readyRead, socket, [socket] {
            socket->readAll();
            const QByteArray body =
                QByteArrayLiteral(
                    "<!doctype html><title>Web page</title>"
                    "<h1 id='remote'>Remote page loaded</h1>");
            QByteArray response =
                QByteArrayLiteral(
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Type: text/html; charset=utf-8\r\n"
                    "Connection: close\r\nContent-Length: ")
                + QByteArray::number(body.size())
                + QByteArrayLiteral("\r\n\r\n") + body;
            socket->write(response);
            socket->disconnectFromHost();
        });
    });

    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.show();
    QWebEngineView view(&parent);
    auto* page = new SafeMarkdownWebPage(&view);
    page->setNavigationMode(
        PreviewNavigationMode::HtmlDocument);
    page->setAllowedRoot(QUrl::fromLocalFile(
        directory.path() + QLatin1Char('/')));
    view.setPage(page);
    view.settings()->setAttribute(
        QWebEngineSettings::JavascriptEnabled, true);
    view.resize(720, 520);
    view.show();

    QSignalSpy loaded(page, &QWebEnginePage::loadFinished);
    view.setUrl(QUrl::fromLocalFile(firstPage));
    QTRY_VERIFY_WITH_TIMEOUT(loaded.count() > 0, 5000);
    QVERIFY(loaded.takeLast().at(0).toBool());

    bool clicked = false;
    QString count;
    page->runJavaScript(
        QStringLiteral(
            "document.getElementById('increment').click();"
            "document.getElementById('count').textContent;"),
        [&clicked, &count](const QVariant& value) {
            count = value.toString();
            clicked = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(clicked, 3000);
    QCOMPARE(count, QStringLiteral("1"));

    page->runJavaScript(QStringLiteral(
        "document.getElementById('next-page').click();"));
    QTRY_COMPARE_WITH_TIMEOUT(
        QFileInfo(view.url().toLocalFile()).canonicalFilePath(),
        QFileInfo(secondPage).canonicalFilePath(),
        5000);

    const int loadsBeforeWeb =
        loaded.count();
    view.setUrl(QUrl(QStringLiteral(
        "http://127.0.0.1:%1/").arg(server.serverPort())));
    QTRY_VERIFY_WITH_TIMEOUT(
        loaded.count() > loadsBeforeWeb, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(
        view.url().host(), QStringLiteral("127.0.0.1"), 5000);
}

void MarkdownEditorComponentsTest::displaysPdfInWebEngine()
{
    const QString appData =
        QStandardPaths::writableLocation(
            QStandardPaths::AppLocalDataLocation);
    QVERIFY(QDir().mkpath(
        appData + QStringLiteral("/QtWebEngine/Default")));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString pdfPath =
        directory.filePath(QStringLiteral("preview.pdf"));
    const QByteArray pdfData = minimalPdfDocument();
    QFile pdf(pdfPath);
    QVERIFY(pdf.open(QIODevice::WriteOnly));
    QCOMPARE(pdf.write(pdfData), qint64(pdfData.size()));
    pdf.close();
    QVERIFY(DocumentTypes::isSupportedPath(pdfPath));

    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.show();
    QWebEngineView view(&parent);
    auto* page = new SafeMarkdownWebPage(&view);
    page->setNavigationMode(
        PreviewNavigationMode::PdfDocument);
    page->setAllowedRoot(QUrl::fromLocalFile(directory.path()));
    view.setPage(page);
    view.settings()->setAttribute(
        QWebEngineSettings::JavascriptEnabled, true);
    view.settings()->setAttribute(
        QWebEngineSettings::PdfViewerEnabled, true);
    view.settings()->setAttribute(
        QWebEngineSettings::PluginsEnabled, true);
    view.resize(720, 520);
    view.show();

    QVERIFY(view.settings()->testAttribute(
        QWebEngineSettings::PdfViewerEnabled));
    QSignalSpy loaded(page, &QWebEnginePage::loadFinished);
    view.setUrl(QUrl::fromLocalFile(pdfPath));
    QTRY_VERIFY_WITH_TIMEOUT(
        view.url().scheme() == QStringLiteral("chrome-extension"),
        5000);
    QVERIFY(!loaded.isEmpty());
    QVERIFY(view.url().path().endsWith(
        QStringLiteral("/index.html")));
}

void MarkdownEditorComponentsTest::loadsImageViewer()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath =
        directory.filePath(QStringLiteral("preview.png"));
    QImage image(160, 96, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(QStringLiteral("#84B4FF")));
    QVERIFY(image.save(imagePath, "PNG"));

    QQuickWidget viewer;
    viewer.setAttribute(Qt::WA_DontShowOnScreen, true);
    viewer.setResizeMode(QQuickWidget::SizeRootObjectToView);
    viewer.resize(720, 480);
    viewer.setSource(QUrl(
        QStringLiteral(
            "qrc:/markdown-editor/qml/ImageViewer.qml")));
    viewer.show();
    QTRY_COMPARE_WITH_TIMEOUT(
        viewer.status(), QQuickWidget::Ready, 3000);

    QObject* root = viewer.rootObject();
    QVERIFY(root);
    root->setProperty("fileName", QStringLiteral("preview.png"));
    root->setProperty(
        "imageSource", QUrl::fromLocalFile(imagePath));
    auto* content = root->findChild<QQuickItem*>(
        QStringLiteral("imageContent"));
    QVERIFY(content);
    QTRY_VERIFY_WITH_TIMEOUT(content->width() > 1, 3000);

    QVERIFY(QMetaObject::invokeMethod(
        root, "showActualSize"));
    QTRY_COMPARE_WITH_TIMEOUT(
        qRound(content->width()), image.width(), 3000);
}

void MarkdownEditorComponentsTest::loadsVideoViewer()
{
    QQuickView viewer;
    viewer.setResizeMode(QQuickView::SizeRootObjectToView);
    viewer.resize(720, 480);
    viewer.setSource(QUrl(
        QStringLiteral(
            "qrc:/markdown-editor/qml/VideoViewer.qml")));
    viewer.show();
    QVERIFY(QTest::qWaitForWindowExposed(&viewer));
    QTRY_COMPARE_WITH_TIMEOUT(
        viewer.status(), QQuickView::Ready, 3000);

    QObject* root = viewer.rootObject();
    QVERIFY(root);
    QVERIFY(root->findChild<QObject*>(
        QStringLiteral("videoPlayer")));
    QVERIFY(root->findChild<QQuickItem*>(
        QStringLiteral("videoOutput")));
    QCOMPARE(root->property("active").toBool(), true);
    QVERIFY(QMetaObject::invokeMethod(root, "deactivate"));
    QCOMPARE(root->property("active").toBool(), false);
    QCOMPARE(root->property("fullscreen").toBool(), false);
}

void MarkdownEditorComponentsTest::playsVideoWhenProvided()
{
    const QString videoPath =
        qEnvironmentVariable("NEBULA_TEST_VIDEO_FILE");
    if (videoPath.isEmpty() || !QFileInfo::exists(videoPath)) {
        QSKIP("NEBULA_TEST_VIDEO_FILE is not configured");
    }

    QQuickView viewer;
    viewer.setResizeMode(QQuickView::SizeRootObjectToView);
    viewer.resize(720, 480);
    viewer.setSource(QUrl(
        QStringLiteral(
            "qrc:/markdown-editor/qml/VideoViewer.qml")));
    viewer.show();
    QVERIFY(QTest::qWaitForWindowExposed(&viewer));
    QTRY_COMPARE_WITH_TIMEOUT(
        viewer.status(), QQuickView::Ready, 3000);

    QObject* root = viewer.rootObject();
    QVERIFY(root);
    auto* player = root->findChild<QObject*>(
        QStringLiteral("videoPlayer"));
    QVERIFY(player);
    root->setProperty(
        "videoSource", QUrl::fromLocalFile(videoPath));
    QTRY_VERIFY_WITH_TIMEOUT(
        player->property("duration").toLongLong() > 0, 5000);
    QCOMPARE(player->property("error").toInt(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(
        player->property("status").toInt() == 6, 8000);

    QVERIFY(QMetaObject::invokeMethod(
        root, "togglePlayback"));
    QTRY_COMPARE_WITH_TIMEOUT(
        player->property("playbackState").toInt(), 1, 3000);
    QTRY_VERIFY_WITH_TIMEOUT(
        player->property("position").toLongLong() > 0, 4000);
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

void MarkdownEditorComponentsTest::roundTripsDocumentSession()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path =
        directory.filePath(QStringLiteral("state/open-tabs.json"));
    DocumentSessionData session;
    session.activeTab = 1;
    session.layoutMode = 0;
    session.themeId = QStringLiteral("nebula-dark");
    session.windowState = QByteArrayLiteral("state");
    session.windowGeometry = QByteArrayLiteral("geometry");

    DocumentSessionTab markdown;
    markdown.type = QStringLiteral("markdown");
    markdown.title = QStringLiteral("Scratch.md");
    markdown.content = QStringLiteral("# Scratch");
    markdown.savedContent = QStringLiteral("# Old");
    markdown.cursor = 4;
    markdown.scroll = 12;
    markdown.dirty = true;
    session.tabs.append(markdown);

    DocumentSessionTab ai;
    ai.type = QStringLiteral("ai");
    ai.conversationId = QStringLiteral("conversation");
    ai.title = QStringLiteral("NEBULA");
    session.tabs.append(ai);

    DocumentSessionStore store(path);
    QString error;
    QVERIFY2(store.save(session, &error), qPrintable(error));
    DocumentSessionData restored;
    QVERIFY2(store.load(&restored, &error), qPrintable(error));

    QCOMPARE(restored.activeTab, 1);
    QCOMPARE(restored.layoutMode, 0);
    QCOMPARE(restored.themeId, QStringLiteral("nebula-dark"));
    QCOMPARE(restored.windowState, QByteArrayLiteral("state"));
    QCOMPARE(restored.windowGeometry, QByteArrayLiteral("geometry"));
    QCOMPARE(restored.tabs.size(), 2);
    QCOMPARE(restored.tabs.at(0).content,
             QStringLiteral("# Scratch"));
    QCOMPARE(restored.tabs.at(0).savedContent,
             QStringLiteral("# Old"));
    QCOMPARE(restored.tabs.at(0).cursor, 4);
    QVERIFY(restored.tabs.at(0).dirty);
    QCOMPARE(restored.tabs.at(1).conversationId,
             QStringLiteral("conversation"));
}

void MarkdownEditorComponentsTest::managesConversationSelection()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path =
        directory.filePath(QStringLiteral("ai/conversations.json"));
    Conversation first =
        Conversation::create(
            QStringLiteral("deepseek"),
            QStringLiteral("deepseek-chat"));
    ChatMessage firstMessage;
    firstMessage.role = ChatRole::User;
    firstMessage.content = QStringLiteral("First");
    first.messages.append(firstMessage);
    first.updateTitleFromFirstMessage();
    first.touch();

    Conversation second =
        Conversation::create(
            QStringLiteral("deepseek"),
            QStringLiteral("deepseek-chat"));
    ChatMessage secondMessage;
    secondMessage.role = ChatRole::User;
    secondMessage.content = QStringLiteral("Second");
    second.messages.append(secondMessage);
    second.updateTitleFromFirstMessage();
    second.touch();

    ConversationStore store(path);
    QString error;
    QVERIFY2(store.save({first, second}, &error),
             qPrintable(error));

    ConversationController controller(QString(), path);
    AppConfig config;
    config.provider = QStringLiteral("deepseek");
    config.model = QStringLiteral("deepseek-chat");
    controller.setConfig(config);
    QVERIFY2(controller.load(&error), qPrintable(error));
    QCOMPARE(controller.conversations().size(), 2);
    QVERIFY(controller.findById(first.id));
    QVERIFY(controller.selectConversation(second.id));
    QCOMPARE(controller.current()->id, second.id);
    QVERIFY(controller.removeConversation(0));
    QCOMPARE(controller.conversations().size(), 1);
    QCOMPARE(controller.current()->id, second.id);
}

void MarkdownEditorComponentsTest::buildsConversationPanel()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ConversationController controller(
        QString(),
        directory.filePath(
            QStringLiteral("ai/conversations.json")));
    AppConfig config;
    config.provider = QStringLiteral("deepseek");
    config.model = QStringLiteral("deepseek-chat");
    controller.setConfig(config);
    QString error;
    QVERIFY2(controller.load(&error), qPrintable(error));

    ConversationPanel panel(&controller);
    QVERIFY(panel.historyWidget());
    QVERIFY(panel.composerWidget());
    QVERIFY(panel.inputText().isEmpty());
    panel.clearInput();
    panel.applyTheme();
}

void MarkdownEditorComponentsTest::resolvesSharedConversationPathOverride()
{
    const QByteArray previous =
        qgetenv("NEBULA_MARKDOWN_AI_CONVERSATIONS_FILE");
    qputenv(
        "NEBULA_MARKDOWN_AI_CONVERSATIONS_FILE",
        "C:/temp/nebula-conversations.json");
    QCOMPARE(
        SharedAiConfig::conversationPath(),
        QStringLiteral("C:/temp/nebula-conversations.json"));
    if (previous.isNull()) {
        qunsetenv("NEBULA_MARKDOWN_AI_CONVERSATIONS_FILE");
    } else {
        qputenv(
            "NEBULA_MARKDOWN_AI_CONVERSATIONS_FILE", previous);
    }
}

void MarkdownEditorComponentsTest::selectsNotebookDirectory()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.filePath(QStringLiteral("notes"));
    QVERIFY(QDir().mkpath(root));
    NotebookInfo notebook;
    notebook.id = QStringLiteral("notebook");
    notebook.name = QStringLiteral("Notes");
    notebook.rootPath = root;

    NotebookPanel panel;
    panel.refresh({notebook});
    panel.selectPath(root);
    QCOMPARE(
        QDir(panel.selectedDirectory()).absolutePath(),
        QDir(root).absolutePath());
}

void MarkdownEditorComponentsTest::tracksDocumentWorkspaceState()
{
    DocumentWorkspace workspace;
    QFont font(QStringLiteral("Consolas"));
    const int first = workspace.add(
        QStringLiteral("# First"), QString(), QString(),
        DocumentWorkspace::Type::Markdown,
        QString(), false, font);
    const QString root =
        QDir::tempPath() + QStringLiteral("/nebula-workspace-test");
    const QString filePath =
        QDir(root).filePath(QStringLiteral("note.md"));
    const int second = workspace.add(
        QStringLiteral("# Second"), filePath,
        QStringLiteral("note.md"),
        DocumentWorkspace::Type::Markdown,
        QString(), false, font);
    QCOMPARE(workspace.count(), 2);
    QCOMPARE(workspace.at(first)->title,
             QStringLiteral("未命名 1.md"));
    workspace.setCurrentIndex(second);
    QCOMPARE(workspace.currentIndex(), second);
    workspace.setCurrentFilePath(filePath);
    workspace.setCurrentSavedContent(QStringLiteral("# Saved"));
    workspace.setCurrentDirty(true);
    QCOMPARE(workspace.currentFilePath(), filePath);
    QCOMPARE(
        workspace.currentSavedContent(), QStringLiteral("# Saved"));
    QVERIFY(workspace.currentDirty());

    const quint64 loadSerial = workspace.beginLargeLoad(
        second, QStringLiteral("# Full document"), 6);
    QVERIFY(loadSerial > 0);
    QCOMPARE(workspace.findByLoadSerial(loadSerial), workspace.at(second));
    workspace.finishLargeLoad(second);
    QVERIFY(!workspace.at(second)->loading);

    const QString renamedRoot =
        QDir::tempPath() + QStringLiteral("/nebula-workspace-renamed");
    QVERIFY(workspace.updatePaths(root, renamedRoot, true));
    QCOMPARE(
        QFileInfo(workspace.at(second)->filePath).absolutePath(),
        QDir(renamedRoot).absolutePath());
    QVERIFY(workspace.detachPath(renamedRoot, true));
    QVERIFY(workspace.at(second)->filePath.isEmpty());
    QVERIFY(workspace.at(second)->dirty);

    workspace.removeAt(first);
    QCOMPARE(workspace.count(), 1);
    QCOMPARE(workspace.currentIndex(), 0);
}

void MarkdownEditorComponentsTest::controlsDocumentTabs()
{
    QMainWindow window;
    DocumentWorkspace workspace;
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ConversationController conversations(
        QString(),
        directory.filePath(
            QStringLiteral("ai/conversations.json")));
    QString error;
    QVERIFY2(conversations.load(&error), qPrintable(error));

    DocumentTabsController tabs(
        &workspace, &conversations, &window, &window);
    QFont font(QStringLiteral("Consolas"));
    workspace.add(
        QStringLiteral("# One"), QString(), QStringLiteral("One"),
        DocumentWorkspace::Type::Markdown,
        QString(), false, font);
    workspace.add(
        QStringLiteral("# Two"), QString(), QStringLiteral("Two"),
        DocumentWorkspace::Type::Markdown,
        QString(), false, font);
    tabs.addTab(0);
    tabs.addTab(1);
    QCOMPARE(tabs.tabBar()->count(), 2);
    tabs.selectTab(1);
    QCOMPARE(tabs.tabBar()->currentIndex(), 1);
    tabs.selectTab(0, false);
    QCOMPARE(tabs.tabBar()->currentIndex(), 0);
    QVERIFY(tabs.openDocumentsDock());
}

void MarkdownEditorComponentsTest::buildsEditorViewActions()
{
    EditorViewActions actions;
    QCOMPARE(actions.layoutGroup()->actions().size(), 4);
    QVERIFY(actions.liveModeAction());
    QCOMPARE(actions.liveModeAction()->data().toInt(), 3);
    QCOMPARE(actions.renderGroup()->actions().size(), 4);
    QCOMPARE(actions.navigationGroup()->actions().size(), 3);

    QSignalSpy layoutSpy(
        &actions, &EditorViewActions::layoutModeRequested);
    actions.editModeAction()->trigger();
    QCOMPARE(layoutSpy.count(), 1);
    QCOMPARE(layoutSpy.takeFirst().at(0).toInt(), 0);

    actions.setLayoutMode(1);
    QVERIFY(actions.previewModeAction()->isChecked());

    QSignalSpy navigationSpy(
        &actions, &EditorViewActions::navigationPageRequested);
    actions.outlineNavAction()->trigger();
    QCOMPARE(navigationSpy.count(), 1);
    QCOMPARE(navigationSpy.takeFirst().at(0).toInt(), 1);
}

void MarkdownEditorComponentsTest::buildsFormattingToolbar()
{
    QWidget parent;
    QPlainTextEdit editor(&parent);
    MarkdownEditorCommands commands(&editor, &parent);
    FormattingToolBar toolbar(
        &commands,
        [] { return QString(); },
        &parent);
    QVERIFY(toolbar.boldAction());
    QVERIFY(toolbar.italicAction());
    QVERIFY(toolbar.linkAction());
    QVERIFY(toolbar.headingAction(1));
    QVERIFY(toolbar.headingAction(3));
    QCOMPARE(
        toolbar.boldAction()->shortcut(),
        QKeySequence(Qt::CTRL | Qt::Key_B));
}

QTEST_MAIN(MarkdownEditorComponentsTest)

#include "tst_markdown_editor_components.moc"
