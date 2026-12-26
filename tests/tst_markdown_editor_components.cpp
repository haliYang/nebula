#include "ai/ConversationController.h"
#include "ai/ConversationPanel.h"
#include "ai/AiTranscriptBuilder.h"
#include "ai/SharedAiConfig.h"
#include "app/SingleInstanceController.h"
#include "HtmlHighlighter.h"
#include "MarkdownHighlighter.h"
#include "MarkdownTextEdit.h"
#include "StructuredDataHighlighter.h"
#include "document/DocumentSessionStore.h"
#include "document/DocumentDropTarget.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentWorkspace.h"
#include "document/DocumentTypes.h"
#include "document/StructuredSourceFormatter.h"
#include "document/TabNavigationHistory.h"
#include "editor/MarkdownEditorCommands.h"
#include "editor/WebEngineMarkdownEditor.h"
#include "extensions/ExtensionMarketPage.h"
#include "extensions/ExtensionBridge.h"
#include "extensions/WebExtensionPage.h"
#include "graph/RelationshipGraphPageController.h"
#include "notebooks/NotebookRepository.h"
#include "notebooks/NotebookPanel.h"
#include "notebooks/NewNoteDialog.h"
#include "preview/OutlineParser.h"
#include "preview/MarkdownPreviewWidgets.h"
#include "preview/PreviewCoordinator.h"
#include "preview/PreviewDocumentBuilder.h"
#include "preview/PreviewThemeStyle.h"
#include "preview/PreviewWebTheme.h"
#include "preview/SafeMarkdownWebPage.h"
#include "preview/WebPreviewController.h"
#include "search/SearchPanel.h"
#include "search/SearchService.h"
#include "QmlMarkdownBlocks.h"
#include "ui/ContentZoom.h"
#include "ui/ClosableListWidget.h"
#include "ui/DockChrome.h"
#include "ui/DockVisibilityAnimator.h"
#include "ui/EditorThemeStyle.h"
#include "ui/EditorViewActions.h"
#include "ui/FormattingToolBar.h"
#include "translation/SelectionTranslationController.h"
#include "webengine_suite/WebEngineSuiteLoader.h"

#include <nebula/markdown/MarkdownRenderer.h>
#include <nebula/markdown/MarkdownRuntime.h>
#include <nebula/extensions/ExtensionRuntime.h>
#include <nebula/extensions/ExtensionMarket.h>
#include <nebula/relationship_graph/RelationshipGraphViewPlugin.h>
#include <nebula/skills/SkillRuntime.h>

#include <QAction>
#include <QActionGroup>
#include <QBuffer>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QHostAddress>
#include <QImage>
#include <QJsonObject>
#include <QLabel>
#include <QMainWindow>
#include <QLineEdit>
#include <QListWidget>
#include <QLocalServer>
#include <QMenu>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPlainTextDocumentLayout>
#include <QProcess>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QQuickItem>
#include <QQuickView>
#include <QQuickWidget>
#include <QQmlContext>
#include <QSignalSpy>
#include <QSemaphore>
#include <QSettings>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QStandardPaths>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QWheelEvent>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>

#include <algorithm>
#include <memory>
#include <QTextLayout>
#include <QThread>
#include <QToolButton>
#include <QToolBar>
#include <QTreeWidget>
#include <QUuid>
#include <QVariantMap>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace {
class ClipboardImageTextEdit final : public MarkdownTextEdit
{
public:
    using MarkdownTextEdit::insertFromMimeData;
};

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

bool waitForWebCondition(
    QWebEngineView* view,
    const QString& script,
    int timeoutMs = 8000)
{
    if (!view || !view->page()) {
        return false;
    }
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        bool inspected = false;
        bool result = false;
        view->page()->runJavaScript(
            script,
            [&inspected, &result](const QVariant& value) {
                result = value.toBool();
                inspected = true;
            });
        QElapsedTimer callbackTimer;
        callbackTimer.start();
        while (!inspected && callbackTimer.elapsed() < 1000) {
            QTest::qWait(10);
        }
        if (inspected && result) {
            return true;
        }
        QTest::qWait(80);
    }
    return false;
}

double webCssPixelValue(
    QWebEnginePage* page,
    const QString& property,
    int timeoutMs = 3000)
{
    if (!page) {
        return -1.0;
    }
    const QString script = QStringLiteral(
        "parseFloat(getComputedStyle(document.documentElement)"
        ".getPropertyValue('%1'))")
        .arg(property);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        bool inspected = false;
        double value = -1.0;
        page->runJavaScript(
            script,
            [&inspected, &value](const QVariant& result) {
                value = result.toDouble();
                inspected = true;
            });
        QElapsedTimer callbackTimer;
        callbackTimer.start();
        while (!inspected && callbackTimer.elapsed() < 1000) {
            QTest::qWait(10);
        }
        if (inspected && value >= 0.0) {
            return value;
        }
        QTest::qWait(30);
    }
    return -1.0;
}

void collectQuickItemsByName(
    QQuickItem* item,
    const QString& objectName,
    QList<QQuickItem*>* matches)
{
    if (!item || !matches) {
        return;
    }
    if (item->objectName() == objectName) {
        matches->append(item);
    }
    const QList<QQuickItem*> children = item->childItems();
    for (QQuickItem* child : children) {
        collectQuickItemsByName(child, objectName, matches);
    }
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
    void forwardsSubsequentInstancePaths();
    void parsesMarkdownHeadings();
    void ignoresHeadingsInsideFences();
    void injectsSequentialHeadingAnchors();
    void rendersExtendedMarkdownExtensions();
    void enhancesMd4cRichTextForQt();
    void loadsRelationshipGraphViewPlugin();
    void refreshesRelationshipGraphAsynchronously();
    void updatesRelationshipGraphWebViewWithoutReload();
    void loadsWebEngineSuitePlugin();
    void loadsPreviewResources();
    void loadsQmlMarkdownPreview();
    void wrapsWideTablesInWebPreview();
    void lazilyCreatesWebEnginePreview();
    void appliesDefaultContentZoom();
    void keepsWebPreviewScrollbarFixedWhileZooming();
    void zoomsQmlPreviewWithControlWheel();
    void zoomsSourceEditorWithControlWheel();
    void reportsTextPreviewSelection();
    void reportsWebPreviewSelection();
    void rendersBase64ImagesInWebPreview();
    void zoomsImagesInWebPreview();
    void insertsClipboardImageWithoutHijackingRichText();
    void opensTableEditorFromPreviewDoubleClick();
    void loadsBuiltInWebExtension();
    void loadsOfficialExcalidrawExtension();
    void loadsOfficialOfficePreviewExtension();
    void loadsOfficeWordDocument();
    void loadsOfficeSpreadsheetDocument();
    void controlsExtensionStorageAndReplacement();
    void loadsMarkdownProductivityPlugins();
    void loadsNewOfficialWebExtensions();
    void loadsSqliteViewerExtension();
    void readsSafeGitHistory();
    void listsBuiltInWebExtensionForOpen();
    void loadsPreviewThemeStyle();
    void loadsEditorThemeStyle();
    void stylesDockSeparators();
    void stylesSelectionStates();
    void hidesDockTitleBars();
    void animatesDockVisibilitySmoothly();
    void highlightsRichMarkdownSyntax();
    void keepsCodeFencesSemantic();
    void recognizesDocumentTypes();
    void filtersDroppedDocumentPaths();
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
    void runsToolCallRoundTrip();
    void buildsConversationPanel();
    void buildsConversationTranscript();
    void resolvesSharedConversationPathOverride();
    void selectsNotebookDirectory();
    void refreshesNotebookTreeAsynchronously();
    void tracksDocumentWorkspaceState();
    void controlsDocumentTabs();
    void opensContextMenuAtEventGlobalPosition();
    void undoesAndRedoesCurrentDocument();
    void appliesMarkdownHighlights();
    void buildsDocumentActionMenu();
    void tracksTabNavigationHistory();
    void showsSelectionTranslationPopup();
    void showsSelectionTranslationPopupForPreview();
    void buildsEditorViewActions();
    void searchesDocumentContents();
    void filtersSearchResultsByGlob();
    void buildsSearchPanelAndOpensResult();
    void buildsFormattingToolbar();
    void loadsBuiltInSkillResources();
    void loadsEditorReadme();
};

void MarkdownEditorComponentsTest::initTestCase()
{
    QCoreApplication::setOrganizationName(
        QStringLiteral("NebulaTests"));
    QCoreApplication::setApplicationName(
        QStringLiteral("MarkdownEditorComponentsTest"));
    if (qEnvironmentVariableIsEmpty(
            "QT_MULTIMEDIA_PREFERRED_PLUGINS")) {
        qputenv(
            "QT_MULTIMEDIA_PREFERRED_PLUGINS",
            QByteArrayLiteral("windowsmediafoundation"));
    }
}

