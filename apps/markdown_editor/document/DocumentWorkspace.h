#pragma once

#include <QFont>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVector>

class MarkdownHighlighter;
class HtmlHighlighter;
class StructuredDataHighlighter;
class QTextDocument;
class QToolButton;

class DocumentWorkspace final : public QObject
{
    Q_OBJECT

public:
    enum class Type {
        Markdown,
        Html,
        Text,
        Json,
        Xml,
        Pdf,
        Image,
        Video,
        AiConversation,
        AiExtensions,
        WebExtension,
        OfficeDocument,
        PluginDocument,
        RelationshipGraph,
        Settings
    };

    struct Tab {
        quint64 id = 0;
        QTextDocument* document = nullptr;
        MarkdownHighlighter* highlighter = nullptr;
        HtmlHighlighter* htmlHighlighter = nullptr;
        StructuredDataHighlighter* structuredHighlighter = nullptr;
        Type type = Type::Markdown;
        QString conversationId;
        QString extensionId;
        QString filePath;
        QString savedContent;
        QString title;
        QPointer<QToolButton> closeButton;
        int cursorPosition = 0;
        int scrollValue = 0;
        qreal previewScrollRatio = 0.0;
        bool dirty = false;
        bool loading = false;
        quint64 loadSerial = 0;
        QString loadContent;
        int loadOffset = 0;
    };

    explicit DocumentWorkspace(QObject* parent = nullptr);
    ~DocumentWorkspace() override;

    int add(const QString& content,
            const QString& filePath,
            const QString& title,
            Type type,
            const QString& conversationId,
            bool loading,
            const QFont& font,
            const QString& extensionId = QString());
    void removeAt(int index);
    void clear();
    Tab* resetTab(int index, const QFont& font);
    void move(int from, int to);

    int count() const;
    bool isEmpty() const;
    Tab* at(int index);
    const Tab* at(int index) const;
    int indexOf(const Tab* tab) const;
    int indexOfId(quint64 id) const;
    int indexOfType(Type type) const;
    int indexOfDocument(const QTextDocument* document) const;
    Tab* findByLoadSerial(quint64 serial);

    int currentIndex() const;
    void setCurrentIndex(int index);
    QString currentFilePath() const;
    void setCurrentFilePath(const QString& filePath);
    QString currentSavedContent() const;
    void setCurrentSavedContent(const QString& content);
    bool currentDirty() const;
    void setCurrentDirty(bool dirty);

    quint64 beginLargeLoad(
        int index,
        const QString& content,
        int initialOffset);
    void finishLargeLoad(int index);
    bool updatePaths(
        const QString& oldPath,
        const QString& newPath,
        bool directory);
    bool detachPath(
        const QString& path, bool directory);

private:
    QString nextUntitledTitle(Type type = Type::Markdown);

    QVector<Tab*> m_tabs;
    int m_currentIndex = -1;
    int m_untitledSequence = 1;
    quint64 m_nextTabId = 1;
    quint64 m_nextLoadSerial = 1;
};
