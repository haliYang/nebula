#include "ai/ConversationController.h"
#include "ai/ConversationPanel.h"
#include "ai/SharedAiConfig.h"
#include "HtmlHighlighter.h"
#include "MarkdownHighlighter.h"
#include "document/DocumentSessionStore.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentWorkspace.h"
#include "document/DocumentTypes.h"
#include "editor/MarkdownEditorCommands.h"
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
#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QMainWindow>
#include <QLineEdit>
#include <QPlainTextEdit>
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
}

class MarkdownEditorComponentsTest : public QObject
{
    Q_OBJECT

private slots:
    void parsesMarkdownHeadings();
    void ignoresHeadingsInsideFences();
    void injectsSequentialHeadingAnchors();
    void loadsPreviewResources();
    void highlightsRichMarkdownSyntax();
    void keepsCodeFencesSemantic();
    void recognizesDocumentTypes();
    void newNoteDialogOffersDocumentTypes();
    void highlightsHtmlSource();
    void previewsInteractiveHtmlAndNavigates();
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
    QCOMPARE(typeCombo->count(), 3);
    QCOMPARE(dialog.noteType(), DocumentWorkspace::Type::Markdown);
    typeCombo->setCurrentIndex(1);
    QCOMPARE(dialog.noteType(), DocumentWorkspace::Type::Html);
    QCOMPARE(dialog.noteName(), QStringLiteral("新笔记.html"));
    typeCombo->setCurrentIndex(2);
    QCOMPARE(dialog.noteType(), DocumentWorkspace::Type::Text);
    QCOMPARE(dialog.noteName(), QStringLiteral("新笔记.txt"));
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
    QCOMPARE(actions.layoutGroup()->actions().size(), 3);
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