void MarkdownEditorComponentsTest::forwardsSubsequentInstancePaths()
{
    const QString serverName =
        QStringLiteral("NebulaMarkdownEditorTest-%1")
            .arg(QUuid::createUuid().toString(
                QUuid::WithoutBraces));
    QThread serverThread;
    QLocalServer* server = new QLocalServer();
    server->moveToThread(&serverThread);
    QSemaphore serverReady;
    bool listening = false;
    QObject::connect(
        &serverThread, &QThread::started,
        server, [&] {
            listening = server->listen(serverName);
            serverReady.release();
        });
    QObject::connect(
        &serverThread, &QThread::finished,
        server, &QObject::deleteLater);
    serverThread.start();
    serverReady.acquire();
    QVERIFY(listening);

    const QStringList documentPaths = {
        QStringLiteral("C:/notes/first.md"),
        QStringLiteral("C:/notes/second.html")
    };
    QSignalSpy received(
        server, &QLocalServer::newConnection);
    QVERIFY(SingleInstanceController::forwardToRunningInstance(
        serverName, documentPaths));
    QTRY_COMPARE_WITH_TIMEOUT(received.count(), 1, 3000);

    QVERIFY(SingleInstanceController::forwardToRunningInstance(
        serverName, QStringList()));
    QTRY_COMPARE_WITH_TIMEOUT(received.count(), 2, 3000);

    serverThread.quit();
    QVERIFY(serverThread.wait(3000));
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

void MarkdownEditorComponentsTest::rendersExtendedMarkdownExtensions()
{
    const QString markdown = QStringLiteral(
        "# Extensions\n\n"
        "一段 ==高亮文字==。\n\n"
        "<mark style=\"background-color:#bfdbfe;color:#111827;\">"
        "彩色高亮</mark>\n\n"
        "<div class=\"html-card\">"
        "<strong>HTML</strong> content</div>\n\n"
        "<script>window.__unsafeHtml = true;</script>\n\n"
        "```mindmap\n"
        "mindmap\n"
        "  root((Nebula))\n"
        "    Editor\n"
        "    Graph\n"
        "```\n\n"
        "```flowchart\n"
        "A[Start] --> B[End]\n"
        "```\n\n"
        "```graphviz\n"
        "digraph G { A [label=\"Alpha\"]; "
        "A -> B [label=\"links\"]; }\n"
        "```\n\n"
        "```mindmap\n"
        "# City Walk\n"
        "## Places to Explore\n"
        "### Riverside Trail\n"
        "- Morning light and reflections\n"
        "- Watch waterbirds\n"
        "### Old Town\n"
        "- Independent bookstore\n"
        "## Travel Light\n"
        "### Essentials\n"
        "- Water bottle and umbrella\n"
        "```\n\n"
        "```graphviz\n"
        "flowchart LR\n"
        "&#x20;   cafe[\"Lane Cafe\"]\n"
        "&#x20;   bookstore[\"Corner Bookstore\"]\n"
        "&#x20;   gallery[\"Community Gallery\"]\n"
        "&#x20;   garden[\"Pocket Garden\"]\n"
        "&#x20;   river[\"Riverside Trail\"]\n"
        "&#x20;   station[\"Metro Station\"]\n"
        "&#x20;   edge[\"edge\"]\n"
        "&#x20;   node[\"node\"]\n"
        "&#x20;   graph[\"graph\"]\n"
        "&#x20;   station -->|Sunny| river\n"
        "&#x20;   river --> garden\n"
        "&#x20;   station -->|Rainy| gallery\n"
        "&#x20;   gallery --> bookstore\n"
        "```\n\n"
        "```flowchart\n"
        "flowchart TD\n"
        "start=>start: Start the weekend\n"
        "weather=>condition: Good weather for a walk?\n"
        "walk=>operation: Walk and take photos\n"
        "museum=>operation: Visit the city museum\n"
        "finish=>end: Save the travel journal\n"
        "start->weather\n"
        "weather(yes)->walk\n"
        "weather(no)->museum\n"
        "museum->finish\n"
        "```\n\n"
        "```plantuml\n"
        "@startuml\n"
        "Alice -> Bob: Hello\n"
        "Bob --> Alice: Reply\n"
        "@enduml\n"
        "```\n\n"
        "```plantuml\n"
        "@startuml\n"
        "left to right direction\n"
        "actor Student\n"
        "actor Instructor\n"
        "rectangle \"Online Course Platform\" {\n"
        "  usecase \"Browse courses\" as Browse\n"
        "  usecase \"Enroll in a course\" as Enroll\n"
        "  usecase \"Take a lesson\" as Learn\n"
        "}\n"
        "Student --> Browse\n"
        "Student --> Enroll\n"
        "Student --> Learn\n"
        "Instructor --> Browse\n"
        "Enroll ..> Browse : <<include>>\n"
        "@enduml\n"
        "```\n\n"
        "```plantuml\n"
        "@startuml\n"
        "class Student {\n"
        "  id: UUID\n"
        "  name: String\n"
        "  login(email, password): boolean\n"
        "}\n"
        "class Course {\n"
        "  title: String\n"
        "}\n"
        "Student \"1\" -- \"*\" Course : enrolls\n"
        "@enduml\n"
        "```\n\n"
        "```echarts\n"
        "{\"height\":220,"
        "\"xAxis\":{\"type\":\"category\",\"data\":[\"A\",\"B\"]},"
        "\"yAxis\":{\"type\":\"value\"},"
        "\"series\":[{\"type\":\"bar\",\"data\":[3,7]}]}\n"
        "```");
    const QString document = PreviewDocumentBuilder::webDocument(
        MarkdownRenderer::toHtml(markdown));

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
    view.resize(900, 700);
    view.show();

    QSignalSpy loaded(page, &QWebEnginePage::loadFinished);
    view.setHtml(
        document, QUrl(QStringLiteral("qrc:/markdown-editor/")));
    QTRY_VERIFY_WITH_TIMEOUT(loaded.count() > 0, 5000);
    QVERIFY(loaded.takeLast().at(0).toBool());
    QTest::qWait(3200);

    bool inspected = false;
    QVariantMap result;
    page->runJavaScript(
        QStringLiteral(
            "(function(){return {"
            "mermaid:document.querySelectorAll("
            "'.mermaid-diagram svg').length,"
            "mermaidErrors:document.querySelectorAll("
            "'.mermaid-error').length,"
            "echarts:document.querySelectorAll("
            "'.echarts-diagram canvas').length,"
            "echartsErrors:document.querySelectorAll("
            "'.echarts-error').length,"
            "marks:document.querySelectorAll('mark').length,"
            "coloredMarks:document.querySelectorAll("
            "'mark[style*=background-color]').length,"
            "htmlCards:document.querySelectorAll("
            "'.html-card').length,"
            "scripts:document.querySelectorAll("
            "'.markdown-content script').length"
            "};})();"),
        [&inspected, &result](const QVariant& value) {
            result = value.toMap();
            inspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(inspected, 3000);
    QCOMPARE(result.value(QStringLiteral("mermaid")).toInt(), 9);
    QCOMPARE(result.value(QStringLiteral("mermaidErrors")).toInt(), 0);
    QCOMPARE(result.value(QStringLiteral("echarts")).toInt(), 1);
    QCOMPARE(result.value(QStringLiteral("echartsErrors")).toInt(), 0);
    QCOMPARE(result.value(QStringLiteral("marks")).toInt(), 2);
    QCOMPARE(result.value(QStringLiteral("coloredMarks")).toInt(), 1);
    QCOMPARE(result.value(QStringLiteral("htmlCards")).toInt(), 1);
    QCOMPARE(result.value(QStringLiteral("scripts")).toInt(), 0);
}

void MarkdownEditorComponentsTest::enhancesMd4cRichTextForQt()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath =
        directory.filePath(QStringLiteral("preview.png"));
    QImage image(32, 18, QImage::Format_ARGB32);
    image.fill(Qt::cyan);
    QVERIFY(image.save(imagePath));

    MarkdownRenderer::RenderOptions options;
    options.imagePolicy =
        MarkdownRenderer::ImagePolicy::AllowLocalFiles;
    options.baseUrl = QUrl::fromLocalFile(
        directory.path() + QLatin1Char('/'));
    const QString html = MarkdownRenderer::toHtml(
        QStringLiteral(
            "# Styled\n\n"
            "> 引用第一行\n"
            "> 引用第二行\n\n"
            "> [!NOTE]\n"
            "> Alert body\n\n"
            "<mark style=\"background-color:#bfdbfe;"
            "color:#111827;\">彩色高亮</mark>\n\n"
            "| Name | Value |\n"
            "| --- | --- |\n"
            "| One | Two |\n\n"
            "- [x] Done\n"
            "- [ ] Todo\n\n"
            "```cpp {2}\n"
            "int first = 1;\n"
            "int second = 2;\n"
            "```\n\n"
            "![Preview](preview.png \"Caption|320x180\")\n\n"
            "Footnote[^one].\n\n"
            "[^one]: Footnote body.\n"),
        options);
    const QString document =
        PreviewDocumentBuilder::qtDocument(
            PreviewDocumentBuilder::injectHeadingAnchors(html));

    QVERIFY(document.contains(
        QStringLiteral("<table width=\"100%\"")));
    QVERIFY(document.contains(
        QStringLiteral("border-width:1px;border-style:solid;")));
    QVERIFY(document.contains(QStringLiteral(">C++</p>")));
    QVERIFY(document.contains(
        QStringLiteral("white-space:pre-wrap")));
    QVERIFY(document.contains(
        QStringLiteral("background-color:")));
    QVERIFY(document.contains(QStringLiteral(
        "<span style=\"background-color:#bfdbfe;color:#111827;"
        "padding-left:2px;padding-right:2px;\">彩色高亮</span>")));
    QVERIFY(document.contains(
        QStringLiteral("width=\"320\" height=\"180\"")));
    QVERIFY(document.contains(QStringLiteral(">Caption</p>")));
    QVERIFY(document.contains(
        QStringLiteral("border-top-style:solid")));
    const int quoteStart =
        document.indexOf(QStringLiteral("<blockquote"));
    const int quoteEnd = document.indexOf(
        QStringLiteral("</blockquote>"), quoteStart);
    QVERIFY(quoteStart >= 0);
    QVERIFY(quoteEnd > quoteStart);
    const QString quoteHtml =
        document.mid(quoteStart, quoteEnd - quoteStart);
    QVERIFY(quoteHtml.contains(QStringLiteral("margin-bottom:0;")));
    QVERIFY(!quoteHtml.contains(
        QStringLiteral("margin-bottom:10px;")));
    QVERIFY(document.contains(
        QStringLiteral("blockquote>:last-child")));

    QTextDocument richTextDocument;
    richTextDocument.setHtml(document);
    const QString plainText = richTextDocument.toPlainText();
    QVERIFY(plainText.contains(QStringLiteral("C++")));
    QVERIFY(plainText.contains(QStringLiteral("int second = 2;")));
    QVERIFY(plainText.contains(QStringLiteral("Caption")));
    QVERIFY(plainText.contains(QStringLiteral("Footnote body.")));
    QVERIFY(plainText.contains(QStringLiteral("彩色高亮")));
}

void MarkdownEditorComponentsTest::loadsRelationshipGraphViewPlugin()
{
    const QString pluginPath = qEnvironmentVariable(
        "NEBULA_RELATIONSHIP_GRAPH_VIEW_PLUGIN_PATH");
    if (pluginPath.isEmpty()) {
        QSKIP("Relationship graph web plugin is disabled");
    }
    QVERIFY2(
        QFileInfo::exists(pluginPath),
        "NEBULA_RELATIONSHIP_GRAPH_VIEW_PLUGIN_PATH does not point to the plugin");

    const QString resourceDirectory = qEnvironmentVariable(
        "NEBULA_RELATIONSHIP_GRAPH_RESOURCE_DIR");
    QVERIFY(QFileInfo::exists(
        QDir(resourceDirectory).filePath(
            QStringLiteral(
                "relationship-graph/relationship-graph.html"))));
    QVERIFY(!QFileInfo::exists(
        QDir(resourceDirectory).filePath(
            QStringLiteral("neural-dashboard/index.html"))));

    Nebula::RelationshipGraph::ViewPluginLoader loader;
    auto* view = loader.createView(nullptr);
    QVERIFY2(view, qPrintable(loader.errorString()));
    view->setViewMode(1);
    QCOMPARE(view->viewMode(), 1);
    view->setViewMode(2);
    QCOMPARE(view->viewMode(), 1);
    delete view;
}

void MarkdownEditorComponentsTest::refreshesRelationshipGraphAsynchronously()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.filePath(
        QStringLiteral("notes"));
    QVERIFY(QDir().mkpath(root));
    const QString alpha =
        QDir(root).filePath(QStringLiteral("alpha.md"));
    const QString beta =
        QDir(root).filePath(QStringLiteral("beta.md"));
    const auto writeNote =
        [](const QString& path, const QByteArray& content) {
            QFile file(path);
            QVERIFY(file.open(
                QIODevice::WriteOnly | QIODevice::Truncate));
            QCOMPARE(file.write(content), content.size());
        };
    writeNote(alpha, "# Alpha\n\n[[Beta]]\n");
    writeNote(beta, "# Beta\n");

    QWidget viewParent;
    RelationshipGraphPageController controller(&viewParent);
    controller.setViewMode(0);
    QSignalSpy refreshed(
        &controller,
        &RelationshipGraphPageController::refreshed);

    controller.refresh({root}, alpha, true);
    QCOMPARE(refreshed.count(), 0);
    QCOMPARE(controller.snapshot().nodes.size(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(refreshed.count(), 1, 3000);
    QCOMPARE(controller.snapshot().scannedNotes, 2);
    QCOMPARE(controller.snapshot().nodes.size(), 2);

    // A recent cached snapshot is rendered synchronously. A forced refresh
    // still goes through the worker path and returns control immediately.
    controller.refresh({root}, alpha, true);
    QCOMPARE(refreshed.count(), 2);
    refreshed.clear();
    controller.refresh({root}, alpha, true, true);
    QCOMPARE(refreshed.count(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(refreshed.count(), 1, 3000);
    QCOMPARE(controller.snapshot().nodes.size(), 2);
}

void MarkdownEditorComponentsTest::updatesRelationshipGraphWebViewWithoutReload()
{
    const QString resourceDirectory = qEnvironmentVariable(
        "NEBULA_RELATIONSHIP_GRAPH_RESOURCE_DIR");
    if (resourceDirectory.isEmpty()) {
        QSKIP("Relationship graph web resources are not configured");
    }

    Nebula::RelationshipGraph::ViewPluginLoader loader;
    QWidget parent;
    parent.resize(720, 520);
    auto* view = loader.createView(&parent);
    QVERIFY2(view, qPrintable(loader.errorString()));
    view->setGeometry(parent.rect());
    parent.show();
    view->show();

    auto* web = view->findChild<QWebEngineView*>(
        QStringLiteral("RelationshipGraphWebEngine"));
    QVERIFY(web);
    QJsonObject theme;
    theme.insert(QStringLiteral("dark"), true);
    theme.insert(QStringLiteral("accent"), QStringLiteral("#52f7ff"));

    Nebula::RelationshipGraph::Snapshot first;
    first.scannedNotes = 1;
    Nebula::RelationshipGraph::Node alpha;
    alpha.id = QStringLiteral("alpha");
    alpha.title = QStringLiteral("Alpha");
    alpha.path = QStringLiteral("alpha.md");
    alpha.current = true;
    first.nodes.append(alpha);
    view->render(first, alpha.path, theme);
    QVERIFY(waitForWebCondition(
        web,
        QStringLiteral(
            "window.NebulaGraph && "
            "document.getElementById('node-count').textContent==='1'")));

    web->page()->runJavaScript(
        QStringLiteral("window.__nebulaPageMarker='kept';"));
    QVERIFY(waitForWebCondition(
        web,
        QStringLiteral("window.__nebulaPageMarker==='kept'"),
        3000));

    Nebula::RelationshipGraph::Snapshot second = first;
    Nebula::RelationshipGraph::Node beta;
    beta.id = QStringLiteral("beta");
    beta.title = QStringLiteral("Beta");
    beta.path = QStringLiteral("beta.md");
    second.nodes.append(beta);
    second.edges.append({alpha.id, beta.id});
    view->render(second, alpha.path, theme);
    QVERIFY(waitForWebCondition(
        web,
        QStringLiteral(
            "document.getElementById('node-count').textContent==='2' && "
            "document.getElementById('edge-count').textContent==='1'")));
    QVERIFY(waitForWebCondition(
        web,
        QStringLiteral("window.__nebulaPageMarker==='kept'"),
        3000));

    theme.insert(QStringLiteral("accent"), QStringLiteral("#ff00aa"));
    view->render(second, alpha.path, theme);
    QVERIFY(waitForWebCondition(
        web,
        QStringLiteral(
            "document.documentElement.style"
            ".getPropertyValue('--cyan').trim()==='#ff00aa'")));
    QVERIFY(waitForWebCondition(
        web,
        QStringLiteral("window.__nebulaPageMarker==='kept'"),
        3000));
    delete view;
}

void MarkdownEditorComponentsTest::loadsWebEngineSuitePlugin()
{
    Nebula::WebEngineSuite::Loader loader;
    QVERIFY2(
        loader.plugin(),
        qPrintable(loader.errorString()));
    QWidget parent;
    QObject owner;
    MarkdownRuntime runtime(
        QCoreApplication::applicationDirPath());
    auto* preview =
        loader.createPreview(&runtime, &parent, &owner);
    QVERIFY(preview);
    QVERIFY(preview->view());
    delete preview->object();

    auto* liveEditor =
        loader.createLiveEditor(&parent, &owner);
    QVERIFY(liveEditor);
    QVERIFY(liveEditor->widget());
    delete liveEditor->object();

    auto* exporter =
        loader.createExporter(&runtime, &parent, &owner);
    QVERIFY(exporter);
    QVERIFY(exporter->object());
    delete exporter->object();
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
    QVERIFY(document.contains(QStringLiteral(
        "max-width:900px!important")));
    QVERIFY(document.contains(QStringLiteral(
        "padding:0 56px 32px 56px!important")));
    QVERIFY(document.contains(QStringLiteral(
        "table-layout:fixed")));
    QVERIFY(document.contains(QStringLiteral(
        "overflow-wrap:anywhere")));
    QVERIFY(document.contains(QStringLiteral(
        "--nebula-scrollbar-width")));

    const QString fast =
        PreviewDocumentBuilder::fastWebDocument(QString());
    QVERIFY(fast.contains(
        QStringLiteral("nebulaAppendMarkdownContent")));
    QVERIFY(fast.contains(QStringLiteral(
        "max-width:900px!important")));
    QVERIFY(fast.contains(QStringLiteral(
        "padding:0 56px 32px 56px!important")));
    QVERIFY(fast.contains(QStringLiteral(
        "table-layout:fixed")));
    QVERIFY(fast.contains(QStringLiteral(
        "overflow-wrap:anywhere")));
    QVERIFY(fast.contains(QStringLiteral(
        "--nebula-scrollbar-width")));
}

void MarkdownEditorComponentsTest::loadsQmlMarkdownPreview()
{
    QObject markdownEditor;
    QQuickWidget view;
    view.setAttribute(Qt::WA_DontShowOnScreen, true);
    view.setResizeMode(QQuickWidget::SizeRootObjectToView);
    view.setClearColor(Qt::transparent);
    view.rootContext()->setContextProperty(
        QStringLiteral("markdownEditor"), &markdownEditor);
    view.setSource(QUrl(QStringLiteral(
        "qrc:/markdown-editor/qml/MarkdownPreview.qml")));

    QCOMPARE(view.status(), QQuickWidget::Ready);
    QVERIFY(view.rootObject());
    const QVariantList blocks = QmlMarkdownBlocks::parse(
        QStringLiteral(
            "# QML 预览\n\n正文内容\n\n"
            "- 可复用模块架构\n"
            "- Markdown 渲染后端\n\n"
            "```flowchart\n"
            "flowchart LR\n"
            "  A[输入] --> B{处理} -->|完成| C[输出]\n"
            "```\n\n"
            "```echarts\n"
            "{\"xAxis\":{\"data\":[\"A\",\"B\"]},"
            "\"series\":[{\"type\":\"bar\",\"data\":[2,4]}]}\n"
            "```\n\n"
            "$$\n"
            "\\frac{a+b}{c}+\\sqrt{x^2+y^2}\n"
            "$$\n\n"
            "| 名称 | 说明 |\n"
            "| --- | --- |\n"
            "| 短文本 | 这是一个需要在较窄表格列中自动换行并撑高整行的长说明文本，"
            "同一行的其它单元格也必须保持相同高度。 |\n"
            "| 第二行 | 短说明 |"));
    QVERIFY(!blocks.isEmpty());
    view.rootObject()->setProperty(
        "blocks", blocks);
    view.resize(720, 480);
    view.show();

    auto* viewport =
        view.rootObject()->findChild<QQuickItem*>(
            QStringLiteral("markdownViewport"));
    auto* content =
        view.rootObject()->findChild<QQuickItem*>(
            QStringLiteral("markdownContent"));
    QVERIFY(viewport);
    QVERIFY(content);
    QTRY_VERIFY_WITH_TIMEOUT(content->height() > 0, 3000);
    QVERIFY(viewport->width() > 0);
    QVERIFY(viewport->height() > 0);
    QList<QQuickItem*> tableRows;
    collectQuickItemsByName(
        view.rootObject(),
        QStringLiteral("MarkdownTableDataRow"),
        &tableRows);
    QVERIFY(!tableRows.isEmpty());
    for (QQuickItem* row : tableRows) {
        QList<QQuickItem*> cells;
        collectQuickItemsByName(
            row,
            QStringLiteral("MarkdownTableCell"),
            &cells);
        QCOMPARE(cells.size(), 2);
        for (QQuickItem* cell : cells) {
            QVERIFY(qAbs(cell->height() - row->height()) <= 0.5);
        }
    }
    QVERIFY(tableRows.first()->height() > 40);
    QList<QQuickItem*> listMarkers;
    QList<QQuickItem*> listTexts;
    collectQuickItemsByName(
        view.rootObject(),
        QStringLiteral("MarkdownListMarker"),
        &listMarkers);
    collectQuickItemsByName(
        view.rootObject(),
        QStringLiteral("MarkdownListText"),
        &listTexts);
    QVERIFY(listMarkers.size() >= 2);
    QCOMPARE(listTexts.size(), listMarkers.size());
    const qreal markerGap =
        listTexts.first()->x() - listMarkers.first()->x();
    QVERIFY(markerGap >= 8);
    QVERIFY(markerGap <= 16);
    QList<QQuickItem*> headingBlocks;
    collectQuickItemsByName(
        view.rootObject(),
        QStringLiteral("MarkdownHeadingBlock"),
        &headingBlocks);
    QVERIFY(!headingBlocks.isEmpty());
    for (QQuickItem* heading : headingBlocks) {
        QVERIFY(
            heading->property("topInset").toReal() > 0);
        QVERIFY(
            heading->property("bottomInset").toReal() > 0);
    }
    const QByteArray signalSignature =
        QMetaObject::normalizedSignature(
            "scrollRatioReported(qreal)");
    QVERIFY(
        view.rootObject()->metaObject()->indexOfSignal(
            signalSignature.constData()) >= 0);
}

void MarkdownEditorComponentsTest::wrapsWideTablesInWebPreview()
{
    const QString document = PreviewDocumentBuilder::webDocument(
        QStringLiteral(
            "<table><thead><tr>"
            "<th>序号</th><th>功能名称</th><th>适用场景</th>"
            "<th>输入说明</th><th>输出说明</th><th>备注</th>"
            "</tr></thead><tbody><tr>"
            "<td>01</td><td>超长连续字符</td>"
            "<td>窄窗口中的宽表格渲染</td>"
            "<td>https://example.com/"
            "averylongunbrokenpaththatmustwraptofit</td>"
            "<td>全部列保持可见且内容自动换行</td>"
            "<td>无横向溢出</td>"
            "</tr></tbody></table>"));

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
    view.resize(520, 500);
    view.show();

    QSignalSpy loaded(page, &QWebEnginePage::loadFinished);
    view.setHtml(
        document, QUrl(QStringLiteral("qrc:/markdown-editor/")));
    QTRY_VERIFY_WITH_TIMEOUT(loaded.count() > 0, 5000);
    QVERIFY(loaded.takeLast().at(0).toBool());
    QVERIFY(waitForWebCondition(
        &view,
        QStringLiteral(
            "document.querySelector('.table-scroll table') !== null")));

    bool inspected = false;
    QVariantMap result;
    page->runJavaScript(
        QStringLiteral(
            "(function(){"
            "var shell=document.querySelector('.table-scroll');"
            "var table=shell&&shell.querySelector('table');"
            "if(!shell||!table){return {};}"
            "var cells=Array.prototype.slice.call("
            "table.querySelectorAll('th,td'));"
            "var cellsFit=cells.length>0;"
            "cells.forEach(function(cell){"
            "if(cell.scrollWidth>cell.clientWidth+1){"
            "cellsFit=false;}});"
            "return {"
            "tableLayout:getComputedStyle(table).tableLayout,"
            "shellWidth:shell.clientWidth,"
            "shellScrollWidth:shell.scrollWidth,"
            "tableWidth:table.getBoundingClientRect().width,"
            "tableScrollWidth:table.scrollWidth,"
            "cellsFit:cellsFit"
            "};})();"),
        [&inspected, &result](const QVariant& value) {
            result = value.toMap();
            inspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(inspected, 3000);

    QCOMPARE(
        result.value(QStringLiteral("tableLayout")).toString(),
        QStringLiteral("fixed"));
    const qreal shellWidth =
        result.value(QStringLiteral("shellWidth")).toDouble();
    QVERIFY(result.value(
        QStringLiteral("tableWidth")).toDouble()
        <= shellWidth + 1.0);
    QVERIFY(result.value(
        QStringLiteral("tableScrollWidth")).toInt()
        <= result.value(
            QStringLiteral("shellWidth")).toInt() + 1);
    QVERIFY(result.value(
        QStringLiteral("shellScrollWidth")).toInt()
        <= result.value(
            QStringLiteral("shellWidth")).toInt() + 1);
    QVERIFY(result.value(
        QStringLiteral("cellsFit")).toBool());
}

void MarkdownEditorComponentsTest::lazilyCreatesWebEnginePreview()
{
    QWidget parent;
    MarkdownRuntime runtime(
        QCoreApplication::applicationDirPath());
    PreviewCoordinator coordinator(&runtime, nullptr, &parent);
    QVERIFY(coordinator.widget());
    QVERIFY(coordinator.widget()->findChild<QWebEngineView*>() == nullptr);
    coordinator.setBackend(MarkdownRenderer::Backend::Md4c);
    QCOMPARE(
        coordinator.backend(),
        MarkdownRenderer::Backend::Md4c);
    QVERIFY(coordinator.widget()->findChild<QWebEngineView*>() == nullptr);
}

void MarkdownEditorComponentsTest::appliesDefaultContentZoom()
{
    QWidget parent;
    MarkdownRuntime runtime(
        QCoreApplication::applicationDirPath());
    WebPreviewController preview(&runtime, &parent);
    auto* view = qobject_cast<QWebEngineView*>(
        preview.view());
    QVERIFY(view);
    QCOMPARE(
        view->zoomFactor(),
        ContentZoom::kDefaultFactor);
}

void MarkdownEditorComponentsTest::
    keepsWebPreviewScrollbarFixedWhileZooming()
{
    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.resize(720, 520);
    parent.show();
    MarkdownRuntime runtime(
        QCoreApplication::applicationDirPath());
    WebPreviewController preview(&runtime, &parent);
    auto* view = qobject_cast<QWebEngineView*>(preview.view());
    QVERIFY(view);
    view->setGeometry(parent.rect());
    view->show();
    QSignalSpy readySpy(&preview, &WebPreviewController::ready);
    preview.renderHtmlDocument(
        PreviewDocumentBuilder::webDocument(
            QStringLiteral("<p>Scrollbar metrics</p>")),
        QUrl(QStringLiteral("qrc:/markdown-editor/")));
    QTRY_VERIFY_WITH_TIMEOUT(readySpy.count() > 0, 8000);

    const qreal initialZoom = view->zoomFactor();
    const double initialCssWidth = webCssPixelValue(
        view->page(),
        QStringLiteral("--nebula-scrollbar-width"));
    QVERIFY(initialCssWidth > 0.0);
    QVERIFY(qAbs(initialCssWidth * initialZoom - 10.0) < 0.05);

    view->setZoomFactor(2.0);
    double zoomedCssWidth = 0.0;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 3000) {
        zoomedCssWidth = webCssPixelValue(
            view->page(),
            QStringLiteral("--nebula-scrollbar-width"),
            500);
        if (qAbs(zoomedCssWidth * 2.0 - 10.0) < 0.05) {
            break;
        }
        QTest::qWait(30);
    }
    QVERIFY2(
        qAbs(zoomedCssWidth * 2.0 - 10.0) < 0.05,
        qPrintable(QString::number(zoomedCssWidth)));
}

void MarkdownEditorComponentsTest::zoomsQmlPreviewWithControlWheel()
{
    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.resize(720, 520);
    parent.show();
    MarkdownRuntime runtime(
        QCoreApplication::applicationDirPath());
    PreviewCoordinator coordinator(&runtime, nullptr, &parent);
    coordinator.widget()->setGeometry(parent.rect());
    coordinator.widget()->show();
    coordinator.setBackend(MarkdownRenderer::Backend::QmlNative);
    coordinator.render(
        QStringLiteral(
            "# QML 缩放\n\n"
            "这是一段用于验证 Ctrl+滚轮缩放预览内容的正文。\n\n"
            "第二段正文会随着整个 QML 场景等比放大并重新排版。"),
        MarkdownRenderer::RenderOptions{},
        PreviewThemeStyle::load(true),
        0.0);

    auto* preview = coordinator.widget()->findChild<QQuickWidget*>(
        QStringLiteral("QmlMarkdownPreview"));
    QVERIFY(preview);
    QTRY_VERIFY_WITH_TIMEOUT(preview->rootObject() != nullptr, 3000);
    QQuickItem* root = preview->rootObject();
    QCOMPARE(
        root->property("zoomFactor").toReal(), 1.0);
    QQuickItem* viewport =
        root->findChild<QQuickItem*>(
            QStringLiteral("markdownViewport"));
    QVERIFY(viewport);
    const qreal initialContentHeight =
        viewport->property("contentHeight").toReal();
    QVERIFY(initialContentHeight > 0);

    const auto sendWheel = [preview](
                               int delta,
                               Qt::KeyboardModifiers modifiers) {
        const QPointF position(80.0, 80.0);
        QWheelEvent event(
            position,
            position,
            QPoint(),
            QPoint(0, delta),
            Qt::NoButton,
            modifiers,
            Qt::NoScrollPhase,
            false);
        QApplication::sendEvent(preview, &event);
        return event.isAccepted();
    };

    QVERIFY(sendWheel(120, Qt::ControlModifier));
    QCOMPARE(
        root->property("zoomFactor").toReal(), 1.1);
    QTRY_VERIFY_WITH_TIMEOUT(
        viewport->property("contentHeight").toReal()
            > initialContentHeight,
        2000);

    sendWheel(120, Qt::NoModifier);
    QCOMPARE(
        root->property("zoomFactor").toReal(), 1.1);

    for (int index = 0; index < 30; ++index) {
        sendWheel(120, Qt::ControlModifier);
    }
    QCOMPARE(
        root->property("zoomFactor").toReal(), 3.0);
    for (int index = 0; index < 40; ++index) {
        sendWheel(-120, Qt::ControlModifier);
    }
    QCOMPARE(
        root->property("zoomFactor").toReal(), 0.5);
}

void MarkdownEditorComponentsTest::zoomsSourceEditorWithControlWheel()
{
    QWidget parent;
    MarkdownTextEdit editor(&parent);
    QFont baseFont =
        QFontDatabase::systemFont(QFontDatabase::FixedFont);
    baseFont.setPointSizeF(12.0);
    editor.setBaseFont(baseFont);
    editor.setPlainText(QStringLiteral("line 1\nline 2\nline 3"));

    const auto sendWheel = [&editor](
                               int delta,
                               Qt::KeyboardModifiers modifiers) {
        const QPointF position(24.0, 24.0);
        QWheelEvent event(
            position,
            position,
            QPoint(),
            QPoint(0, delta),
            Qt::NoButton,
            modifiers,
            Qt::NoScrollPhase,
            false);
        QApplication::sendEvent(editor.viewport(), &event);
        return event.isAccepted();
    };

    QCOMPARE(editor.zoomPercent(), 100);
    const qreal initialPointSize = editor.font().pointSizeF();
    const qreal initialDocumentPointSize =
        editor.document()->defaultFont().pointSizeF();
    const int initialLineNumberWidth = editor.lineNumberAreaWidth();

    QVERIFY(sendWheel(120, Qt::ControlModifier));
    QCOMPARE(editor.zoomPercent(), 110);
    QVERIFY(editor.font().pointSizeF() > initialPointSize);
    QVERIFY(editor.document()->defaultFont().pointSizeF()
            > initialDocumentPointSize);
    QVERIFY(editor.lineNumberAreaWidth() > initialLineNumberWidth);

    const qreal zoomedPointSize = editor.font().pointSizeF();
    editor.setBaseFont(baseFont);
    QCOMPARE(editor.zoomPercent(), 110);
    QVERIFY(qAbs(editor.font().pointSizeF() - zoomedPointSize) < 0.01);

    QVERIFY(sendWheel(-120, Qt::ControlModifier));
    QCOMPARE(editor.zoomPercent(), 100);
    QVERIFY(qAbs(editor.font().pointSizeF() - initialPointSize) < 0.01);
    QVERIFY(qAbs(editor.document()->defaultFont().pointSizeF()
                 - initialDocumentPointSize) < 0.01);

    sendWheel(120, Qt::NoModifier);
    QCOMPARE(editor.zoomPercent(), 100);
    QVERIFY(qAbs(editor.font().pointSizeF() - initialPointSize) < 0.01);

    for (int index = 0; index < 30; ++index) {
        sendWheel(120, Qt::ControlModifier);
    }
    QCOMPARE(editor.zoomPercent(), 300);
    for (int index = 0; index < 40; ++index) {
        sendWheel(-120, Qt::ControlModifier);
    }
    QCOMPARE(editor.zoomPercent(), 50);
}

void MarkdownEditorComponentsTest::reportsTextPreviewSelection()
{
    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.resize(720, 520);
    parent.show();
    MarkdownRuntime runtime(
        QCoreApplication::applicationDirPath());
    PreviewCoordinator coordinator(&runtime, nullptr, &parent);
    coordinator.widget()->setGeometry(parent.rect());
    coordinator.widget()->show();
    coordinator.renderRichTextFallback(
        QStringLiteral("Hello Qt preview"),
        MarkdownRenderer::RenderOptions{},
        PreviewThemeStyle::load(true),
        0.0);

    auto* preview = coordinator.widget()->findChild<QTextBrowser*>(
        QStringLiteral("MarkdownPreview"));
    QVERIFY(preview);
    QCOMPARE(preview->viewport()->pos().y(), 0);
    QTextCursor selection =
        preview->document()->find(QStringLiteral("Qt preview"));
    QVERIFY(!selection.isNull());
    preview->setTextCursor(selection);

    QSignalSpy selectionSpy(
        &coordinator,
        &PreviewCoordinator::textSelectionChanged);
    QMouseEvent release(
        QEvent::MouseButtonRelease,
        QPointF(20, 20),
        Qt::LeftButton,
        Qt::NoButton,
        Qt::NoModifier);
    QApplication::sendEvent(preview->viewport(), &release);
    QTRY_COMPARE_WITH_TIMEOUT(selectionSpy.count(), 1, 1000);
    const QList<QVariant> arguments = selectionSpy.takeFirst();
    QCOMPARE(arguments.at(0).toString(), QStringLiteral("Qt preview"));
    QVERIFY(!arguments.at(1).toPoint().isNull());
}

void MarkdownEditorComponentsTest::reportsWebPreviewSelection()
{
    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.resize(720, 520);
    parent.show();
    MarkdownRuntime runtime(
        QCoreApplication::applicationDirPath());
    WebPreviewController preview(&runtime, &parent);
    auto* view = qobject_cast<QWebEngineView*>(preview.view());
    QVERIFY(view);
    view->setGeometry(parent.rect());
    view->show();

    QSignalSpy readySpy(
        &preview, &WebPreviewController::ready);
    QSignalSpy selectionSpy(
        &preview,
        &WebPreviewController::textSelectionChanged);
    preview.renderHtmlDocument(
        QStringLiteral(
            "<!doctype html><html><body>"
            "<p id=\"selection\">Hello web preview</p>"
            "</body></html>"),
        QUrl(QStringLiteral("qrc:/markdown-editor/")));
    QTRY_VERIFY_WITH_TIMEOUT(readySpy.count() > 0, 5000);

    bool selected = false;
    view->page()->runJavaScript(
        QStringLiteral(
            "(()=>{const element=document.getElementById('selection');"
            "if(!element){return false;}"
            "const range=document.createRange();"
            "range.selectNodeContents(element);"
            "const selection=window.getSelection();"
            "selection.removeAllRanges();"
            "selection.addRange(range);"
            "return selection.toString()==='Hello web preview';})()"),
        [&selected](const QVariant& value) {
            selected = value.toBool();
        });
    QTRY_VERIFY_WITH_TIMEOUT(selected, 3000);

    QMouseEvent release(
        QEvent::MouseButtonRelease,
        QPointF(20, 20),
        Qt::LeftButton,
        Qt::NoButton,
        Qt::NoModifier);
    QApplication::sendEvent(view, &release);
    QTRY_COMPARE_WITH_TIMEOUT(selectionSpy.count(), 1, 3000);
    const QList<QVariant> arguments = selectionSpy.takeFirst();
    QCOMPARE(
        arguments.at(0).toString(),
        QStringLiteral("Hello web preview"));
    QVERIFY(!arguments.at(1).toPoint().isNull());
}

void MarkdownEditorComponentsTest::rendersBase64ImagesInWebPreview()
{
    QImage image(4, 3, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QByteArray imageBytes;
    QBuffer buffer(&imageBytes);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(image.save(&buffer, "PNG"));
    const QString dataUrl =
        QStringLiteral("data:image/png;base64,%1")
            .arg(QString::fromLatin1(imageBytes.toBase64()));

    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.resize(820, 560);
    parent.show();
    MarkdownRuntime runtime(
        QCoreApplication::applicationDirPath());
    PreviewCoordinator coordinator(&runtime, nullptr, &parent);
    coordinator.widget()->setGeometry(parent.rect());
    coordinator.widget()->show();
    coordinator.setBackend(
        MarkdownRenderer::Backend::WebEngine);
    MarkdownRenderer::RenderOptions options;
    options.imagePolicy =
        MarkdownRenderer::ImagePolicy::AllowLocalFilesAndData;
    coordinator.render(
        QStringLiteral("![Embedded](%1)").arg(dataUrl),
        options,
        PreviewThemeStyle::load(false),
        0.0,
        PreviewContentType::Markdown);

    auto* view = coordinator.widget()->findChild<QWebEngineView*>(
        QStringLiteral("WebMarkdownPreview"));
    QVERIFY(view);
    QVERIFY(waitForWebCondition(
        view,
        QStringLiteral(
            "(()=>{const image=document.querySelector("
            "'.markdown-content img');"
            "return Boolean(image&&image.complete"
            "&&image.naturalWidth===4&&image.naturalHeight===3);})()"),
        12000));
}

void MarkdownEditorComponentsTest::zoomsImagesInWebPreview()
{
    QImage image(640, 400, QImage::Format_ARGB32);
    image.fill(Qt::darkCyan);
    QByteArray imageBytes;
    QBuffer buffer(&imageBytes);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(image.save(&buffer, "PNG"));
    const QString dataUrl =
        QStringLiteral("data:image/png;base64,%1")
            .arg(QString::fromLatin1(imageBytes.toBase64()));

    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.resize(820, 560);
    parent.show();
    MarkdownRuntime runtime(
        QCoreApplication::applicationDirPath());
    PreviewCoordinator coordinator(&runtime, nullptr, &parent);
    coordinator.widget()->setGeometry(parent.rect());
    coordinator.widget()->show();
    coordinator.setBackend(
        MarkdownRenderer::Backend::WebEngine);
    MarkdownRenderer::RenderOptions options;
    options.imagePolicy =
        MarkdownRenderer::ImagePolicy::AllowLocalFilesAndData;
    coordinator.render(
        QStringLiteral("![Zoomable](%1)").arg(dataUrl),
        options,
        PreviewThemeStyle::load(false),
        0.0,
        PreviewContentType::Markdown);

    auto* view = coordinator.widget()->findChild<QWebEngineView*>(
        QStringLiteral("WebMarkdownPreview"));
    QVERIFY(view);
    QVERIFY(waitForWebCondition(
        view,
        QStringLiteral(
            "(()=>{const image=document.querySelector("
            "'.markdown-content img');"
            "if(!image||!image.complete)return false;"
            "image.click();"
            "const overlay=document.querySelector("
            "'.markdown-image-overlay');"
            "return Boolean(overlay&&overlay.classList.contains('is-open')"
            "&&overlay.querySelector('.markdown-image-toolbar')"
            "&&overlay.querySelector('[data-image-action=\"zoom-in\"]')"
            "&&overlay.querySelector('[data-image-action=\"zoom-out\"]'));"
            "})()"),
        12000));

    bool inspected = false;
    QVariantMap zoomResult;
    view->page()->runJavaScript(
        QStringLiteral(
            "(()=>{const overlay=document.querySelector("
            "'.markdown-image-overlay');"
            "overlay.querySelector('[data-image-action=\"zoom-in\"]').click();"
            "const image=overlay.querySelector('img');"
            "return {scale:Number(image.dataset.zoomScale),"
            "transform:image.style.transform,"
            "cursor:window.getComputedStyle(image).cursor,"
            "level:overlay.querySelector('.markdown-image-zoom-level')"
            ".textContent};})()"),
        [&inspected, &zoomResult](const QVariant& value) {
            zoomResult = value.toMap();
            inspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(inspected, 3000);
    QVERIFY(qAbs(
        zoomResult.value(QStringLiteral("scale")).toDouble() - 1.25)
        < 0.001);
    QVERIFY(zoomResult.value(QStringLiteral("transform")).toString()
        .contains(QStringLiteral("scale(1.25)")));
    QCOMPARE(
        zoomResult.value(QStringLiteral("cursor")).toString(),
        QStringLiteral("grab"));
    QCOMPARE(
        zoomResult.value(QStringLiteral("level")).toString(),
        QStringLiteral("125%"));

    inspected = false;
    zoomResult.clear();
    view->page()->runJavaScript(
        QStringLiteral(
            "(()=>{const overlay=document.querySelector("
            "'.markdown-image-overlay');"
            "const event=new WheelEvent('wheel',{deltaY:-120,"
            "clientX:410,clientY:280,bubbles:true,cancelable:true});"
            "const accepted=!overlay.dispatchEvent(event);"
            "const image=overlay.querySelector('img');"
            "return {accepted:accepted,"
            "scale:Number(image.dataset.zoomScale)};})()"),
        [&inspected, &zoomResult](const QVariant& value) {
            zoomResult = value.toMap();
            inspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(inspected, 3000);
    QCOMPARE(
        zoomResult.value(QStringLiteral("accepted")).toBool(), true);
    QVERIFY(
        zoomResult.value(QStringLiteral("scale")).toDouble() > 1.25);

    inspected = false;
    zoomResult.clear();
    view->page()->runJavaScript(
        QStringLiteral(
            "(()=>{const overlay=document.querySelector("
            "'.markdown-image-overlay');"
            "overlay.querySelector('[data-image-action=\"fit\"]').click();"
            "const fitted=Number(overlay.querySelector('img')"
            ".dataset.zoomScale);"
            "overlay.querySelector('[data-image-action=\"zoom-out\"]')"
            ".click();"
            "const image=overlay.querySelector('img');"
            "const level=overlay.querySelector('.markdown-image-zoom-level')"
            ".textContent;"
            "const reduced=Number(image.dataset.zoomScale);"
            "overlay.querySelector('.markdown-image-close').click();"
            "return {fitted:fitted,reduced:reduced,level:level,"
            "open:overlay.classList.contains('is-open'),"
            "hidden:overlay.getAttribute('aria-hidden')};})()"),
        [&inspected, &zoomResult](const QVariant& value) {
            zoomResult = value.toMap();
            inspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(inspected, 3000);
    QCOMPARE(
        zoomResult.value(QStringLiteral("fitted")).toDouble(), 1.0);
    QVERIFY(qAbs(
        zoomResult.value(QStringLiteral("reduced")).toDouble() - 0.8)
        < 0.001);
    QCOMPARE(
        zoomResult.value(QStringLiteral("level")).toString(),
        QStringLiteral("80%"));
    QCOMPARE(
        zoomResult.value(QStringLiteral("open")).toBool(), false);
    QCOMPARE(
        zoomResult.value(QStringLiteral("hidden")).toString(),
        QStringLiteral("true"));
}

void MarkdownEditorComponentsTest::
    insertsClipboardImageWithoutHijackingRichText()
{
    ClipboardImageTextEdit editor;
    QSignalSpy imageSpy(
        &editor, &MarkdownTextEdit::imagePasteRequested);

    QImage image(6, 4, QImage::Format_ARGB32);
    image.fill(Qt::magenta);
    QMimeData imageOnly;
    imageOnly.setImageData(image);
    editor.insertFromMimeData(&imageOnly);
    QCOMPARE(imageSpy.count(), 1);
    QCOMPARE(
        qvariant_cast<QImage>(
            imageSpy.takeFirst().at(0)).size(),
        QSize(6, 4));
    QVERIFY(editor.toPlainText().isEmpty());

    QMimeData richContent;
    richContent.setText(QStringLiteral("plain clipboard text"));
    richContent.setHtml(
        QStringLiteral("<b>rich clipboard text</b>"));
    richContent.setImageData(image);
    editor.insertFromMimeData(&richContent);
    QCOMPARE(imageSpy.count(), 0);
    QCOMPARE(
        editor.toPlainText(),
        QStringLiteral("plain clipboard text"));
}

void MarkdownEditorComponentsTest::
    opensTableEditorFromPreviewDoubleClick()
{
    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.resize(720, 520);
    parent.show();
    MarkdownRuntime runtime(
        QCoreApplication::applicationDirPath());
    WebPreviewController preview(&runtime, &parent);
    auto* view = qobject_cast<QWebEngineView*>(preview.view());
    QVERIFY(view);
    view->setGeometry(parent.rect());
    view->show();
    QSignalSpy readySpy(
        &preview, &WebPreviewController::ready);
    QSignalSpy tableSpy(
        &preview, &WebPreviewController::tableEditorRequested);
    preview.renderHtmlDocument(
        PreviewDocumentBuilder::webDocument(
            QStringLiteral(
                "<table><tbody><tr><td>Cell</td></tr></tbody></table>")),
        QUrl(QStringLiteral("qrc:/markdown-editor/")));
    QTRY_VERIFY_WITH_TIMEOUT(readySpy.count() > 0, 8000);
    bool dispatched = false;
    view->page()->runJavaScript(
        QStringLiteral(
            "(()=>{const table=document.querySelector('table');"
            "if(!table)return false;"
            "table.dispatchEvent(new MouseEvent('dblclick',"
            " {bubbles:true,cancelable:true}));"
            "return true;})()"),
        [&dispatched](const QVariant& value) {
            dispatched = value.toBool();
        });
    QTRY_VERIFY_WITH_TIMEOUT(dispatched, 3000);
    QTRY_COMPARE_WITH_TIMEOUT(tableSpy.count(), 1, 3000);
    QCOMPARE(tableSpy.takeFirst().at(0).toInt(), 0);
}

void MarkdownEditorComponentsTest::loadsBuiltInWebExtension()
{
    Nebula::Extensions::Runtime runtime(
        QStringLiteral(":/markdown-editor/resources/extensions"),
        QString(), QString(), QString());
    QVERIFY(runtime.refresh());
    const Nebula::Extensions::Extension* extension =
        runtime.find(QStringLiteral("nebula-canvas"));
    QVERIFY(extension);
    QCOMPARE(extension->name, QStringLiteral("Nebula Canvas"));
    QVERIFY(extension->enabled);
    QVERIFY(runtime.entryUrl(extension->id).isValid());

    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());
    WebExtensionPage page(
        extension->id,
        extension->name,
        runtime.entryUrl(extension->id),
        extension->directory,
        dataDirectory.path(),
        extension->permissions);
    page.resize(720, 480);
    page.setAttribute(Qt::WA_DontShowOnScreen, true);
    page.show();
    auto* view = page.findChild<QWebEngineView*>(
        QStringLiteral("ExtensionWebView"));
    QVERIFY(view);
    QSignalSpy loaded(view, &QWebEngineView::loadFinished);
    if (loaded.isEmpty()) {
        QTRY_VERIFY_WITH_TIMEOUT(loaded.count() > 0, 5000);
    }
    QVERIFY(loaded.takeLast().at(0).toBool());

    bool inspected = false;
    QString title;
    view->page()->runJavaScript(
        QStringLiteral("document.title"),
        [&inspected, &title](const QVariant& value) {
            title = value.toString();
            inspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(inspected, 3000);
    QCOMPARE(title, QStringLiteral("Nebula Canvas"));

    bool bridgeReady = false;
    for (int attempt = 0; attempt < 20 && !bridgeReady; ++attempt) {
        bool bridgeInspected = false;
        bool bridgePresent = false;
        view->page()->runJavaScript(
            QStringLiteral(
                "Boolean(window.nebula"
                " && typeof window.nebula.saveFile === 'function')"),
            [&bridgeInspected, &bridgePresent](
                const QVariant& value) {
                bridgePresent = value.toBool();
                bridgeInspected = true;
            });
        QTRY_VERIFY_WITH_TIMEOUT(bridgeInspected, 1000);
        bridgeReady = bridgePresent;
        if (!bridgeReady) {
            QTest::qWait(50);
        }
    }
    QVERIFY(bridgeReady);
}

void MarkdownEditorComponentsTest::loadsOfficialExcalidrawExtension()
{
    const QString extensionDirectory =
        QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral(
            "/plugins/extensions/nebula-excalidraw/dist");
    QVERIFY(QFileInfo::exists(
        extensionDirectory + QStringLiteral("/manifest.json")));
    Nebula::Extensions::Runtime runtime(
        extensionDirectory,
        QString(), QString(), QString());
    QVERIFY(runtime.refresh());
    const Nebula::Extensions::Extension* extension =
        runtime.find(QStringLiteral("nebula-excalidraw"));
    QVERIFY(extension);
    QCOMPARE(extension->version, QStringLiteral("0.18.1"));
    QCOMPARE(extension->fileTypes.size(), 1);
    QCOMPARE(
        extension->fileTypes.at(0).extension,
        QStringLiteral("excalidraw"));

    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());
    QTemporaryDir sceneDirectory;
    QVERIFY(sceneDirectory.isValid());
    const QString scenePath = sceneDirectory.filePath(
        QStringLiteral("opened.excalidraw"));
    QFile sceneFile(scenePath);
    QVERIFY(sceneFile.open(QIODevice::WriteOnly | QIODevice::Text));
    sceneFile.write(
        "{\"type\":\"excalidraw\",\"version\":2,"
        "\"elements\":[],\"appState\":{},\"files\":{}}");
    sceneFile.close();
    WebExtensionPage page(
        extension->id,
        extension->name,
        runtime.entryUrl(extension->id),
        extension->directory,
        dataDirectory.path(),
        extension->permissions,
        nullptr,
        QUrl::fromLocalFile(scenePath),
        QStringLiteral("opened.excalidraw"));
    page.resize(1024, 720);
    page.setAttribute(Qt::WA_DontShowOnScreen, true);
    page.show();
    auto* view = page.findChild<QWebEngineView*>(
        QStringLiteral("ExtensionWebView"));
    QVERIFY(view);
    QSignalSpy loaded(view, &QWebEngineView::loadFinished);
    QTRY_VERIFY_WITH_TIMEOUT(loaded.count() > 0, 10000);
    QVERIFY(loaded.takeLast().at(0).toBool());

    bool pathInspected = false;
    QString assetPath;
    view->page()->runJavaScript(
        QStringLiteral("window.location.href + '|' + window.EXCALIDRAW_ASSET_PATH"),
        [&pathInspected, &assetPath](const QVariant& value) {
            assetPath = value.toString();
            pathInspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(pathInspected, 1000);
    QVERIFY2(
        assetPath.contains(QStringLiteral("nebula-extension://")),
        qPrintable(assetPath));
    bool mounted = false;
    for (int attempt = 0; attempt < 40 && !mounted; ++attempt) {
        bool inspected = false;
        bool present = false;
        view->page()->runJavaScript(
            QStringLiteral(
                "Boolean(document.querySelector('.excalidraw')"
                " && window.nebula)"),
            [&inspected, &present](const QVariant& value) {
                present = value.toBool();
                inspected = true;
            });
        QTRY_VERIFY_WITH_TIMEOUT(inspected, 1000);
        mounted = present;
        if (!mounted) {
            QTest::qWait(100);
        }
    }
    QVERIFY(mounted);
    QVERIFY(waitForWebCondition(
        view,
        QStringLiteral(
            "document.querySelector('.status')?.innerText"
            ".includes('已打开 opened.excalidraw')"),
        5000));
}

void MarkdownEditorComponentsTest::loadsOfficialOfficePreviewExtension()
{
    const QString extensionDirectory =
        QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral(
            "/plugins/extensions/nebula-office/dist");
    QVERIFY(QFileInfo::exists(
        extensionDirectory + QStringLiteral("/manifest.json")));
    Nebula::Extensions::Runtime runtime(
        extensionDirectory,
        QString(), QString(), QString());
    QVERIFY(runtime.refresh());
    const Nebula::Extensions::Extension* extension =
        runtime.find(QStringLiteral("nebula-office"));
    QVERIFY(extension);

    QTemporaryDir documentDirectory;
    QVERIFY(documentDirectory.isValid());
    const QString csvPath =
        documentDirectory.filePath(QStringLiteral("sample.csv"));
    QFile csv(csvPath);
    QVERIFY(csv.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(csv.write("Name,Value\nAlpha,1\nBeta,2\n") > 0);
    csv.close();

    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());
    WebExtensionPage page(
        extension->id,
        extension->name,
        runtime.entryUrl(extension->id),
        extension->directory,
        dataDirectory.path(),
        extension->permissions,
        nullptr,
        QUrl::fromLocalFile(csvPath),
        QStringLiteral("sample.csv"));
    page.resize(960, 640);
    page.setAttribute(Qt::WA_DontShowOnScreen, true);
    page.show();
    auto* view = page.findChild<QWebEngineView*>(
        QStringLiteral("ExtensionWebView"));
    QVERIFY(view);
    QSignalSpy loaded(view, &QWebEngineView::loadFinished);
    QTRY_VERIFY_WITH_TIMEOUT(loaded.count() > 0, 8000);
    QVERIFY(loaded.takeLast().at(0).toBool());

    bool rendered = false;
    for (int attempt = 0; attempt < 50 && !rendered; ++attempt) {
        bool inspected = false;
        bool present = false;
        view->page()->runJavaScript(
            QStringLiteral(
                "Boolean(window.nebula"
                " && window.nebula.documentUrl"
                " && document.querySelectorAll("
                "'#sheetTable tbody tr').length >= 2)"),
            [&inspected, &present](const QVariant& value) {
                present = value.toBool();
                inspected = true;
            });
        QTRY_VERIFY_WITH_TIMEOUT(inspected, 1000);
        rendered = present;
        if (!rendered) {
            QTest::qWait(100);
        }
    }
    if (!rendered) {
        QString diagnostic;
        bool inspected = false;
        view->page()->runJavaScript(
            QStringLiteral(
                "JSON.stringify({"
                "text:document.body.innerText.slice(0,500),"
                "size:window.nebula?.documentSize,"
                "rows:document.querySelectorAll("
                "'#sheetTable tbody tr').length})"),
            [&diagnostic, &inspected](const QVariant& value) {
                diagnostic = value.toString();
                inspected = true;
            });
        QTRY_VERIFY_WITH_TIMEOUT(inspected, 1000);
        QVERIFY2(rendered, qPrintable(diagnostic));
    }
}

void MarkdownEditorComponentsTest::loadsOfficeWordDocument()
{
    const QString extensionDirectory =
        QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral(
            "/plugins/extensions/nebula-office/dist");
    const QString documentPath =
        QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral("/tests/fixtures/office/sample.docx");
    QVERIFY(QFileInfo::exists(documentPath));
    Nebula::Extensions::Runtime runtime(
        extensionDirectory,
        QString(), QString(), QString());
    QVERIFY(runtime.refresh());
    const Nebula::Extensions::Extension* extension =
        runtime.find(QStringLiteral("nebula-office"));
    QVERIFY(extension);

    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());
    WebExtensionPage page(
        extension->id,
        extension->name,
        runtime.entryUrl(extension->id),
        extension->directory,
        dataDirectory.path(),
        extension->permissions,
        nullptr,
        QUrl::fromLocalFile(documentPath),
        QStringLiteral("sample.docx"));
    page.resize(960, 640);
    page.setAttribute(Qt::WA_DontShowOnScreen, true);
    page.show();
    auto* view = page.findChild<QWebEngineView*>(
        QStringLiteral("ExtensionWebView"));
    QVERIFY(view);
    QVERIFY(waitForWebCondition(
        view,
        QStringLiteral(
            "Boolean(document.querySelector('#docx .document-wrapper')"
            " && document.querySelector('#docx').innerText"
            ".includes('Hello Word from Nebula'))"),
        10000));
}

void MarkdownEditorComponentsTest::loadsOfficeSpreadsheetDocument()
{
    const QString extensionDirectory =
        QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral(
            "/plugins/extensions/nebula-office/dist");
    const QString documentPath =
        QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral("/tests/fixtures/office/sample.xlsx");
    QVERIFY(QFileInfo::exists(documentPath));
    Nebula::Extensions::Runtime runtime(
        extensionDirectory,
        QString(), QString(), QString());
    QVERIFY(runtime.refresh());
    const Nebula::Extensions::Extension* extension =
        runtime.find(QStringLiteral("nebula-office"));
    QVERIFY(extension);

    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());
    WebExtensionPage page(
        extension->id,
        extension->name,
        runtime.entryUrl(extension->id),
        extension->directory,
        dataDirectory.path(),
        extension->permissions,
        nullptr,
        QUrl::fromLocalFile(documentPath),
        QStringLiteral("sample.xlsx"));
    page.resize(960, 640);
    page.setAttribute(Qt::WA_DontShowOnScreen, true);
    page.show();
    auto* view = page.findChild<QWebEngineView*>(
        QStringLiteral("ExtensionWebView"));
    QVERIFY(view);
    QVERIFY(waitForWebCondition(
        view,
        QStringLiteral(
            "Boolean(document.querySelectorAll("
            "'#sheetTable tbody tr').length >= 3"
            " && document.getElementById('sheetTable').innerText"
            ".includes('Alpha'))"),
        10000));
}

void MarkdownEditorComponentsTest::
    controlsExtensionStorageAndReplacement()
{
    QTemporaryDir storageDirectory;
    QVERIFY(storageDirectory.isValid());
    ExtensionBridge bridge({
        QStringLiteral("plugin.storage"),
        QStringLiteral("document.replace")
    });
    bridge.setStorageDirectory(storageDirectory.path());

    QSignalSpy changedSpy(
        &bridge, &ExtensionBridge::storageChanged);
    bridge.writeStorage(
        QStringLiteral("state.json"),
        QString::fromLatin1(
            QByteArrayLiteral("{\"value\":42}").toBase64()));
    QTRY_COMPARE_WITH_TIMEOUT(changedSpy.count(), 1, 1000);
    QVERIFY(changedSpy.takeFirst().at(1).toBool());
    QVERIFY(QFileInfo::exists(
        storageDirectory.filePath(QStringLiteral("state.json"))));

    QSignalSpy readSpy(
        &bridge, &ExtensionBridge::storageReadFinished);
    bridge.readStorage(
        QStringLiteral("read-1"),
        QStringLiteral("state.json"));
    QTRY_COMPARE_WITH_TIMEOUT(readSpy.count(), 1, 1000);
    const QList<QVariant> readResult = readSpy.takeFirst();
    QVERIFY(readResult.at(2).toString().isEmpty());
    QCOMPARE(
        QByteArray::fromBase64(
            readResult.at(1).toString().toLatin1()),
        QByteArrayLiteral("{\"value\":42}"));

    QSignalSpy replaceSpy(
        &bridge,
        &ExtensionBridge::documentReplacementRequested);
    bridge.replaceDocumentRange(
        2, 7, QString(64, QLatin1Char('a')), "replacement");
    QTRY_COMPARE_WITH_TIMEOUT(replaceSpy.count(), 1, 1000);
    const QList<QVariant> replacement = replaceSpy.takeFirst();
    QCOMPARE(replacement.at(0).toInt(), 2);
    QCOMPARE(replacement.at(1).toInt(), 7);
    QCOMPARE(
        replacement.at(3).toString(),
        QStringLiteral("replacement"));
}

void MarkdownEditorComponentsTest::
    loadsMarkdownProductivityPlugins()
{
    Nebula::Extensions::Runtime runtime{
        QString(), QString(), QString(), QString()};
    for (const QString& id : {
             QStringLiteral("nebula-mermaid"),
             QStringLiteral("nebula-table"),
             QStringLiteral("nebula-markmap"),
             QStringLiteral("nebula-kanban")}) {
        runtime.addBuiltInDirectory(
            QStringLiteral(TEST_SOURCE_DIR)
            + QStringLiteral("/plugins/extensions/")
            + id + QStringLiteral("/dist"));
    }
    QVERIFY(runtime.refresh());

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto checkPlugin =
        [&](const QString& id,
            const QString& fileName,
            const QString& content,
            const QString& condition,
            int anchorPosition = -1) {
            const QString documentPath =
                directory.filePath(fileName);
            QFile file(documentPath);
            if (!file.open(
                    QIODevice::WriteOnly
                    | QIODevice::Truncate
                    | QIODevice::Text)) {
                return false;
            }
            file.write(content.toUtf8());
            file.close();
            const Nebula::Extensions::Extension* extension =
                runtime.find(id);
            if (!extension) {
                return false;
            }
            QTemporaryDir dataDirectory;
            if (!dataDirectory.isValid()) {
                return false;
            }
            WebExtensionPage page(
                extension->id,
                extension->name,
                runtime.entryUrl(extension->id),
                extension->directory,
                dataDirectory.path(),
                extension->permissions,
                nullptr,
                QUrl::fromLocalFile(documentPath),
                fileName,
                QString(),
                anchorPosition);
            page.resize(960, 640);
            page.setAttribute(Qt::WA_DontShowOnScreen, true);
            page.show();
            auto* view = page.findChild<QWebEngineView*>(
                QStringLiteral("ExtensionWebView"));
            const bool passed = view
                && waitForWebCondition(view, condition, 12000);
            if (!passed && view) {
                bool inspected = false;
                QString diagnostic;
                view->page()->runJavaScript(
                    QStringLiteral(
                        "JSON.stringify({"
                        "text:document.body.innerText.slice(0,600),"
                        "html:document.body.innerHTML.slice(0,600),"
                        "anchor:window.nebula?.documentAnchorPosition,"
                        "firstInput:document.querySelector("
                        "'#grid input')?.value})"),
                    [&inspected, &diagnostic](
                        const QVariant& value) {
                        diagnostic = value.toString();
                        inspected = true;
                    });
                QElapsedTimer timer;
                timer.start();
                while (!inspected && timer.elapsed() < 1000) {
                    QTest::qWait(10);
                }
                qInfo().noquote() << id << diagnostic;
            }
            return passed;
        };

    QVERIFY(checkPlugin(
        QStringLiteral("nebula-mermaid"),
        QStringLiteral("diagram.mmd"),
        QStringLiteral(
            "flowchart LR\n A --> B\n"),
        QStringLiteral(
            "Boolean(document.querySelector('#preview svg'))")));
    QVERIFY(checkPlugin(
        QStringLiteral("nebula-table"),
        QStringLiteral("table.md"),
        QStringLiteral(
            "| First | Value |\n| --- | --- |\n| Alpha | 1 |\n\n"
            "| Second | Value |\n| --- | --- |\n| Beta | 2 |\n"),
        QStringLiteral(
            "Boolean(document.querySelector('#grid input')"
            " && document.querySelector('#grid input').value"
            " === 'Second')"),
        48));
    QVERIFY(checkPlugin(
        QStringLiteral("nebula-markmap"),
        QStringLiteral("outline.md"),
        QStringLiteral("# Root\n## Branch\n### Leaf\n"),
        QStringLiteral(
            "Boolean(document.querySelector('#mindmap g'))")));
    QVERIFY(checkPlugin(
        QStringLiteral("nebula-kanban"),
        QStringLiteral("tasks.md"),
        QStringLiteral(
            "## 待处理\n- [ ] First\n\n"
            "## 进行中\n- [>] Second\n\n"
            "## 已完成\n- [x] Third\n"),
        QStringLiteral(
            "document.querySelectorAll('.card').length >= 3"
            " && document.body.innerText.includes('Second')")));
}

void MarkdownEditorComponentsTest::loadsNewOfficialWebExtensions()
{
    Nebula::Extensions::Runtime runtime{
        QString(), QString(), QString(), QString()};
    const QStringList ids = {
        QStringLiteral("nebula-marp"),
        QStringLiteral("nebula-image"),
        QStringLiteral("nebula-calendar"),
        QStringLiteral("nebula-structured"),
        QStringLiteral("nebula-data-explorer"),
        QStringLiteral("nebula-git")
    };
    for (const QString& id : ids) {
        runtime.addBuiltInDirectory(
            QStringLiteral(TEST_SOURCE_DIR)
            + QStringLiteral("/plugins/extensions/")
            + id + QStringLiteral("/dist"));
    }
    QVERIFY(runtime.refresh());
    const auto checkPlugin =
        [&runtime](const QString& id,
                   const QString& condition) {
            const Nebula::Extensions::Extension* extension =
                runtime.find(id);
            if (!extension) {
                return false;
            }
            QTemporaryDir dataDirectory;
            if (!dataDirectory.isValid()) {
                return false;
            }
            WebExtensionPage page(
                extension->id,
                extension->name,
                runtime.entryUrl(extension->id),
                extension->directory,
                dataDirectory.path(),
                extension->permissions);
            page.resize(960, 640);
            page.setAttribute(Qt::WA_DontShowOnScreen, true);
            page.show();
            auto* view = page.findChild<QWebEngineView*>(
                QStringLiteral("ExtensionWebView"));
            const bool passed = view
                && waitForWebCondition(view, condition, 15000);
            if (!passed && view) {
                bool inspected = false;
                QString diagnostic;
                view->page()->runJavaScript(
                    QStringLiteral(
                        "JSON.stringify({"
                        "text:document.body?.innerText.slice(0,800),"
                        "ready:document.readyState})"),
                    [&inspected, &diagnostic](
                        const QVariant& value) {
                        diagnostic = value.toString();
                        inspected = true;
                    });
                QElapsedTimer timer;
                timer.start();
                while (!inspected && timer.elapsed() < 1200) {
                    QTest::qWait(10);
                }
                qInfo().noquote() << id << diagnostic;
            }
            return passed;
        };

    QVERIFY(checkPlugin(
        QStringLiteral("nebula-marp"),
        QStringLiteral(
            "document.querySelectorAll('#preview section').length >= 2")));
    QVERIFY(checkPlugin(
        QStringLiteral("nebula-image"),
        QStringLiteral(
            "Boolean(document.querySelector('#empty'))"
            " && document.body.innerText.includes('打开图片')")));
    QVERIFY(checkPlugin(
        QStringLiteral("nebula-calendar"),
        QStringLiteral(
            "document.querySelectorAll('#days .day').length === 42")));
    QVERIFY(checkPlugin(
        QStringLiteral("nebula-structured"),
        QStringLiteral(
            "Boolean(document.querySelector('#tree .node'))"
            " && document.getElementById('status').innerText"
            ".includes('成功')")));
    QVERIFY(checkPlugin(
        QStringLiteral("nebula-data-explorer"),
        QStringLiteral(
            "Boolean(document.querySelector('#dataTable'))"
            " && document.body.innerText.includes('Data Explorer')")));
    QVERIFY(checkPlugin(
        QStringLiteral("nebula-git"),
        QStringLiteral(
            "document.getElementById('status').innerText"
            ".includes('尚未保存')")));
}

void MarkdownEditorComponentsTest::loadsSqliteViewerExtension()
{
    const QString extensionDirectory =
        QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral(
            "/plugins/extensions/nebula-sqlite/dist");
    const QString documentPath =
        QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral("/tests/fixtures/office/sample.sqlite");
    QVERIFY(QFileInfo::exists(documentPath));
    Nebula::Extensions::Runtime runtime(
        extensionDirectory,
        QString(), QString(), QString());
    QVERIFY(runtime.refresh());
    const Nebula::Extensions::Extension* extension =
        runtime.find(QStringLiteral("nebula-sqlite"));
    QVERIFY(extension);
    QCOMPARE(extension->fileTypes.size(), 3);

    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());
    WebExtensionPage page(
        extension->id,
        extension->name,
        runtime.entryUrl(extension->id),
        extension->directory,
        dataDirectory.path(),
        extension->permissions,
        nullptr,
        QUrl::fromLocalFile(documentPath),
        QStringLiteral("sample.sqlite"));
    page.resize(960, 640);
    page.setAttribute(Qt::WA_DontShowOnScreen, true);
    page.show();
    auto* view = page.findChild<QWebEngineView*>(
        QStringLiteral("ExtensionWebView"));
    QVERIFY(view);
    QVERIFY(waitForWebCondition(
        view,
        QStringLiteral(
            "Boolean(document.querySelector('.object-button')"
            " && document.getElementById('result').innerText"
            ".includes('Nebula'))"),
        12000));
    view->page()->runJavaScript(
        QStringLiteral(
            "document.getElementById('query').value ="
            " 'DELETE FROM projects';"
            "document.getElementById('queryForm').dispatchEvent("
            " new Event('submit',"
            " {bubbles:true,cancelable:true}));"));
    QVERIFY(waitForWebCondition(
        view,
        QStringLiteral(
            "document.getElementById('status').innerText"
            ".includes('仅允许')"),
        2000));
}

void MarkdownEditorComponentsTest::listsBuiltInWebExtensionForOpen()
{
    Nebula::Extensions::Runtime runtime(
        QStringLiteral(":/markdown-editor/resources/extensions"),
        QString(), QString(), QString());
    runtime.addBuiltInDirectory(
        QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral(
            "/plugins/extensions/nebula-excalidraw/dist"));
    runtime.addBuiltInDirectory(
        QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral(
            "/plugins/extensions/nebula-office/dist"));
    const QStringList officialExtensions = {
        QStringLiteral("nebula-mermaid"),
        QStringLiteral("nebula-table"),
        QStringLiteral("nebula-markmap"),
        QStringLiteral("nebula-kanban"),
        QStringLiteral("nebula-sqlite"),
        QStringLiteral("nebula-marp"),
        QStringLiteral("nebula-image"),
        QStringLiteral("nebula-calendar"),
        QStringLiteral("nebula-structured"),
        QStringLiteral("nebula-data-explorer"),
        QStringLiteral("nebula-git")
    };
    for (const QString& id : officialExtensions) {
        runtime.addBuiltInDirectory(
            QStringLiteral(TEST_SOURCE_DIR)
            + QStringLiteral("/plugins/extensions/")
            + id + QStringLiteral("/dist"));
    }
    Nebula::Extensions::MarketClient market(&runtime);
    ExtensionMarketPage page(&runtime, &market);
    page.setAttribute(Qt::WA_DontShowOnScreen, true);
    page.show();

    auto* list = page.findChild<QListWidget*>(
        QStringLiteral("ExtensionMarketList"));
    QVERIFY(list);
    QTRY_VERIFY_WITH_TIMEOUT(list->count() >= 14, 1000);
    QListWidgetItem* canvasItem = nullptr;
    for (int index = 0; index < list->count(); ++index) {
        QListWidgetItem* item = list->item(index);
        if (item->data(Qt::UserRole).toString()
            == QStringLiteral("nebula-canvas")) {
            canvasItem = item;
            break;
        }
    }
    QVERIFY(canvasItem);
    list->setCurrentItem(canvasItem);

    auto* openButton = page.findChild<QPushButton*>(
        QStringLiteral("ExtensionOpenButton"));
    QVERIFY(openButton);
    QVERIFY(openButton->isEnabled());
    QSignalSpy openSpy(
        &page, &ExtensionMarketPage::openExtensionRequested);
    openButton->click();
    QCOMPARE(openSpy.count(), 1);
    QCOMPARE(
        openSpy.takeFirst().at(0).toString(),
        QStringLiteral("nebula-canvas"));

    bool foundExcalidraw = false;
    for (int index = 0; index < list->count(); ++index) {
        if (list->item(index)->data(Qt::UserRole).toString()
            == QStringLiteral("nebula-excalidraw")) {
            foundExcalidraw = true;
            break;
        }
    }
    QVERIFY(foundExcalidraw);
    bool foundOffice = false;
    for (int index = 0; index < list->count(); ++index) {
        if (list->item(index)->data(Qt::UserRole).toString()
            == QStringLiteral("nebula-office")) {
            foundOffice = true;
            break;
        }
    }
    QVERIFY(foundOffice);
    for (const QString& id : officialExtensions) {
        bool found = false;
        for (int index = 0; index < list->count(); ++index) {
            if (list->item(index)->data(Qt::UserRole).toString()
                == id) {
                found = true;
                break;
            }
        }
        QVERIFY2(found, qPrintable(id));
    }
}

void MarkdownEditorComponentsTest::readsSafeGitHistory()
{
    QProcess version;
    version.start(QStringLiteral("git"), {QStringLiteral("--version")});
    if (!version.waitForFinished(3000)
        || version.exitCode() != 0) {
        QSKIP("Git executable is not available");
    }

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString documentPath =
        directory.filePath(QStringLiteral("note.md"));
    QFile document(documentPath);
    QVERIFY(document.open(QIODevice::WriteOnly));
    document.write("# Initial\n");
    document.close();

    const auto runGit = [&directory](const QStringList& arguments) {
        QProcess process;
        process.setWorkingDirectory(directory.path());
        QProcessEnvironment environment =
            QProcessEnvironment::systemEnvironment();
        for (const QString& name : environment.keys()) {
            if (name.startsWith(QStringLiteral("GIT_"))) {
                environment.remove(name);
            }
        }
        process.setProcessEnvironment(environment);
        process.start(QStringLiteral("git"), arguments);
        if (!process.waitForStarted(3000)
            || !process.waitForFinished(5000)) {
            return false;
        }
        return
            process.exitStatus() == QProcess::NormalExit
            && process.exitCode() == 0;
    };
    QVERIFY(runGit({QStringLiteral("init"), QStringLiteral("-q")}));
    QVERIFY(runGit({
        QStringLiteral("add"), QStringLiteral("--"),
        QStringLiteral("note.md")}));
    QVERIFY(runGit({
        QStringLiteral("-c"),
        QStringLiteral("user.name=Nebula Test"),
        QStringLiteral("-c"),
        QStringLiteral("user.email=nebula@example.invalid"),
        QStringLiteral("commit"), QStringLiteral("-q"),
        QStringLiteral("-m"), QStringLiteral("initial history")}));

    ExtensionBridge bridge({QStringLiteral("git.read")});
    bridge.setDocument(
        QUrl::fromLocalFile(documentPath).toString(),
        QStringLiteral("note.md"),
        documentPath);
    QSignalSpy finished(
        &bridge, &ExtensionBridge::gitOperationFinished);
    bridge.requestGitOperation(
        QStringLiteral("git-history-test"),
        QStringLiteral("history"),
        QStringLiteral("{\"limit\":10}"));
    QTRY_VERIFY_WITH_TIMEOUT(finished.count() == 1, 8000);
    const QList<QVariant> arguments = finished.takeFirst();
    QCOMPARE(
        arguments.at(0).toString(),
        QStringLiteral("git-history-test"));
    QVERIFY2(
        arguments.at(2).toString().isEmpty(),
        qPrintable(arguments.at(2).toString()));
    QVERIFY(
        arguments.at(1).toString().contains(
            QStringLiteral("initial history")));

    bridge.requestGitOperation(
        QStringLiteral("git-unsafe-test"),
        QStringLiteral("reset"),
        QStringLiteral("{}"));
    QTRY_VERIFY_WITH_TIMEOUT(finished.count() == 1, 3000);
    const QList<QVariant> rejected = finished.takeFirst();
    QCOMPARE(
        rejected.at(0).toString(),
        QStringLiteral("git-unsafe-test"));
    QVERIFY(!rejected.at(2).toString().isEmpty());
}

void MarkdownEditorComponentsTest::loadsPreviewThemeStyle()
{
    const PreviewStyle dark = PreviewThemeStyle::load(true);
    QVERIFY(dark.darkTheme);
    QVERIFY(dark.surface.isValid());
    QVERIFY(dark.background.isValid());
    QVERIFY(dark.text.isValid());
    QVERIFY(dark.accent.isValid());
    QVERIFY(!dark.sansFamily.isEmpty());
    QVERIFY(!dark.monoFamily.isEmpty());
    QVERIFY(dark.bodyPixelSize > 0);
    QVERIFY(dark.codePixelSize > 0);

    const PreviewStyle light = PreviewThemeStyle::load(false);
    QVERIFY(!light.darkTheme);
    QCOMPARE(light.text, dark.text);
    QCOMPARE(light.surface, dark.surface);

    PreviewStyle custom;
    custom.backgroundBase = QColor(QStringLiteral("#010203"));
    custom.background = QColor(QStringLiteral("#040506"));
    custom.surface = QColor(QStringLiteral("#070809"));
    custom.text = QColor(QStringLiteral("#0A0B0C"));
    custom.muted = QColor(QStringLiteral("#0D0E0F"));
    custom.accent = QColor(QStringLiteral("#101112"));
    custom.border = QColor(QStringLiteral("#131415"));
    custom.codeSurface = QColor(QStringLiteral("#161718"));
    custom.codeText = QColor(QStringLiteral("#191A1B"));
    custom.sansFamily = QStringLiteral("Theme Sans");
    custom.monoFamily = QStringLiteral("Theme Mono");
    custom.bodySize = QStringLiteral("11pt");
    custom.darkTheme = false;
    const QString css = PreviewWebTheme::css(custom);
    QVERIFY(css.contains(custom.text.name()));
    QVERIFY(css.contains(custom.accent.name()));
    QVERIFY(css.contains(custom.surface.name()));
    QVERIFY(css.contains(QStringLiteral("Theme Sans")));
    QVERIFY(css.contains(QStringLiteral("color-scheme:light")));

    PreviewStyle imageBackground = custom;
    imageBackground.backgroundImagePath =
        QStringLiteral(":/themes/backgrounds/test.svg");
    const QString imageCss =
        PreviewWebTheme::css(imageBackground);
    QVERIFY(imageCss.contains(QStringLiteral(
        "html,body{background-color:transparent!important;"
        "background-image:none!important;}")));
    QVERIFY(!imageCss.contains(QStringLiteral("test.svg")));
}

void MarkdownEditorComponentsTest::loadsEditorThemeStyle()
{
    const EditorThemeStyle style = EditorThemeStyle::load();
    QVERIFY(style.background.isValid());
    QVERIFY(style.text.isValid());
    QVERIFY(style.accent.isValid());
    QVERIFY(style.editorFont.pointSize() > 0);
    QVERIFY(style.stylesheet.contains(
        QStringLiteral("QMainWindow")));
    QVERIFY(!style.stylesheet.contains(
        QStringLiteral("@ROOT_BG@")));
    QVERIFY(!style.stylesheet.contains(
        QStringLiteral("@ACCENT@")));
    const QJsonObject liveTheme = style.liveEditorTheme();
    QCOMPARE(
        liveTheme.value(QStringLiteral("darkTheme")).toBool(),
        style.darkTheme);
    QCOMPARE(
        liveTheme.value(QStringLiteral("surface")).toString(),
        style.surface.name());
    QVERIFY(liveTheme.value(
        QStringLiteral("monoFamily")).toString().size() > 0);

    const EditorThemeStyle palette = EditorThemeStyle::loadPalette();
    QVERIFY(palette.stylesheet.isEmpty());
    QCOMPARE(palette.surface, style.surface);
    QCOMPARE(palette.text, style.text);
    QCOMPARE(palette.monoFamily, style.monoFamily);
}

void MarkdownEditorComponentsTest::stylesDockSeparators()
{
    QFile stylesheet(
        QStringLiteral(
            ":/markdown-editor/resources/editor.qss"));
    QVERIFY(stylesheet.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString css = QString::fromUtf8(stylesheet.readAll());
    QVERIFY(css.contains(
        QStringLiteral(
            "QMainWindow::separator { background: transparent; "
            "width: 1px; height: 0px; border: 0; }")));
    QVERIFY(css.contains(
        QStringLiteral(
            "QMainWindow::separator:hover { background: @ACCENT@; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QMainWindow#MarkdownEditorWindow"
        "[dockSeparatorHovered=\"true\"]::separator "
        "{ background: @ACCENT@; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QFrame#DockSeparatorHighlight "
        "{ background: @ACCENT@; border: 0; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QWidget#NotebookActionRow "
        "{ background: @CHROME_BG@; border: 0; }")));
    QVERIFY(css.contains(
        QStringLiteral(
            "QSplitter::handle:hover { background: @ACCENT@; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QSplitterHandle[nebulaSplitterHover=\"true\"] "
        "{ background: @ACCENT@; }")));
}

void MarkdownEditorComponentsTest::hidesDockTitleBars()
{
    QMainWindow window;
    auto* dock = new QDockWidget(QStringLiteral("Dock"), &window);
    dock->setObjectName(QStringLiteral("TestDock"));
    dock->setWidget(new QLabel(QStringLiteral("Content"), dock));

    hideDockTitleBar(dock);

    QWidget* titleBar = dock->titleBarWidget();
    QVERIFY(titleBar);
    QCOMPARE(
        titleBar->objectName(),
        QStringLiteral("HiddenDockTitleBar"));
    QCOMPARE(titleBar->minimumHeight(), 0);
    QCOMPARE(titleBar->maximumHeight(), 0);
    QVERIFY(titleBar->testAttribute(Qt::WA_TransparentForMouseEvents));

    window.addDockWidget(Qt::LeftDockWidgetArea, dock);
    window.resize(360, 240);
    window.show();
    QCoreApplication::processEvents();
    QCOMPARE(titleBar->height(), 0);
    QVERIFY(dock->widget()->isVisible());
}

void MarkdownEditorComponentsTest::animatesDockVisibilitySmoothly()
{
    QMainWindow window;
    window.resize(900, 600);
    window.setCentralWidget(new QLabel(
        QStringLiteral("Workspace"), &window));
    auto* dock = new QDockWidget(
        QStringLiteral("Inspector"), &window);
    dock->setMinimumWidth(220);
    dock->setWidget(new QLabel(
        QStringLiteral("Dock content"), dock));
    window.addDockWidget(Qt::RightDockWidgetArea, dock);
    auto* secondDock = new QDockWidget(
        QStringLiteral("Second inspector"), &window);
    secondDock->setMinimumWidth(220);
    secondDock->setWidget(new QLabel(
        QStringLiteral("Second dock content"), secondDock));
    window.addDockWidget(Qt::RightDockWidgetArea, secondDock);
    window.tabifyDockWidget(dock, secondDock);
    secondDock->hide();
    dock->raise();

    DockVisibilityAnimator animator(&window);
    window.show();
    QCoreApplication::processEvents();
    const int expandedWidth = dock->width();
    QVERIFY(expandedWidth >= 220);
    QVERIFY(animator.targetVisible(dock));
    const auto runningAnimation = [dock]() {
        for (QPropertyAnimation* animation :
             dock->findChildren<QPropertyAnimation*>(
                 QStringLiteral(
                     "NebulaDockVisibilityAnimation"))) {
            if (animation->state()
                == QAbstractAnimation::Running) {
                return animation;
            }
        }
        return static_cast<QPropertyAnimation*>(nullptr);
    };

    animator.setVisible(dock, false, true);
    QVERIFY(animator.isAnimating(dock));
    QPropertyAnimation* collapse = runningAnimation();
    QVERIFY(collapse);
    QVERIFY(collapse->duration() > 0);
    QVERIFY(collapse->duration() <= 100);
    collapse->setCurrentTime(collapse->duration() / 2);
    QVERIFY(dock->maximumWidth() > 0);
    QVERIFY(dock->maximumWidth() < expandedWidth);
    QTRY_VERIFY_WITH_TIMEOUT(
        !animator.isAnimating(dock), 1000);
    QVERIFY(dock->isHidden());
    QCOMPARE(dock->minimumWidth(), 220);
    QCOMPARE(dock->maximumWidth(), QWIDGETSIZE_MAX);

    animator.setVisible(dock, true, true);
    QVERIFY(animator.isAnimating(dock));
    QPropertyAnimation* expand = runningAnimation();
    QVERIFY(expand);
    QVERIFY(expand->duration() > 0);
    QVERIFY(expand->duration() <= 100);
    expand->setCurrentTime(expand->duration() / 2);
    QVERIFY(dock->isVisible());
    QVERIFY(dock->maximumWidth() > 0);
    QVERIFY(dock->maximumWidth() < expandedWidth);
    QTRY_VERIFY_WITH_TIMEOUT(
        !animator.isAnimating(dock), 1000);
    QCOMPARE(dock->width(), expandedWidth);
    QCOMPARE(dock->minimumWidth(), 220);
    QCOMPARE(dock->maximumWidth(), QWIDGETSIZE_MAX);

    // Reversing halfway through a close must continue from the current
    // geometry instead of snapping the dock open or closed.
    animator.setVisible(dock, false, true);
    QPropertyAnimation* interrupted = runningAnimation();
    QVERIFY(interrupted);
    interrupted->setCurrentTime(interrupted->duration() / 2);
    const int reversedFromWidth = dock->maximumWidth();
    QVERIFY(reversedFromWidth < expandedWidth);
    animator.setVisible(dock, true, true);
    QVERIFY(animator.isAnimating(dock));
    QTRY_VERIFY_WITH_TIMEOUT(
        !animator.isAnimating(dock), 1000);
    QVERIFY(dock->isVisible());
    QCOMPARE(dock->width(), expandedWidth);
}

void MarkdownEditorComponentsTest::stylesSelectionStates()
{
    QFile stylesheet(
        QStringLiteral(
            ":/markdown-editor/resources/editor.qss"));
    QVERIFY(stylesheet.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString css = QString::fromUtf8(stylesheet.readAll());
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#NotebookNavTitleButton:checked")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#SearchNavTitleButton:checked")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#AiNavTitleButton:checked")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#NotebookNavTitleButton:checked, "
        "QToolButton#SearchNavTitleButton:checked, "
        "QToolButton#AiNavTitleButton:checked, "
        "QToolButton#NotebookNavTitleButton:checked:hover, "
        "QToolButton#SearchNavTitleButton:checked:hover, "
        "QToolButton#AiNavTitleButton:checked:hover "
        "{ background: transparent; border-color: transparent; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#RightDockTitleBarButton:checked")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#NavigationPaneToggleButton:checked, "
        "QToolButton#RightDockTitleBarButton:checked, "
        "QToolButton#NavigationPaneToggleButton:checked:hover, "
        "QToolButton#RightDockTitleBarButton:checked:hover "
        "{ background: transparent; border-color: transparent; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#OpenDocumentsTitleBarButton:checked, "
        "QToolButton#OpenDocumentsTitleBarButton:checked:hover "
        "{ background: transparent; border-color: transparent; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#NewDocumentTitleBarButton")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#NewDocumentTitleBarButton:hover")));
    QVERIFY(css.contains(QStringLiteral(
        "QWidget#ViewModeSwitcher { background: @HOVER@; "
        "border: 1px solid @BORDER@; border-radius: 8px; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton[viewModeButton=\"true\"]:checked, "
        "QToolButton[viewModeButton=\"true\"]:checked:hover "
        "{ background: @RAISED@; border: 1px solid @BORDER@; "
        "color: @ACCENT@; }")));
    QVERIFY(!css.contains(QStringLiteral(
        "QToolButton#DevToolsToolbarButton")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#OutlineTitleBarButton:checked")));
    QVERIFY(css.contains(QStringLiteral(
        "QTabBar#DocumentTabs { background: transparent; border: 0; }")));
    QVERIFY(!css.contains(QStringLiteral(
        "QTabBar#DocumentTabs::tab")));
    QVERIFY(!css.contains(
        QStringLiteral("TitleBarSeparatorLine")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#DocumentTabsNewButton { background: transparent; "
        "border: 1px solid transparent; border-radius: 5px; padding: 0; "
        "min-width: 34px; max-width: 34px; min-height: 34px; "
        "max-height: 34px; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolBar#FileToolBar { background: @CHROME_BG@; border: 0; "
        "border-bottom: 0; spacing: 0; padding: 0 2px; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QWidget#StatusActionBar, QWidget#StatusRightActionBar "
        "{ background: transparent; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#SecondaryDocumentTabsOverflowButton")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#SecondaryMoreOptionsToolbarButton")));
    QVERIFY(css.contains(QStringLiteral(
        "QLabel#StatusMessageLabel { color: @MUTED@; "
        "padding: 0 7px; }")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#StatusSettingsButton")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#RelationshipGraphTitleBarButton")));
    QVERIFY(css.contains(QStringLiteral(
        "QToolButton#ThemeMenuButton:pressed")));
    QVERIFY(!css.contains(QStringLiteral(
        "NavigationActivityBar")));
    QVERIFY(css.contains(QStringLiteral(
        "QDockWidget#NotebookDock, QDockWidget#AIConversationDock "
        "{ border-left: 0; }")));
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
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("report.docx")),
        DocumentWorkspace::Type::OfficeDocument);
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("budget.xlsx")),
        DocumentWorkspace::Type::OfficeDocument);
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("table.csv")),
        DocumentWorkspace::Type::OfficeDocument);
    QVERIFY(!DocumentTypes::isEditable(
        DocumentWorkspace::Type::OfficeDocument));
    QVERIFY(DocumentTypes::isReadOnlyFile(
        DocumentWorkspace::Type::OfficeDocument));
    QVERIFY(DocumentTypes::fileFilter().contains(
        QStringLiteral("*.docx")));
    QVERIFY(DocumentTypes::fileFilter().contains(
        QStringLiteral("*.xlsx")));
    DocumentTypes::registerPluginFileTypes(
        {QStringLiteral("mmd")});
    QCOMPARE(
        DocumentTypes::fromPath(QStringLiteral("diagram.mmd")),
        DocumentWorkspace::Type::PluginDocument);
    QVERIFY(DocumentTypes::isSupportedExtension(
        QStringLiteral("diagram.mmd")));
    QVERIFY(DocumentTypes::fileFilter().contains(
        QStringLiteral("*.mmd")));
    DocumentTypes::registerPluginFileTypes({});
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

void MarkdownEditorComponentsTest::filtersDroppedDocumentPaths()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString markdownPath =
        directory.filePath(QStringLiteral("note.md"));
    const QString textPath =
        directory.filePath(QStringLiteral("note.txt"));
    const QString unsupportedPath =
        directory.filePath(QStringLiteral("archive.bin"));
    for (const QString& path :
         {markdownPath, textPath, unsupportedPath}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("test");
    }

    QMimeData mimeData;
    mimeData.setUrls({
        QUrl::fromLocalFile(markdownPath),
        QUrl::fromLocalFile(textPath),
        QUrl::fromLocalFile(unsupportedPath),
        QUrl(QStringLiteral("https://example.com/remote.md"))
    });
    const QStringList paths =
        DocumentDropTarget::supportedFilePaths(&mimeData);
    QCOMPARE(paths.size(), 2);
    QCOMPARE(
        QFileInfo(paths.at(0)).absoluteFilePath(),
        QFileInfo(markdownPath).absoluteFilePath());
    QCOMPARE(
        QFileInfo(paths.at(1)).absoluteFilePath(),
        QFileInfo(textPath).absoluteFilePath());
    QVERIFY(DocumentDropTarget::supportedFilePaths(nullptr).isEmpty());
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
    QCOMPARE(
        editor.view()->zoomFactor(),
        ContentZoom::kDefaultFactor);
    editor.widget()->setGeometry(parent.rect());
    editor.widget()->show();
    QSignalSpy ready(
        &editor, &WebEngineMarkdownEditor::ready);
    QSignalSpy changed(
        &editor, &WebEngineMarkdownEditor::textChanged);
    QSignalSpy history(
        &editor, &WebEngineMarkdownEditor::historyChanged);
    QSignalSpy selection(
        &editor, &WebEngineMarkdownEditor::selectionChanged);
    editor.setDocument(
        QStringLiteral("tab-a"),
        QStringLiteral("# Live\n\n**bold** and *italic*"),
        QUrl::fromLocalFile(QDir::tempPath()),
        QJsonObject());
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 15000);
    QTest::qWait(250);
    selection.clear();
    editor.view()->page()->runJavaScript(QStringLiteral(
        "document.querySelector('.cm-content').cmTile.view.dispatch({"
        "selection:{anchor:0,head:4}});"));
    QTRY_VERIFY_WITH_TIMEOUT(selection.count() > 0, 3000);
    editor.view()->page()->runJavaScript(QStringLiteral(
        "document.querySelector('.cm-content').cmTile.view.dispatch({"
        "selection:{anchor:0}});"));
    QTest::qWait(50);
    changed.clear();
    history.clear();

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
        "window.NebulaCodeMirror.applyCommand('bold');"));
    QTRY_VERIFY_WITH_TIMEOUT(changed.count() > 0, 3000);
    const QList<QVariant> changeEvent = changed.takeFirst();
    QCOMPARE(
        changeEvent.at(0).toString(),
        QStringLiteral("tab-a"));
    QVERIFY(changeEvent.at(1).toString()
        .contains(QStringLiteral("**粗体**")));
    QTRY_VERIFY_WITH_TIMEOUT(history.count() > 0, 3000);
    QVERIFY(history.last().at(0).toBool());
    QString firstContent = readEditorContent();
    QVERIFY(firstContent.contains(QStringLiteral("**粗体**")));
    history.clear();
    editor.applyCommand(QStringLiteral("undo"));
    QTRY_VERIFY_WITH_TIMEOUT(history.count() > 0, 3000);
    QCOMPARE(
        readEditorContent(), initialContent);
    QVERIFY(history.last().at(1).toBool());
    firstContent = readEditorContent();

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
        "==重点==、行内公式 $x^2$ 与脚注[^note]。\n\n"
        "| **A** | `B` |\n"
        "| --- | --- |\n"
        "| [链接](https://example.com) | ==高亮== |\n\n"
        "![替代文本](image.png)\n\n"
        "```js\n"
        "const answer = 42;\n"
        "```\n\n"
        "$$\n"
        "x^2\n"
        "$$\n\n"
        "```mermaid\n"
        "flowchart LR\n"
        "    A --> B\n"
        "```\n\n"
        "[^note]: 脚注内容\n");
    editor.setDocument(
        QStringLiteral("widgets"),
        widgetContent,
        QUrl::fromLocalFile(QDir::tempPath()),
        QJsonObject());
    QTRY_COMPARE_WITH_TIMEOUT(
        readEditorContent(), widgetContent, 3000);
    QTest::qWait(120);

    bool widgetsInspected = false;
    QVariantMap widgetCounts;
    editor.view()->page()->runJavaScript(
        QStringLiteral(
            "(function(){"
            "var editorView=document.querySelector('.cm-content').cmTile.view;"
            "return {"
            "selection:editorView.state.selection.main.head,"
            "tables:document.querySelectorAll('.cm-lp-table-widget').length,"
            "math:document.querySelectorAll('.cm-lp-math-widget').length,"
            "inlineMath:document.querySelectorAll('.cm-lp-inline-math').length,"
            "highlights:document.querySelectorAll('.cm-lp-highlight').length,"
            "footnotes:document.querySelectorAll('.cm-lp-footnote').length,"
            "codeBlocks:document.querySelectorAll('.cm-lp-code-widget').length,"
            "images:document.querySelectorAll('.cm-lp-image-widget').length,"
            "legacyToolbar:document.querySelectorAll("
            "'#toolbar,[data-live-command]').length,"
            "codeHighlighted:!!document.querySelector("
            "'.cm-lp-code-widget .hljs-keyword'),"
            "tableStrong:document.querySelectorAll("
            "'.cm-lp-table-widget th strong').length,"
            "tableCode:document.querySelectorAll("
            "'.cm-lp-table-widget th + th code').length,"
            "mermaid:document.querySelectorAll('.cm-lp-mermaid-widget').length"
            "};})();"),
        [&widgetsInspected, &widgetCounts](const QVariant& value) {
            widgetCounts = value.toMap();
            widgetsInspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(widgetsInspected, 3000);
    QVERIFY2(
        widgetCounts.value(QStringLiteral("tables")).toInt() == 1,
        qPrintable(QStringLiteral("selection=%1")
                       .arg(widgetCounts.value(
                           QStringLiteral("selection")).toInt())));
    QCOMPARE(
        widgetCounts.value(QStringLiteral("math")).toInt(), 1);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("inlineMath")).toInt(), 1);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("highlights")).toInt(), 1);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("footnotes")).toInt(), 2);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("codeBlocks")).toInt(), 1);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("images")).toInt(), 1);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("legacyToolbar")).toInt(), 0);
    QVERIFY(
        widgetCounts.value(QStringLiteral("codeHighlighted")).toBool());
    QCOMPARE(
        widgetCounts.value(QStringLiteral("tableStrong")).toInt(), 1);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("tableCode")).toInt(), 1);
    QCOMPARE(
        widgetCounts.value(QStringLiteral("mermaid")).toInt(), 1);

    bool tableEditInspected = false;
    QVariantMap tableEditState;
    editor.view()->page()->runJavaScript(
        QStringLiteral(
            "(function(){"
            "var view=document.querySelector('.cm-content').cmTile.view;"
            "var text=view.state.doc.toString();"
            "var pos=text.indexOf('| **A**');"
            "view.dispatch({selection:{anchor:pos+2}});"
            "var widget=document.querySelector('.cm-lp-table-widget');"
            "var line=Array.from(document.querySelectorAll('.cm-line'))"
            ".find(item=>item.textContent.includes('| **A** |'));"
            "return {"
            "widgets:document.querySelectorAll('.cm-lp-table-widget').length,"
            "source:Boolean(line),"
            "below:Boolean(widget&&line&&widget.getBoundingClientRect().top"
            ">line.getBoundingClientRect().top+10)"
            "};})();"),
        [&tableEditInspected, &tableEditState](const QVariant& value) {
            tableEditState = value.toMap();
            tableEditInspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(tableEditInspected, 3000);
    QCOMPARE(
        tableEditState.value(QStringLiteral("widgets")).toInt(), 1);
    QVERIFY(
        tableEditState.value(QStringLiteral("source")).toBool());
    QVERIFY(
        tableEditState.value(QStringLiteral("below")).toBool());

    bool imageEditInspected = false;
    QVariantMap imageEditState;
    editor.view()->page()->runJavaScript(
        QStringLiteral(
            "(function(){"
            "var view=document.querySelector('.cm-content').cmTile.view;"
            "var text=view.state.doc.toString();"
            "var pos=text.indexOf('![替代文本]');"
            "view.dispatch({selection:{anchor:pos+3}});"
            "var widget=document.querySelector('.cm-lp-image-widget');"
            "var line=Array.from(document.querySelectorAll('.cm-line'))"
            ".find(item=>item.textContent.includes('![替代文本]'));"
            "return {"
            "widgets:document.querySelectorAll('.cm-lp-image-widget').length,"
            "source:Boolean(line),"
            "below:Boolean(widget&&line&&widget.getBoundingClientRect().top"
            ">line.getBoundingClientRect().top+10)"
            "};})();"),
        [&imageEditInspected, &imageEditState](const QVariant& value) {
            imageEditState = value.toMap();
            imageEditInspected = true;
        });
    QTRY_VERIFY_WITH_TIMEOUT(imageEditInspected, 3000);
    QCOMPARE(
        imageEditState.value(QStringLiteral("widgets")).toInt(), 1);
    QVERIFY(
        imageEditState.value(QStringLiteral("source")).toBool());
    QVERIFY(
        imageEditState.value(QStringLiteral("below")).toBool());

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

    auto* viewport = root->findChild<QQuickItem*>(
        QStringLiteral("imageViewport"));
    QVERIFY(viewport);
    QVERIFY(QMetaObject::invokeMethod(root, "zoomBy", Q_ARG(QVariant, 16)));
    QTRY_VERIFY_WITH_TIMEOUT(
        viewport->property("contentWidth").toReal()
            > viewport->width() + 200,
        3000);
    QTRY_VERIFY_WITH_TIMEOUT(
        viewport->property("contentX").toReal() > 100, 3000);

    const qreal initialX = viewport->property("contentX").toReal();
    const qreal initialY = viewport->property("contentY").toReal();
    QQuickWindow* quickWindow = viewer.quickWindow();
    QVERIFY(quickWindow);
    QTest::mousePress(
        quickWindow,
        Qt::LeftButton,
        Qt::NoModifier,
        QPoint(300, 220));
    for (int step = 1; step <= 8; ++step) {
        QTest::mouseMove(
            quickWindow,
            QPoint(300 + step * 10, 220 + step * 5),
            10);
    }
    QTest::mouseRelease(
        quickWindow,
        Qt::LeftButton,
        Qt::NoModifier,
        QPoint(380, 260));
    QCoreApplication::processEvents();

    const qreal finalX = viewport->property("contentX").toReal();
    const qreal finalY = viewport->property("contentY").toReal();
    QVERIFY2(
        qAbs(finalX - (initialX - 80)) < 1.0,
        qPrintable(QStringLiteral("initialX=%1 finalX=%2")
            .arg(initialX).arg(finalX)));
    QVERIFY2(
        qAbs(finalY - (initialY - 40)) < 1.0,
        qPrintable(QStringLiteral("initialY=%1 finalY=%2")
            .arg(initialY).arg(finalY)));

    auto* panArea = root->findChild<QQuickItem*>(
        QStringLiteral("imagePanArea"));
    QVERIFY(panArea);
    QCOMPARE(panArea->parentItem(), viewport->parentItem());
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
    session.secondaryLayoutMode = 3;
    session.secondaryActiveTab = 0;
    session.activeView = 1;
    session.themeId = QStringLiteral("nebula-dark");
    session.windowState = QByteArrayLiteral("state");
    session.windowGeometry = QByteArrayLiteral("geometry");
    session.documentViewSplitterState =
        QByteArrayLiteral("document-splitter");
    session.secondarySurfaceSplitterState =
        QByteArrayLiteral("secondary-surface");
    session.secondaryOrder = {0};

    DocumentSessionTab markdown;
    markdown.type = QStringLiteral("markdown");
    markdown.title = QStringLiteral("Scratch.md");
    markdown.content = QStringLiteral("# Scratch");
    markdown.savedContent = QStringLiteral("# Old");
    markdown.cursor = 4;
    markdown.scroll = 12;
    markdown.previewScrollRatio = 0.42;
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
    QCOMPARE(restored.secondaryLayoutMode, 3);
    QCOMPARE(restored.secondaryActiveTab, 0);
    QCOMPARE(restored.activeView, 1);
    QCOMPARE(restored.themeId, QStringLiteral("nebula-dark"));
    QCOMPARE(restored.windowState, QByteArrayLiteral("state"));
    QCOMPARE(restored.windowGeometry, QByteArrayLiteral("geometry"));
    QCOMPARE(restored.documentViewSplitterState,
             QByteArrayLiteral("document-splitter"));
    QCOMPARE(restored.secondarySurfaceSplitterState,
             QByteArrayLiteral("secondary-surface"));
    QCOMPARE(restored.secondaryOrder, QVector<int>({0}));
    QCOMPARE(restored.tabs.size(), 2);
    QCOMPARE(restored.tabs.at(0).content,
             QStringLiteral("# Scratch"));
    QCOMPARE(restored.tabs.at(0).savedContent,
             QStringLiteral("# Old"));
    QCOMPARE(restored.tabs.at(0).cursor, 4);
    QCOMPARE(restored.tabs.at(0).previewScrollRatio, 0.42);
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

void MarkdownEditorComponentsTest::runsToolCallRoundTrip()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QVector<QByteArray> requestBodies;
    const QByteArray toolResponseBody = QByteArrayLiteral(
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,"
        "\"id\":\"call_1\",\"type\":\"function\",\"function\":{"
        "\"name\":\"mcp_mock_echo\",\"arguments\":\"{}\"}}]},"
        "\"finish_reason\":null}]}\n\n"
        "data: {\"choices\":[{\"delta\":{},\"finish_reason\":"
        "\"tool_calls\"}]}\n\n"
        "data: [DONE]\n\n");
    const QByteArray finalResponseBody = QByteArrayLiteral(
        "data: {\"choices\":[{\"delta\":{\"content\":\"final answer\"},"
        "\"finish_reason\":\"stop\"}]}\n\n"
        "data: [DONE]\n\n");
    connect(
        &server, &QTcpServer::newConnection, &server,
        [&] {
            QTcpSocket* socket = server.nextPendingConnection();
            auto request = std::make_shared<QByteArray>();
            connect(
                socket, &QTcpSocket::readyRead, socket,
                [socket, request, &requestBodies,
                 toolResponseBody, finalResponseBody] {
                    request->append(socket->readAll());
                    const int headerEnd =
                        request->indexOf("\r\n\r\n");
                    if (socket->property("responded").toBool()
                        || headerEnd < 0) {
                        return;
                    }
                    socket->setProperty("responded", true);
                    requestBodies.append(request->mid(headerEnd + 4));
                    const QByteArray body =
                        requestBodies.size() == 1
                            ? toolResponseBody : finalResponseBody;
                    QByteArray response =
                        QByteArrayLiteral(
                            "HTTP/1.1 200 OK\r\n"
                            "Content-Type: text/event-stream\r\n"
                            "Content-Length: ")
                        + QByteArray::number(body.size())
                        + QByteArrayLiteral(
                            "\r\nConnection: close\r\n\r\n")
                        + body;
                    socket->write(response);
                    socket->flush();
                });
        });

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ConversationController controller(
        directory.path(),
        directory.filePath(QStringLiteral("conversations.json")));
    AppConfig config;
    config.provider = QStringLiteral("test-provider");
    config.endpoint = QUrl(
        QStringLiteral(
            "http://127.0.0.1:%1/v1/chat/completions")
            .arg(server.serverPort()));
    config.model = QStringLiteral("test-model");
    config.stream = true;
    controller.setConfig(config);
    QString error;
    QVERIFY2(controller.load(&error), qPrintable(error));
    ChatToolSpec spec;
    spec.name = QStringLiteral("mcp_mock_echo");
    spec.description = QStringLiteral("Echo");
    QJsonObject schema;
    schema.insert(QStringLiteral("type"), QStringLiteral("object"));
    spec.parameters = schema;
    controller.setMcpTools({spec});

    int requestedCalls = 0;
    connect(
        &controller,
        &ConversationController::toolCallsRequested,
        &controller,
        [&](const ChatToolCalls& calls) {
            ++requestedCalls;
            QVERIFY(calls.size() == 1);
            ChatToolResult result;
            result.toolCallId = calls.first().id;
            result.content = QStringLiteral("{\"ok\":true}");
            QTimer::singleShot(0, &controller, [&controller, result] {
                controller.submitToolResults(
                    QVector<ChatToolResult>{result});
            });
        });
    QSignalSpy finished(
        &controller, &ConversationController::requestFinished);
    QVERIFY(controller.send(QStringLiteral("question")));
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    QCOMPARE(requestedCalls, 1);
    QCOMPARE(requestBodies.size(), 2);

    const Conversation* conversation = controller.current();
    QVERIFY(conversation);
    QCOMPARE(conversation->messages.size(), 4);
    QCOMPARE(conversation->messages.at(1).role, ChatRole::Assistant);
    QCOMPARE(conversation->messages.at(1).toolCalls.size(), 1);
    QCOMPARE(conversation->messages.at(2).role, ChatRole::Tool);
    QCOMPARE(
        conversation->messages.at(2).toolCallId,
        QStringLiteral("call_1"));
    QCOMPARE(
        conversation->messages.at(3).content,
        QStringLiteral("final answer"));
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

void MarkdownEditorComponentsTest::buildsConversationTranscript()
{
    Conversation conversation =
        Conversation::create(
            QStringLiteral("test"),
            QStringLiteral("test-model"));
    ChatMessage user;
    user.role = ChatRole::User;
    user.content = QStringLiteral("请总结文档。");
    ChatMessage assistant;
    assistant.role = ChatRole::Assistant;
    assistant.content = QStringLiteral("**总结**");
    assistant.reasoning = QStringLiteral("第一行\n第二行");
    ChatMessage tool;
    tool.role = ChatRole::Tool;
    tool.content = QStringLiteral("{\"ok\":true}");
    conversation.messages = {user, assistant, tool};

    const QString transcript =
        AiTranscriptBuilder::build(conversation);
    QVERIFY(transcript.startsWith(QStringLiteral("# NEBULA\n\n")));
    QVERIFY(transcript.contains(QStringLiteral("## 你")));
    QVERIFY(transcript.contains(QStringLiteral("请总结文档。")));
    QVERIFY(transcript.contains(QStringLiteral("**总结**")));
    QVERIFY(transcript.contains(
        QStringLiteral("> 第一行\n> 第二行")));
    QVERIFY(transcript.contains(QStringLiteral("## MCP 工具结果")));
    QVERIFY(transcript.contains(
        QStringLiteral("```json\n{\"ok\":true}\n```")));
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

    QSettings panelSettings;
    panelSettings.remove(
        QStringLiteral("notebookPanel/expandedPaths"));
    panelSettings.remove(
        QStringLiteral("notebookPanel/expansionStateSaved"));
    panelSettings.sync();

    NotebookPanel panel;
    QVector<QAction*> notebookActions;
    for (int index = 0; index < 5; ++index) {
        auto* action = new QAction(
            QStringLiteral("Action %1").arg(index), &panel);
        action->setObjectName(
            QStringLiteral("NotebookAction%1").arg(index));
        notebookActions.append(action);
    }
    panel.setActions(notebookActions);
    panel.refresh({notebook});
    panel.selectPath(root);
    QCOMPARE(
        QDir(panel.selectedDirectory()).absolutePath(),
        QDir(root).absolutePath());
    auto* actionBar = panel.findChild<QToolBar*>(
        QStringLiteral("NotebookActionBar"));
    QVERIFY(actionBar);
    QCOMPARE(actionBar->actions().size(), 7);
    auto* actionRow = panel.findChild<QWidget*>(
        QStringLiteral("NotebookActionRow"));
    QVERIFY(actionRow);
    panel.resize(360, 320);
    panel.show();
    QTest::qWait(50);
    QVERIFY(qAbs(
        actionBar->geometry().center().x()
        - actionRow->width() / 2) <= 1);
    panel.resize(520, 320);
    QTest::qWait(50);
    QVERIFY(qAbs(
        actionBar->geometry().center().x()
        - actionRow->width() / 2) <= 1);
    for (QAction* action : notebookActions) {
        auto* button = qobject_cast<QToolButton*>(
            actionBar->widgetForAction(action));
        QVERIFY(button);
        QCOMPARE(
            button->toolButtonStyle(),
            Qt::ToolButtonIconOnly);
    }
    auto* panelLayout =
        qobject_cast<QVBoxLayout*>(panel.layout());
    QVERIFY(panelLayout);
    QCOMPARE(panelLayout->indexOf(actionRow), 0);
    QTreeWidget* tree = panel.findChild<QTreeWidget*>(
        QStringLiteral("NotebookTree"));
    QVERIFY(tree);
    QVERIFY(panelLayout->indexOf(tree) > 0);
    QCOMPARE(tree->topLevelItemCount(), 1);

    const QString folderPath =
        QDir(root).filePath(QStringLiteral("folder"));
    QVERIFY(QDir().mkpath(folderPath));
    {
        QFile note(QDir(folderPath).filePath(
            QStringLiteral("note.md")));
        QVERIFY(note.open(QIODevice::WriteOnly | QIODevice::Text));
        note.write("# Note\n");
    }
    panel.refresh({notebook});
    QTreeWidgetItem* notebookItem = tree->topLevelItem(0);
    QVERIFY(notebookItem);
    QVERIFY(notebookItem->childCount() > 0);

    auto* expandButton = panel.findChild<QToolButton*>(
        QStringLiteral("NotebookExpandAllButton"));
    QVERIFY(expandButton);
    expandButton->click();
    QVERIFY(notebookItem->isExpanded());
    QVERIFY(notebookItem->child(0)->isExpanded());

    NotebookPanel restoredPanel;
    restoredPanel.refresh({notebook});
    auto* restoredTree = restoredPanel.findChild<QTreeWidget*>(
        QStringLiteral("NotebookTree"));
    QVERIFY(restoredTree);
    QVERIFY(restoredTree->topLevelItem(0)->isExpanded());
    QVERIFY(restoredTree->topLevelItem(0)->child(0)->isExpanded());

    auto* collapseButton = panel.findChild<QToolButton*>(
        QStringLiteral("NotebookCollapseAllButton"));
    QVERIFY(collapseButton);
    collapseButton->click();
    QVERIFY(!notebookItem->isExpanded());
    QVERIFY(!notebookItem->child(0)->isExpanded());

    NotebookPanel collapsedPanel;
    collapsedPanel.refresh({notebook});
    auto* collapsedTree = collapsedPanel.findChild<QTreeWidget*>(
        QStringLiteral("NotebookTree"));
    QVERIFY(collapsedTree);
    QVERIFY(!collapsedTree->topLevelItem(0)->isExpanded());
    QVERIFY(!collapsedTree->topLevelItem(0)->child(0)->isExpanded());

    panelSettings.remove(
        QStringLiteral("notebookPanel/expandedPaths"));
    panelSettings.remove(
        QStringLiteral("notebookPanel/expansionStateSaved"));
    panelSettings.sync();
}

void MarkdownEditorComponentsTest::refreshesNotebookTreeAsynchronously()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.filePath(QStringLiteral("notes"));
    QVERIFY(QDir().mkpath(
        QDir(root).filePath(QStringLiteral("folder"))));
    QFile note(
        QDir(root).filePath(QStringLiteral("note.md")));
    QVERIFY(note.open(QIODevice::WriteOnly));
    note.write("# note");
    note.close();

    NotebookInfo notebook;
    notebook.id = QStringLiteral("async-notebook");
    notebook.name = QStringLiteral("Async");
    notebook.rootPath = root;

    NotebookPanel panel;
    QTreeWidget* tree = panel.findChild<QTreeWidget*>(
        QStringLiteral("NotebookTree"));
    QVERIFY(tree);
    panel.refreshAsync({notebook});
    QTRY_COMPARE_WITH_TIMEOUT(tree->topLevelItemCount(), 1, 5000);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Async"));
    QTRY_COMPARE_WITH_TIMEOUT(
        tree->topLevelItem(0)->childCount(), 2, 5000);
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
    QCOMPARE(workspace.indexOfType(
                 DocumentWorkspace::Type::Markdown), first);
    QCOMPARE(workspace.indexOfId(
                 workspace.at(second)->id), second);
    QCOMPARE(workspace.indexOfDocument(
                 workspace.at(second)->document), second);
    QCOMPARE(workspace.indexOfType(
                 DocumentWorkspace::Type::Settings), -1);
    QCOMPARE(workspace.indexOfId(0), -1);
    QCOMPARE(workspace.indexOfDocument(nullptr), -1);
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
    tabs.setAvailableWidth(1200);
    QVERIFY(tabs.newTabButton());
    QSignalSpy newTabSpy(
        &tabs, &DocumentTabsController::newTabRequested);
    QSignalSpy overflowCloseSpy(
        &tabs, &DocumentTabsController::closeRequested);
    tabs.newTabButton()->click();
    QCOMPARE(newTabSpy.count(), 1);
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
    tabs.setHiddenTabIds({workspace.at(0)->id});
    QCOMPARE(tabs.tabBar()->count(), 1);
    QCOMPARE(tabs.tabBar()->tabText(0), QStringLiteral("Two"));
    tabs.setHiddenTabIds({});
    QCOMPARE(tabs.tabBar()->count(), 2);

    auto* dirtyCloseButton = qobject_cast<QToolButton*>(
        tabs.tabBar()->tabButton(0, QTabBar::RightSide));
    auto* cleanCloseButton = qobject_cast<QToolButton*>(
        tabs.tabBar()->tabButton(1, QTabBar::RightSide));
    QVERIFY(dirtyCloseButton);
    QVERIFY(cleanCloseButton);
    QVERIFY(!dirtyCloseButton->property("nebulaTabDirty").toBool());
    workspace.at(0)->dirty = true;
    tabs.updateTab(0);
    QVERIFY(dirtyCloseButton->property("nebulaTabDirty").toBool());
    const qint64 unsavedIconKey =
        dirtyCloseButton->icon().cacheKey();
    QCOMPARE(
        dirtyCloseButton->toolTip(),
        QStringLiteral("有未保存的修改"));
    QEvent enterEvent(QEvent::Enter);
    QCoreApplication::sendEvent(dirtyCloseButton, &enterEvent);
    QVERIFY(dirtyCloseButton->icon().cacheKey() != unsavedIconKey);
    QCOMPARE(
        dirtyCloseButton->toolTip(),
        QStringLiteral("关闭标签页"));
    QEvent leaveEvent(QEvent::Leave);
    QCoreApplication::sendEvent(dirtyCloseButton, &leaveEvent);
    QCOMPARE(dirtyCloseButton->icon().cacheKey(), unsavedIconKey);
    QCOMPARE(
        dirtyCloseButton->toolTip(),
        QStringLiteral("有未保存的修改"));

    QVERIFY(!cleanCloseButton->property("nebulaTabDirty").toBool());
    const qint64 cleanIconKey = cleanCloseButton->icon().cacheKey();
    QCoreApplication::sendEvent(cleanCloseButton, &enterEvent);
    QCOMPARE(cleanCloseButton->icon().cacheKey(), cleanIconKey);
    QCoreApplication::sendEvent(cleanCloseButton, &leaveEvent);
    QCOMPARE(cleanCloseButton->icon().cacheKey(), cleanIconKey);

    tabs.selectTab(1);
    QCOMPARE(tabs.tabBar()->currentIndex(), 1);
    tabs.selectTab(0, false);
    QCOMPARE(tabs.tabBar()->currentIndex(), 0);
    QVERIFY(tabs.openDocumentsDock());
    QVERIFY(tabs.openDocumentsDock()->titleBarWidget());
    QCOMPARE(
        tabs.openDocumentsDock()->titleBarWidget()->objectName(),
        QStringLiteral("HiddenDockTitleBar"));

    for (int index = 2; index < 6; ++index) {
        workspace.add(
            QStringLiteral("# Tab %1").arg(index),
            QString(), QStringLiteral("Tab %1").arg(index),
            DocumentWorkspace::Type::Markdown,
            QString(), false, font);
        tabs.addTab(index);
    }
    QCOMPARE(workspace.count(), 6);
    QCOMPARE(tabs.tabBar()->count(), 6);
    QVERIFY(tabs.overflowButton()->isHidden());

    tabs.setAvailableWidth(420);
    const int constrainedTabCount = tabs.tabBar()->count();
    QVERIFY(constrainedTabCount < workspace.count());
    QVERIFY(constrainedTabCount >= 2);
    QVERIFY(!tabs.overflowButton()->isHidden());
    QMenu* overflowMenu = tabs.overflowButton()->menu();
    QVERIFY(overflowMenu);
    QVERIFY(QMetaObject::invokeMethod(
        overflowMenu, "aboutToShow", Qt::DirectConnection));
    QVERIFY(overflowMenu->actions().size() >= 6);
    overflowMenu->actions().first()->trigger();
    QCOMPARE(tabs.tabBar()->currentIndex(), 0);

    tabs.selectTab(3);
    const int selectedVisibleIndex =
        tabs.tabBar()->currentIndex();
    QVERIFY(QMetaObject::invokeMethod(
        overflowMenu, "aboutToShow", Qt::DirectConnection));
    const QList<QToolButton*> overflowCloseButtons =
        overflowMenu->findChildren<QToolButton*>(
            QStringLiteral("TabOverflowCloseButton"));
    QCOMPARE(
        overflowCloseButtons.size(),
        overflowMenu->actions().size());
    QToolButton* closeFirstTab = nullptr;
    for (QToolButton* button : overflowCloseButtons) {
        if (button->property("nebulaTabIndex").toInt() == 0) {
            closeFirstTab = button;
            break;
        }
    }
    QVERIFY(closeFirstTab);
    QCOMPARE(
        closeFirstTab->accessibleName(),
        QStringLiteral("关闭 One"));
    overflowCloseSpy.clear();
    closeFirstTab->click();
    QCOMPARE(overflowCloseSpy.count(), 1);
    QCOMPARE(
        overflowCloseSpy.takeFirst().at(0).toInt(), 0);
    QCOMPARE(
        tabs.tabBar()->currentIndex(),
        selectedVisibleIndex);

    tabs.selectTab(5);
    QCOMPARE(tabs.tabBar()->count(), constrainedTabCount);
    QCOMPARE(
        tabs.tabBar()->currentIndex(),
        tabs.tabBar()->count() - 1);

    tabs.setAvailableWidth(1200);
    QCOMPARE(tabs.tabBar()->count(), workspace.count());
    QVERIFY(tabs.overflowButton()->isHidden());
}

void MarkdownEditorComponentsTest::opensContextMenuAtEventGlobalPosition()
{
    ClosableListWidget list;
    list.resize(320, 180);
    list.addItem(QStringLiteral("Open document"));
    list.show();
    QCoreApplication::processEvents();

    const QRect itemRect = list.visualItemRect(list.item(0));
    const QPoint globalPosition = list.viewport()->mapToGlobal(
        itemRect.center());
    int selectedRow = -1;
    QPoint menuPosition;
    list.setContextMenuHandler(
        [&selectedRow, &menuPosition](
            int row, const QPoint& position) {
            selectedRow = row;
            menuPosition = position;
        });

    QContextMenuEvent event(
        QContextMenuEvent::Mouse,
        list.viewport()->mapFromGlobal(globalPosition),
        globalPosition);
    QCoreApplication::sendEvent(list.viewport(), &event);

    QCOMPARE(selectedRow, 0);
    QCOMPARE(menuPosition, globalPosition);
    QVERIFY(event.isAccepted());
}

void MarkdownEditorComponentsTest::buildsDocumentActionMenu()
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

    const QString path =
        directory.filePath(QStringLiteral("note.md"));
    QFile file(path);
    QVERIFY(file.open(
        QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(
        file.write(QByteArrayLiteral("# Note\n")),
        qint64(7));
    file.close();

    QFont font(QStringLiteral("Consolas"));
    const int index = workspace.add(
        QStringLiteral("# Note\n"), path,
        QStringLiteral("note.md"),
        DocumentWorkspace::Type::Markdown,
        QString(), false, font);
    DocumentTabsController tabs(
        &workspace, &conversations, &window, &window);
    tabs.addTab(index);

    QMenu menu;
    tabs.populateTabContextMenu(menu, index);
    const QStringList labels = {
        QStringLiteral("关闭标签页"),
        QStringLiteral("关闭所有标签页"),
        QStringLiteral("关闭其他标签页"),
        QStringLiteral("关闭左侧标签页"),
        QStringLiteral("关闭右侧标签页"),
        QStringLiteral("移动到另一侧视图"),
        QStringLiteral("另存为..."),
        QStringLiteral("导出 HTML..."),
        QStringLiteral("导出 PDF..."),
        QStringLiteral("复制路径"),
        QStringLiteral("打开所在路径"),
        QStringLiteral("重命名"),
        QStringLiteral("删除文件")
    };
    for (const QString& label : labels) {
        QVERIFY2(
            std::any_of(
                menu.actions().cbegin(),
                menu.actions().cend(),
                [&label](const QAction* action) {
                    return action->text() == label;
                }),
            qPrintable(label));
    }

    QAction* rename = nullptr;
    QAction* deleteFile = nullptr;
    QAction* moveOther = nullptr;
    for (QAction* action : menu.actions()) {
        if (action->objectName()
            == QStringLiteral("TabRenameFileAction")) {
            rename = action;
        } else if (action->objectName()
                   == QStringLiteral("TabDeleteFileAction")) {
            deleteFile = action;
        } else if (action->objectName()
                   == QStringLiteral(
                       "TabMoveToOtherViewAction")) {
            moveOther = action;
        }
    }
    QVERIFY(rename);
    QVERIFY(rename->isEnabled());
    QVERIFY(deleteFile);
    QVERIFY(deleteFile->isEnabled());
    QVERIFY(moveOther);
    QVERIFY(moveOther->isEnabled());
    QVERIFY(!menu.findChild<QAction*>(
        QStringLiteral("TabCloneToOtherViewAction")));
    QVERIFY(!menu.findChild<QMenu*>(
        QStringLiteral("TabOtherViewMenu")));
    QCOMPARE(menu.actions().constLast(), deleteFile);
    auto* dangerButton =
        qobject_cast<QToolButton*>(
            static_cast<QWidgetAction*>(
                deleteFile)->defaultWidget());
    QVERIFY(dangerButton);
    QCOMPARE(
        dangerButton->objectName(),
        QStringLiteral("TabDangerMenuItem"));
    QVERIFY(!dangerButton->icon().isNull());

    QSignalSpy renameSpy(
        &tabs, &DocumentTabsController::renameFileRequested);
    QSignalSpy deleteSpy(
        &tabs, &DocumentTabsController::deleteFileRequested);
    QSignalSpy moveOtherSpy(
        &tabs,
        &DocumentTabsController::moveToOtherViewRequested);
    rename->trigger();
    deleteFile->trigger();
    moveOther->trigger();
    QCOMPARE(renameSpy.count(), 1);
    QCOMPARE(deleteSpy.count(), 1);
    QCOMPARE(renameSpy.first().at(0).toInt(), index);
    QCOMPARE(deleteSpy.first().at(0).toInt(), index);
    QCOMPARE(moveOtherSpy.count(), 1);
    QCOMPARE(moveOtherSpy.first().at(0).toInt(), index);
}

void MarkdownEditorComponentsTest::tracksTabNavigationHistory()
{
    TabNavigationHistory history;
    history.record(1);
    history.record(3);
    QVERIFY(history.canGoBack());
    QVERIFY(!history.canGoForward());
    QCOMPARE(history.goBack(), quint64(1));
    QVERIFY(history.canGoForward());
    QCOMPARE(history.goForward(), quint64(3));

    QCOMPARE(history.goBack(), quint64(1));
    history.record(4);
    QCOMPARE(history.entries().size(), 2);
    QCOMPARE(history.entries().at(0), quint64(1));
    QCOMPARE(history.entries().at(1), quint64(4));
    QVERIFY(!history.canGoForward());
    QCOMPARE(history.goBack(), quint64(1));

    history.reset();
    history.record(1);
    history.record(3);
    history.record(1);
    QCOMPARE(history.goBack(), quint64(3));
    QCOMPARE(history.goBack(), quint64(1));
    history.prune({1, 3}, 1);
    QVERIFY(history.canGoForward());
    QCOMPARE(history.goForward(), quint64(3));

    history.reset();
    history.record(1);
    history.record(3);
    history.prune({1, 5}, 5);
    QCOMPARE(history.entries().size(), 2);
    QCOMPARE(history.entries().at(0), quint64(1));
    QCOMPARE(history.entries().at(1), quint64(5));
    QVERIFY(history.canGoBack());
    QCOMPARE(history.goBack(), quint64(1));
}

void MarkdownEditorComponentsTest::showsSelectionTranslationPopup()
{
    QWidget parent;
    parent.resize(640, 420);
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    MarkdownTextEdit editor(&parent);
    editor.setGeometry(parent.rect());
    editor.setPlainText(QStringLiteral("Hello translation"));
    parent.show();
    editor.show();

    SelectionTranslationController controller(
        &editor,
        &parent,
        [] {
            return Nebula::Translation::
                SelectionTranslationConfig{};
        });
    controller.setEnabled(true);
    QTextCursor cursor = editor.textCursor();
    cursor.setPosition(0);
    cursor.setPosition(
        5, QTextCursor::KeepAnchor);
    editor.setTextCursor(cursor);
    const QPoint releasePosition =
        editor.cursorRect(cursor).center();
    QMouseEvent release(
        QEvent::MouseButtonRelease,
        QPointF(releasePosition),
        Qt::LeftButton,
        Qt::NoButton,
        Qt::NoModifier);
    QApplication::sendEvent(
        editor.viewport(), &release);

    auto* popup = parent.findChild<QWidget*>(
        QStringLiteral("SelectionTranslationPopup"));
    QVERIFY(popup);
    QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible(), 1000);
    const QString screenshotPath =
        qEnvironmentVariable("NEBULA_TRANSLATION_SCREENSHOT");
    if (!screenshotPath.isEmpty()) {
        popup->grab().save(screenshotPath);
    }
    auto* button = popup->findChild<QPushButton*>(
        QStringLiteral("SelectionTranslationPrimary"));
    QVERIFY(button);
    QCOMPARE(button->text(), QStringLiteral("翻译成中文"));

    controller.setEnabled(false);
    QVERIFY(!popup->isVisible());
}

void MarkdownEditorComponentsTest::
    showsSelectionTranslationPopupForPreview()
{
    QWidget parent;
    parent.resize(640, 420);
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    parent.show();

    SelectionTranslationController controller(
        nullptr,
        &parent,
        [] {
            return Nebula::Translation::
                SelectionTranslationConfig{};
        });
    controller.setEnabled(true);
    controller.showPopupForText(
        QStringLiteral("Hello preview"),
        parent.mapToGlobal(QPoint(80, 80)),
        false);

    auto* popup = parent.findChild<QWidget*>(
        QStringLiteral("SelectionTranslationPopup"));
    QVERIFY(popup);
    QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible(), 1000);
    auto* translateButton = popup->findChild<QPushButton*>(
        QStringLiteral("SelectionTranslationPrimary"));
    QVERIFY(translateButton);
    QCOMPARE(translateButton->text(), QStringLiteral("翻译成中文"));

    const auto secondaryButtons =
        popup->findChildren<QPushButton*>(
            QStringLiteral("SelectionTranslationSecondary"));
    QCOMPARE(secondaryButtons.size(), 2);
    for (QPushButton* button : secondaryButtons) {
        if (button->text() == QStringLiteral("替换原文")) {
            QVERIFY(button->isHidden());
        }
    }

    controller.setEnabled(false);
    QVERIFY(!popup->isVisible());
}

