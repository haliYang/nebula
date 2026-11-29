#include "ai/ConversationController.h"
#include "ai/ConversationPanel.h"
#include "ai/SharedAiConfig.h"
#include "document/DocumentSessionStore.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentWorkspace.h"
#include "editor/MarkdownEditorCommands.h"
#include "notebooks/NotebookRepository.h"
#include "notebooks/NotebookPanel.h"
#include "preview/OutlineParser.h"
#include "preview/PreviewDocumentBuilder.h"
#include "ui/EditorViewActions.h"
#include "ui/FormattingToolBar.h"

#include <QAction>
#include <QActionGroup>
#include <QDir>
#include <QFileInfo>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QSignalSpy>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>

class MarkdownEditorComponentsTest : public QObject
{
    Q_OBJECT

private slots:
    void parsesMarkdownHeadings();
    void ignoresHeadingsInsideFences();
    void injectsSequentialHeadingAnchors();
    void loadsPreviewResources();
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