void MarkdownEditorComponentsTest::buildsEditorViewActions()
{
    EditorViewActions actions;
    QCOMPARE(actions.layoutGroup()->actions().size(), 4);
    QVERIFY(actions.liveModeAction());
    QCOMPARE(actions.liveModeAction()->data().toInt(), 3);
    QCOMPARE(actions.renderGroup()->actions().size(), 4);
    QCOMPARE(actions.navigationGroup()->actions().size(), 3);
    QVERIFY(actions.searchNavAction());
    QCOMPARE(
        actions.searchNavAction()->objectName(),
        QStringLiteral("SearchNavAction"));
    QVERIFY(actions.searchNavAction()->isCheckable());
    QCOMPARE(
        actions.searchNavAction()->shortcut(),
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
    QVERIFY(actions.navigationGroup()->actions().contains(
        actions.searchNavAction()));
    QVERIFY(actions.navigationBarAction()->isCheckable());
    QVERIFY(actions.navigationBarAction()->isChecked());
    QVERIFY(actions.rightDockAction()->isCheckable());
    QSignalSpy leftDockSpy(
        &actions, &EditorViewActions::navigationDockToggled);
    actions.navigationBarAction()->trigger();
    QCOMPARE(leftDockSpy.count(), 1);
    QVERIFY(!leftDockSpy.takeFirst().at(0).toBool());
    QSignalSpy rightDockSpy(
        &actions, &EditorViewActions::rightDockToggled);
    actions.rightDockAction()->trigger();
    QCOMPARE(rightDockSpy.count(), 1);
    QVERIFY(rightDockSpy.takeFirst().at(0).toBool());
    QSignalSpy navigationPageSpy(
        &actions, &EditorViewActions::navigationPageRequested);
    actions.searchNavAction()->trigger();
    QCOMPARE(navigationPageSpy.count(), 1);
    QCOMPARE(
        navigationPageSpy.takeFirst().at(0).toInt(), 3);
    QVERIFY(actions.searchNavAction()->isChecked());

    QSignalSpy layoutSpy(
        &actions, &EditorViewActions::layoutModeRequested);
    actions.editModeAction()->trigger();
    QCOMPARE(layoutSpy.count(), 1);
    QCOMPARE(layoutSpy.takeFirst().at(0).toInt(), 0);

    actions.setLayoutMode(1);
    QVERIFY(actions.previewModeAction()->isChecked());

    QSignalSpy outlineNavigationSpy(
        &actions, &EditorViewActions::outlineNavigationToggled);
    actions.outlineNavAction()->trigger();
    QCOMPARE(outlineNavigationSpy.count(), 1);
    QVERIFY(outlineNavigationSpy.takeFirst().at(0).toBool());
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
    QVERIFY(toolbar.undoAction());
    QVERIFY(toolbar.redoAction());
    QVERIFY(toolbar.italicAction());
    QVERIFY(toolbar.linkAction());
    QVERIFY(toolbar.highlightAction());
    QVERIFY(toolbar.headingAction(1));
    QVERIFY(toolbar.headingAction(3));
    QVERIFY(toolbar.aiDocumentAction());
    QCOMPARE(
        toolbar.aiDocumentAction()->objectName(),
        QStringLiteral("DocumentSkillAction"));
    QCOMPARE(
        toolbar.boldAction()->shortcut(),
        QKeySequence(Qt::CTRL | Qt::Key_B));
    QCOMPARE(
        toolbar.highlightAction()->shortcut(),
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_H));
    QVERIFY(!toolbar.highlightAction()->menu());

    editor.setPlainText(QStringLiteral("原文"));
    QVector<FormattingCommand> routedCommands;
    FormattingToolBar routedToolbar(
        &commands,
        [] { return QString(); },
        &parent,
        [&routedCommands](
            FormattingCommand command,
            const QVariant&) {
            routedCommands.append(command);
            return true;
        });
    routedToolbar.boldAction()->trigger();
    QCOMPARE(routedCommands.size(), 1);
    QVERIFY(
        routedCommands.first() == FormattingCommand::Bold);
    QCOMPARE(
        editor.toPlainText(), QStringLiteral("原文"));
    routedToolbar.setLiveHistoryState(false, true);
    QVERIFY(!routedToolbar.undoAction()->isEnabled());
    QVERIFY(routedToolbar.redoAction()->isEnabled());

    editor.setPlainText(QStringLiteral("**粗体**"));
    QTextCursor cursor = editor.textCursor();
    cursor.setPosition(2);
    cursor.setPosition(4, QTextCursor::KeepAnchor);
    editor.setTextCursor(cursor);
    commands.wrapSelection(
        QStringLiteral("**"), QStringLiteral("**"),
        QStringLiteral("粗体"));
    QCOMPARE(
        editor.toPlainText(), QStringLiteral("粗体"));
    commands.wrapSelection(
        QStringLiteral("**"), QStringLiteral("**"),
        QStringLiteral("粗体"));
    QCOMPARE(
        editor.toPlainText(), QStringLiteral("**粗体**"));
}

void MarkdownEditorComponentsTest::undoesAndRedoesCurrentDocument()
{
    QTextDocument firstDocument;
    QTextDocument secondDocument;
    firstDocument.setDocumentLayout(
        new QPlainTextDocumentLayout(&firstDocument));
    secondDocument.setDocumentLayout(
        new QPlainTextDocumentLayout(&secondDocument));
    QWidget parent;
    QPlainTextEdit editor(&parent);
    editor.setDocument(&firstDocument);
    MarkdownEditorCommands commands(&editor, &parent);
    FormattingToolBar toolbar(
        &commands,
        [] { return QString(); },
        &parent);

    QAction saveAction(QStringLiteral("Save"), &parent);
    toolbar.setSaveAction(&saveAction);
    const QList<QAction*> toolbarActions = toolbar.actions();
    QVERIFY(toolbarActions.size() >= 4);
    QCOMPARE(toolbarActions.at(0), &saveAction);
    QCOMPARE(toolbarActions.at(1), toolbar.undoAction());
    QCOMPARE(toolbarActions.at(2), toolbar.redoAction());
    QVERIFY(toolbarActions.at(3)->isSeparator());
    QVERIFY(!toolbar.undoAction()->isEnabled());
    QVERIFY(!toolbar.redoAction()->isEnabled());

    editor.insertPlainText(QStringLiteral("第一稿"));
    QTRY_VERIFY(toolbar.undoAction()->isEnabled());
    toolbar.undoAction()->trigger();
    QVERIFY(editor.toPlainText().isEmpty());
    QTRY_VERIFY(toolbar.redoAction()->isEnabled());
    toolbar.redoAction()->trigger();
    QCOMPARE(editor.toPlainText(), QStringLiteral("第一稿"));

    editor.setDocument(&secondDocument);
    commands.refreshHistoryState();
    QVERIFY(!toolbar.undoAction()->isEnabled());
    QVERIFY(!toolbar.redoAction()->isEnabled());
    editor.insertPlainText(QStringLiteral("第二稿"));
    QTRY_VERIFY(toolbar.undoAction()->isEnabled());
    toolbar.undoAction()->trigger();
    QVERIFY(secondDocument.toPlainText().isEmpty());
    QCOMPARE(firstDocument.toPlainText(), QStringLiteral("第一稿"));

    editor.setDocument(&firstDocument);
    commands.refreshHistoryState();
    QVERIFY(toolbar.undoAction()->isEnabled());
    toolbar.undoAction()->trigger();
    QVERIFY(firstDocument.toPlainText().isEmpty());
    QVERIFY(secondDocument.toPlainText().isEmpty());
}

void MarkdownEditorComponentsTest::appliesMarkdownHighlights()
{
    QWidget parent;
    QPlainTextEdit editor(&parent);
    MarkdownEditorCommands commands(&editor, &parent);
    FormattingToolBar toolbar(
        &commands,
        [] { return QString(); },
        &parent);

    editor.setPlainText(QStringLiteral("需要强调"));
    QTextCursor selection = editor.textCursor();
    selection.setPosition(0);
    selection.setPosition(4, QTextCursor::KeepAnchor);
    editor.setTextCursor(selection);

    toolbar.highlightAction()->trigger();
    QCOMPARE(
        editor.toPlainText(),
        QStringLiteral("==需要强调=="));
    QCOMPARE(
        editor.textCursor().selectedText(),
        QStringLiteral("需要强调"));

    toolbar.highlightAction()->trigger();
    QCOMPARE(editor.toPlainText(), QStringLiteral("需要强调"));
    QVERIFY(editor.textCursor().hasSelection());
    QCOMPARE(
        editor.textCursor().selectedText(),
        QStringLiteral("需要强调"));

    editor.setPlainText(QStringLiteral("前==旧高亮==后"));
    selection = editor.textCursor();
    selection.setPosition(4);
    editor.setTextCursor(selection);
    commands.applyHighlight();
    QCOMPARE(editor.toPlainText(), QStringLiteral("前旧高亮后"));

    editor.setPlainText(QStringLiteral("==a=b=="));
    selection = editor.textCursor();
    selection.setPosition(3);
    editor.setTextCursor(selection);
    commands.applyHighlight();
    QCOMPARE(editor.toPlainText(), QStringLiteral("a=b"));

    editor.setPlainText(QStringLiteral("正文 "));
    QTextCursor empty = editor.textCursor();
    empty.movePosition(QTextCursor::End);
    editor.setTextCursor(empty);
    commands.applyHighlight();
    QCOMPARE(editor.toPlainText(), QStringLiteral("正文 ==高亮文字=="));
    QCOMPARE(
        editor.textCursor().selectedText(),
        QStringLiteral("高亮文字"));
    QVERIFY(!editor.toPlainText().contains(QStringLiteral("<mark")));
}

void MarkdownEditorComponentsTest::searchesDocumentContents()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QDir root(directory.path());
    QVERIFY(root.mkpath(QStringLiteral("notes/nested")));
    QVERIFY(root.mkpath(QStringLiteral("other")));
    QVERIFY(root.mkpath(QStringLiteral("node_modules/pkg")));

    auto writeFile = [&root](
                         const QString& relative,
                         const QByteArray& content) {
        QFile file(root.filePath(relative));
        if (!file.open(QIODevice::WriteOnly)) {
            return false;
        }
        return file.write(content) == content.size();
    };

    QVERIFY(writeFile(
        QStringLiteral("notes/alpha.md"),
        "Nebula search sample\n"
        "second line with Nebula again\n"
        "Case Nebula\n"));
    QVERIFY(writeFile(
        QStringLiteral("notes/nested/beta.md"),
        "Nothing here\n"
        "find NEBULA in caps\n"));
    QVERIFY(writeFile(
        QStringLiteral("notes/skip.txt"),
        "Nebula in text\n"));
    QVERIFY(writeFile(
        QStringLiteral("other/gamma.md"),
        "Nebula outside notes\n"));
    QVERIFY(writeFile(
        QStringLiteral("node_modules/pkg/delta.md"),
        "Nebula dependency\n"));

    DocumentSearchRequest request;
    request.roots = QStringList{directory.path()};
    request.query = QStringLiteral("Nebula");

    const DocumentSearchResponse response =
        DocumentSearchService::search(request);
    QVERIFY(response.error.isEmpty());
    QVERIFY(!response.cancelled);
    QCOMPARE(response.results.size(), 7);

    bool alphaFound = false;
    bool betaFound = false;
    for (const DocumentSearchResult& result : response.results) {
        if (result.fileName == QStringLiteral("alpha.md")
            && result.line == 1) {
            alphaFound = true;
            QCOMPARE(result.column, 0);
            QCOMPARE(result.matchLength, 6);
            QCOMPARE(
                result.preview,
                QStringLiteral("Nebula search sample"));
            QCOMPARE(result.highlightStart, 0);
            QCOMPARE(result.highlightLength, 6);
            QCOMPARE(
                result.directoryLabel,
                QFileInfo(directory.path()).fileName()
                    + QStringLiteral("/notes"));
            QVERIFY(result.filePath.endsWith(
                QStringLiteral("notes/alpha.md")));
        }
        if (result.fileName == QStringLiteral("beta.md")) {
            betaFound = true;
            QCOMPARE(result.line, 2);
            QCOMPARE(result.column, 5);
            QCOMPARE(
                result.preview,
                QStringLiteral("find NEBULA in caps"));
            QCOMPARE(result.highlightStart, 5);
            QCOMPARE(result.highlightLength, 6);
            QCOMPARE(
                result.directoryLabel,
                QFileInfo(directory.path()).fileName()
                    + QStringLiteral("/notes/nested"));
        }
    }
    QVERIFY(alphaFound);
    QVERIFY(betaFound);

    // Case-sensitive search excludes the uppercase match.
    request.caseSensitive = true;
    const DocumentSearchResponse caseSensitive =
        DocumentSearchService::search(request);
    QVERIFY(caseSensitive.error.isEmpty());
    QCOMPARE(caseSensitive.results.size(), 6);
    for (const DocumentSearchResult& result : caseSensitive.results) {
        QVERIFY(result.preview.contains(QStringLiteral("Nebula")));
    }

    // Whole-word matching does not treat a prefix as a match.
    request.caseSensitive = false;
    request.query = QStringLiteral("Neb");
    request.wholeWord = true;
    QVERIFY(DocumentSearchService::search(request).results.isEmpty());
    request.wholeWord = false;
    QCOMPARE(
        DocumentSearchService::search(request).results.size(),
        7);

    // Regular expressions are supported; invalid patterns report an error.
    request.query = QStringLiteral("Neb\\w+");
    request.useRegex = true;
    QCOMPARE(
        DocumentSearchService::search(request).results.size(),
        7);
    request.query = QStringLiteral("(");
    const DocumentSearchResponse invalid =
        DocumentSearchService::search(request);
    QVERIFY(!invalid.error.isEmpty());
    QVERIFY(invalid.results.isEmpty());

    // Empty content queries do not scan the disk.
    request.useRegex = false;
    request.query.clear();
    const DocumentSearchResponse empty =
        DocumentSearchService::search(request);
    QVERIFY(empty.error.isEmpty());
    QVERIFY(empty.results.isEmpty());
    QCOMPARE(empty.scannedFiles, 0);

    // Empty file queries also return no files and do not scan the disk.
    request.mode = DocumentSearchMode::Files;
    const DocumentSearchResponse emptyFiles =
        DocumentSearchService::search(request);
    QVERIFY(emptyFiles.error.isEmpty());
    QVERIFY(emptyFiles.results.isEmpty());
    QCOMPARE(emptyFiles.scannedFiles, 0);

    // A pre-cancelled search returns immediately.
    auto cancelled = std::make_shared<std::atomic_bool>(true);
    request.query = QStringLiteral("Nebula");
    const DocumentSearchResponse cancelledResponse =
        DocumentSearchService::search(request, cancelled);
    QVERIFY(cancelledResponse.cancelled);
    QVERIFY(cancelledResponse.results.isEmpty());
}

void MarkdownEditorComponentsTest::filtersSearchResultsByGlob()
{
    QVERIFY(DocumentSearchService::matchesFilters(
        QStringLiteral("notes/a.md"),
        QStringLiteral("a.md"),
        QStringLiteral("*.md"),
        QString(),
        false));
    QVERIFY(!DocumentSearchService::matchesFilters(
        QStringLiteral("notes/a.txt"),
        QStringLiteral("a.txt"),
        QStringLiteral("*.md"),
        QString(),
        false));
    QVERIFY(DocumentSearchService::matchesFilters(
        QStringLiteral("notes/nested/b.md"),
        QStringLiteral("b.md"),
        QStringLiteral("notes/**"),
        QString(),
        false));
    QVERIFY(!DocumentSearchService::matchesFilters(
        QStringLiteral("other/b.md"),
        QStringLiteral("b.md"),
        QStringLiteral("notes/**"),
        QString(),
        false));
    QVERIFY(!DocumentSearchService::matchesFilters(
        QStringLiteral("node_modules/pkg/index.md"),
        QStringLiteral("index.md"),
        QString(),
        QStringLiteral("node_modules"),
        false));
    QVERIFY(DocumentSearchService::matchesFilters(
        QStringLiteral("notes/a.md"),
        QStringLiteral("a.md"),
        QStringLiteral("*.md, *.txt"),
        QString(),
        false));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QDir root(directory.path());
    QVERIFY(root.mkpath(QStringLiteral("notes")));
    QVERIFY(root.mkpath(QStringLiteral("node_modules/pkg")));
    auto writeFile = [&root](
                         const QString& relative,
                         const QByteArray& content) {
        QFile file(root.filePath(relative));
        if (!file.open(QIODevice::WriteOnly)) {
            return false;
        }
        return file.write(content) == content.size();
    };
    QVERIFY(writeFile(
        QStringLiteral("notes/a.md"), "needle in notes\n"));
    QVERIFY(writeFile(
        QStringLiteral("notes/a.txt"), "needle in text\n"));
    QVERIFY(writeFile(
        QStringLiteral("node_modules/pkg/index.md"),
        "needle in dependency\n"));

    DocumentSearchRequest request;
    request.roots = QStringList{directory.path()};
    request.query = QStringLiteral("needle");
    request.includePatterns = QStringLiteral("*.md");
    request.excludePatterns = QStringLiteral("node_modules");

    const DocumentSearchResponse response =
        DocumentSearchService::search(request);
    QVERIFY(response.error.isEmpty());
    QCOMPARE(response.results.size(), 1);
    QCOMPARE(
        response.results.first().fileName, QStringLiteral("a.md"));
    QCOMPARE(response.results.first().line, 1);

    // File search matches the query against the file name and path.
    DocumentSearchRequest fileRequest;
    fileRequest.roots = QStringList{directory.path()};
    fileRequest.query = QStringLiteral("index");
    fileRequest.mode = DocumentSearchMode::Files;
    const DocumentSearchResponse fileResponse =
        DocumentSearchService::search(fileRequest);
    QVERIFY(fileResponse.error.isEmpty());
    QCOMPARE(fileResponse.results.size(), 1);
    QCOMPARE(
        fileResponse.results.first().fileName,
        QStringLiteral("index.md"));
    QCOMPARE(fileResponse.results.first().line, 0);
    QVERIFY(fileResponse.results.first().preview.contains(
        QStringLiteral("node_modules/pkg/index.md")));
}

void MarkdownEditorComponentsTest::buildsSearchPanelAndOpensResult()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QDir root(directory.path());
    QVERIFY(root.mkpath(QStringLiteral("notes")));
    auto writeFile = [&root](
                         const QString& relative,
                         const QByteArray& content) {
        QFile file(root.filePath(relative));
        if (!file.open(QIODevice::WriteOnly)) {
            return false;
        }
        return file.write(content) == content.size();
    };
    QVERIFY(writeFile(
        QStringLiteral("notes/alpha.md"),
        "first line\n"
        "Nebula search hit\n"));
    QVERIFY(writeFile(
        QStringLiteral("notes/beta.md"),
        "Nebula in another note\n"));

    QWidget parent;
    parent.resize(420, 640);
    parent.setAttribute(Qt::WA_DontShowOnScreen, true);
    auto* panel = new SearchPanel(&parent);
    panel->setGeometry(parent.rect());
    parent.show();

    auto* tabs = panel->findChild<QTabBar*>(
        QStringLiteral("SearchModeTabs"));
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 2);
    QCOMPARE(tabs->tabText(0), QStringLiteral("内容搜索"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("文件搜索"));
    for (int index = 0; index < tabs->count(); ++index) {
        QVERIFY(!tabs->tabText(index).contains(
            QStringLiteral("双向")));
    }

    auto* queryEdit = panel->findChild<QLineEdit*>(
        QStringLiteral("SearchQueryEdit"));
    QVERIFY(queryEdit);
    auto* caseButton = panel->findChild<QToolButton*>(
        QStringLiteral("SearchCaseSensitiveButton"));
    auto* wholeWordButton = panel->findChild<QToolButton*>(
        QStringLiteral("SearchWholeWordButton"));
    auto* regexButton = panel->findChild<QToolButton*>(
        QStringLiteral("SearchRegexButton"));
    QVERIFY(caseButton);
    QVERIFY(wholeWordButton);
    QVERIFY(regexButton);
    QCOMPARE(caseButton->text(), QStringLiteral("Aa"));
    QCOMPARE(wholeWordButton->text(), QStringLiteral("ab"));
    QCOMPARE(regexButton->text(), QStringLiteral(".*"));
    auto* includeEdit = panel->findChild<QLineEdit*>(
        QStringLiteral("SearchIncludeEdit"));
    auto* excludeEdit = panel->findChild<QLineEdit*>(
        QStringLiteral("SearchExcludeEdit"));
    auto* queryFrame = panel->findChild<QFrame*>(
        QStringLiteral("SearchQueryFrame"));
    QVERIFY(includeEdit);
    QVERIFY(excludeEdit);
    QVERIFY(queryFrame);

    // The query box and both file filter inputs share one left edge.
    QCoreApplication::processEvents();
    const int queryLeft =
        queryFrame->mapTo(panel, QPoint(0, 0)).x();
    QCOMPARE(
        includeEdit->mapTo(panel, QPoint(0, 0)).x(),
        queryLeft);
    QCOMPARE(
        excludeEdit->mapTo(panel, QPoint(0, 0)).x(),
        queryLeft);
    const auto filterLabels = panel->findChildren<QLabel*>(
        QStringLiteral("SearchFilterLabel"));
    QCOMPARE(filterLabels.size(), 2);
    for (QLabel* label : filterLabels) {
        QCOMPARE(
            label->mapTo(panel, QPoint(0, 0)).x(),
            queryLeft);
    }

    auto* results = panel->findChild<QListWidget*>(
        QStringLiteral("SearchResultList"));
    QVERIFY(results);
    auto* emptyLabel = panel->findChild<QLabel*>(
        QStringLiteral("SearchEmptyLabel"));
    auto* statusLabel = panel->findChild<QLabel*>(
        QStringLiteral("SearchStatusLabel"));
    QVERIFY(emptyLabel);
    QVERIFY(statusLabel);

    panel->setSearchRoots({directory.path()});
    QSignalSpy openSpy(
        panel, &SearchPanel::openResultRequested);

    // File search does not list all files before a query is entered.
    tabs->setCurrentIndex(1);
    QTRY_COMPARE_WITH_TIMEOUT(results->count(), 0, 2000);
    QCOMPARE(
        emptyLabel->text(),
        QStringLiteral("输入文件名或路径搜索笔记"));
    QCOMPARE(
        statusLabel->text(),
        QStringLiteral("输入文件名或路径开始搜索"));
    tabs->setCurrentIndex(0);
    QCoreApplication::processEvents();
    queryEdit->setText(QStringLiteral("Nebula"));
    QTRY_COMPARE_WITH_TIMEOUT(results->count(), 2, 4000);

    QCOMPARE(openSpy.count(), 0);
    const QRect firstRect =
        results->visualItemRect(results->item(0));
    QTest::mouseClick(
        results->viewport(), Qt::LeftButton, Qt::NoModifier,
        firstRect.center());
    QTRY_COMPARE_WITH_TIMEOUT(openSpy.count(), 1, 1000);
    const QList<QVariant> arguments = openSpy.takeFirst();
    QVERIFY(arguments.at(0).toString().endsWith(
        QStringLiteral("alpha.md")));
    QCOMPARE(arguments.at(1).toInt(), 2);
    QCOMPARE(arguments.at(2).toInt(), 0);
    QCOMPARE(arguments.at(3).toInt(), 6);

    // Switching to file search and typing a name opens a file result.
    tabs->setCurrentIndex(1);
    queryEdit->setText(QStringLiteral("beta"));
    QTRY_COMPARE_WITH_TIMEOUT(results->count(), 1, 4000);
    const QRect betaRect =
        results->visualItemRect(results->item(0));
    QTest::mouseClick(
        results->viewport(), Qt::LeftButton, Qt::NoModifier,
        betaRect.center());
    QTRY_COMPARE_WITH_TIMEOUT(openSpy.count(), 1, 1000);
    const QList<QVariant> fileArguments = openSpy.takeFirst();
    QVERIFY(fileArguments.at(0).toString().endsWith(
        QStringLiteral("beta.md")));
    QCOMPARE(fileArguments.at(1).toInt(), 0);

    // Clearing a file query returns to the prompt instead of
    // listing all files.
    tabs->setCurrentIndex(1);
    queryEdit->clear();
    QTRY_COMPARE_WITH_TIMEOUT(results->count(), 0, 2000);
    QCOMPARE(
        emptyLabel->text(),
        QStringLiteral("输入文件名或路径搜索笔记"));
    QCOMPARE(
        statusLabel->text(),
        QStringLiteral("输入文件名或路径开始搜索"));

    // Clearing the content query empties the result list.
    tabs->setCurrentIndex(0);
    QTRY_COMPARE_WITH_TIMEOUT(results->count(), 0, 2000);
    QCOMPARE(
        emptyLabel->text(),
        QStringLiteral("输入关键词搜索笔记内容"));
}

void MarkdownEditorComponentsTest::loadsBuiltInSkillResources()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    Nebula::Skills::Runtime runtime(
        QStringLiteral(":/markdown-editor/resources/skills"),
        directory.filePath(QStringLiteral("skills")),
        directory.filePath(QStringLiteral("enabled.json")));
    QString error;
    QVERIFY2(runtime.refresh({}, &error), qPrintable(error));
    QCOMPARE(runtime.skills().size(), 9);
    const QStringList expectedIds = {
        QStringLiteral("technical-document-review"),
        QStringLiteral("markdown-copy-polish"),
        QStringLiteral("nebula-markdown-authoring"),
        QStringLiteral("nebula-document-editing"),
        QStringLiteral("nebula-data-analysis"),
        QStringLiteral("nebula-data-visualization"),
        QStringLiteral("nebula-diagram-authoring"),
        QStringLiteral("nebula-visual-design"),
        QStringLiteral("nebula-skill-authoring")
    };
    for (const QString& id : expectedIds) {
        const Nebula::Skills::Skill* skill = runtime.find(id);
        QVERIFY2(skill, qPrintable(id));
        QVERIFY(!skill->instructions.trimmed().isEmpty());
    }
    const Nebula::Skills::Skill* markdown =
        runtime.find(QStringLiteral("nebula-markdown-authoring"));
    QVERIFY(markdown);
    QCOMPARE(markdown->editorActions.size(), 3);
    QCOMPARE(markdown->resources.size(), 1);
    QCOMPARE(
        markdown->resources.first().title,
        QStringLiteral("Nebula Markdown 语法参考"));
    QVERIFY(runtime.readResource(
        markdown->id,
        QStringLiteral("references/syntax.md"))
                .contains(QStringLiteral("基础格式")));
    QCOMPARE(
        markdown->editorActions.at(1).id,
        QStringLiteral("normalize-selection"));
}

void MarkdownEditorComponentsTest::loadsEditorReadme()
{
    QFile readme(
        QStringLiteral(":/markdown-editor/README.md"));
    QVERIFY(readme.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString content =
        QString::fromUtf8(readme.readAll());
    QVERIFY(content.startsWith(
        QStringLiteral("# Nebula Markdown Editor")));
    QVERIFY(content.size() > 1000);
}

QTEST_MAIN(MarkdownEditorComponentsTest)

#include "tst_markdown_editor_components.moc"
