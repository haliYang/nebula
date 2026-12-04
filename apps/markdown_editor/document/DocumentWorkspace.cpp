#include "DocumentWorkspace.h"

#include "DocumentTypes.h"

#include <QDir>
#include <QFileInfo>
#include <QPlainTextDocumentLayout>
#include <QRegularExpression>
#include <QTextDocument>

namespace {
QString normalizedPath(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    return QDir::cleanPath(
        QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath()));
}

Qt::CaseSensitivity pathCaseSensitivity()
{
#ifdef Q_OS_WIN
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

bool pathsEqual(const QString& left, const QString& right)
{
    return QString::compare(
               normalizedPath(left), normalizedPath(right),
               pathCaseSensitivity()) == 0;
}

bool pathIsEqualOrChild(
    const QString& path, const QString& parentPath)
{
    const QString candidate = normalizedPath(path);
    const QString parent = normalizedPath(parentPath);
    if (candidate.isEmpty() || parent.isEmpty()) {
        return false;
    }
    if (QString::compare(
            candidate, parent, pathCaseSensitivity()) == 0) {
        return true;
    }
    const QString prefix = parent.endsWith(QLatin1Char('/'))
        ? parent : parent + QLatin1Char('/');
    return candidate.startsWith(prefix, pathCaseSensitivity());
}
} // namespace

DocumentWorkspace::DocumentWorkspace(QObject* parent)
    : QObject(parent)
{
}

DocumentWorkspace::~DocumentWorkspace()
{
    clear();
}

int DocumentWorkspace::add(
    const QString& content,
    const QString& filePath,
    const QString& title,
    Type type,
    const QString& conversationId,
    bool loading,
    const QFont& font,
    const QString& extensionId)
{
    auto* tab = new Tab;
    tab->id = m_nextTabId++;
    tab->document = new QTextDocument;
    tab->document->setDocumentLayout(
        new QPlainTextDocumentLayout(tab->document));
    tab->document->setDefaultFont(font);
    tab->type = type;
    tab->conversationId = conversationId;
    tab->extensionId = extensionId;
    tab->filePath = filePath;
    tab->savedContent = content;
    tab->loading = loading;
    if (type == Type::AiConversation) {
        tab->title = tr("NEBULA");
    } else if (type == Type::AiExtensions) {
        tab->title = tr("扩展中心");
    } else if (type == Type::WebExtension) {
        tab->title = title.isEmpty()
            ? tr("插件") : title;
    } else if (type == Type::OfficeDocument) {
        tab->title = title.isEmpty()
            ? tr("Office 文档") : title;
    } else if (type == Type::PluginDocument) {
        tab->title = title.isEmpty()
            ? tr("插件文档") : title;
    } else if (type == Type::RelationshipGraph) {
        tab->title = tr("关系图谱");
    } else if (type == Type::Settings) {
        tab->title = tr("设置");
    } else {
        tab->title = title.isEmpty()
            ? (filePath.isEmpty()
                   ? nextUntitledTitle(type)
                   : QFileInfo(filePath).fileName())
            : title;
        const QRegularExpressionMatch restoredUntitled =
            QRegularExpression(
                QStringLiteral(
                    "^未命名\\s+(\\d+)\\.(?:md|html|txt)$"),
                QRegularExpression::CaseInsensitiveOption)
                .match(tab->title);
        if (restoredUntitled.hasMatch()) {
            m_untitledSequence = qMax(
                m_untitledSequence,
                restoredUntitled.captured(1).toInt() + 1);
        }
    }
    tab->document->setPlainText(content);
    m_tabs.append(tab);
    return m_tabs.size() - 1;
}

void DocumentWorkspace::removeAt(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }
    Tab* tab = m_tabs.takeAt(index);
    delete tab->document;
    delete tab;
    if (m_tabs.isEmpty()) {
        m_currentIndex = -1;
    } else if (index < m_currentIndex) {
        --m_currentIndex;
    } else if (index == m_currentIndex) {
        m_currentIndex = qMin(index, m_tabs.size() - 1);
    }
}

void DocumentWorkspace::clear()
{
    for (Tab* tab : m_tabs) {
        delete tab->document;
        delete tab;
    }
    m_tabs.clear();
    m_currentIndex = -1;
}

DocumentWorkspace::Tab* DocumentWorkspace::resetTab(
    int index, const QFont& font)
{
    Tab* tab = at(index);
    if (!tab) {
        return nullptr;
    }
    tab->document->clear();
    tab->document->setDefaultFont(font);
    tab->filePath.clear();
    tab->savedContent.clear();
    tab->title = nextUntitledTitle();
    tab->type = Type::Markdown;
    tab->conversationId.clear();
    tab->extensionId.clear();
    tab->dirty = false;
    tab->cursorPosition = 0;
    tab->scrollValue = 0;
    tab->loading = false;
    tab->loadSerial = 0;
    tab->loadContent.clear();
    tab->loadOffset = 0;
    return tab;
}

void DocumentWorkspace::move(int from, int to)
{
    if (from < 0 || from >= m_tabs.size()
        || to < 0 || to >= m_tabs.size()
        || from == to) {
        return;
    }
    Tab* current = at(m_currentIndex);
    m_tabs.move(from, to);
    if (current) {
        m_currentIndex = indexOf(current);
    }
}

int DocumentWorkspace::count() const
{
    return m_tabs.size();
}

bool DocumentWorkspace::isEmpty() const
{
    return m_tabs.isEmpty();
}

DocumentWorkspace::Tab* DocumentWorkspace::at(int index)
{
    return index >= 0 && index < m_tabs.size()
        ? m_tabs.at(index) : nullptr;
}

const DocumentWorkspace::Tab* DocumentWorkspace::at(int index) const
{
    return index >= 0 && index < m_tabs.size()
        ? m_tabs.at(index) : nullptr;
}

int DocumentWorkspace::indexOf(const Tab* tab) const
{
    return m_tabs.indexOf(const_cast<Tab*>(tab));
}

int DocumentWorkspace::indexOfId(quint64 id) const
{
    if (id == 0) {
        return -1;
    }
    for (int index = 0; index < m_tabs.size(); ++index) {
        if (m_tabs.at(index)->id == id) {
            return index;
        }
    }
    return -1;
}

int DocumentWorkspace::indexOfType(Type type) const
{
    for (int index = 0; index < m_tabs.size(); ++index) {
        if (m_tabs.at(index)->type == type) {
            return index;
        }
    }
    return -1;
}

int DocumentWorkspace::indexOfDocument(
    const QTextDocument* document) const
{
    if (!document) {
        return -1;
    }
    for (int index = 0; index < m_tabs.size(); ++index) {
        if (m_tabs.at(index)->document == document) {
            return index;
        }
    }
    return -1;
}

DocumentWorkspace::Tab* DocumentWorkspace::findByLoadSerial(
    quint64 serial)
{
    if (serial == 0) {
        return nullptr;
    }
    for (Tab* tab : m_tabs) {
        if (tab->loadSerial == serial) {
            return tab;
        }
    }
    return nullptr;
}

int DocumentWorkspace::currentIndex() const
{
    return m_currentIndex;
}

void DocumentWorkspace::setCurrentIndex(int index)
{
    m_currentIndex = index >= 0 && index < m_tabs.size()
        ? index : -1;
}

QString DocumentWorkspace::currentFilePath() const
{
    const Tab* tab = at(currentIndex());
    return tab ? tab->filePath : QString();
}

void DocumentWorkspace::setCurrentFilePath(const QString& filePath)
{
    if (Tab* tab = at(currentIndex())) {
        tab->filePath = filePath;
    }
}

QString DocumentWorkspace::currentSavedContent() const
{
    const Tab* tab = at(currentIndex());
    return tab ? tab->savedContent : QString();
}

void DocumentWorkspace::setCurrentSavedContent(const QString& content)
{
    if (Tab* tab = at(currentIndex())) {
        tab->savedContent = content;
    }
}

bool DocumentWorkspace::currentDirty() const
{
    const Tab* tab = at(currentIndex());
    return tab && tab->dirty;
}

void DocumentWorkspace::setCurrentDirty(bool dirty)
{
    if (Tab* tab = at(currentIndex())) {
        tab->dirty = dirty;
    }
}

quint64 DocumentWorkspace::beginLargeLoad(
    int index,
    const QString& content,
    int initialOffset)
{
    Tab* tab = at(index);
    if (!tab) {
        return 0;
    }
    tab->savedContent = content;
    tab->dirty = false;
    tab->loading = true;
    tab->loadContent = content;
    tab->loadOffset =
        qBound(0, initialOffset, content.size());
    tab->loadSerial = m_nextLoadSerial++;
    return tab->loadSerial;
}

void DocumentWorkspace::finishLargeLoad(int index)
{
    Tab* tab = at(index);
    if (!tab) {
        return;
    }
    tab->loading = false;
    tab->loadSerial = 0;
    tab->loadContent.clear();
    tab->loadOffset = 0;
    tab->dirty = false;
    tab->savedContent.clear();
}

bool DocumentWorkspace::updatePaths(
    const QString& oldPath,
    const QString& newPath,
    bool directory)
{
    const QString normalizedOld = normalizedPath(oldPath);
    const QString normalizedNew = normalizedPath(newPath);
    bool changed = false;
    for (Tab* tab : m_tabs) {
        if (tab->filePath.isEmpty()) {
            continue;
        }
        const QString tabPath = normalizedPath(tab->filePath);
        const bool affected = directory
            ? pathIsEqualOrChild(tabPath, normalizedOld)
            : pathsEqual(tabPath, normalizedOld);
        if (!affected) {
            continue;
        }
        const QString suffix = directory
            ? tabPath.mid(normalizedOld.size())
            : QString();
        tab->filePath = normalizedNew + suffix;
        tab->title = QFileInfo(tab->filePath).fileName();
        if (!directory) {
            tab->type = DocumentTypes::fromPath(
                tab->filePath, tab->type);
        }
        changed = true;
    }
    return changed;
}

bool DocumentWorkspace::detachPath(
    const QString& path, bool directory)
{
    const QString normalizedDeleted = normalizedPath(path);
    bool changed = false;
    for (Tab* tab : m_tabs) {
        if (tab->filePath.isEmpty()) {
            continue;
        }
        const QString tabPath = normalizedPath(tab->filePath);
        const bool affected = directory
            ? pathIsEqualOrChild(tabPath, normalizedDeleted)
            : pathsEqual(tabPath, normalizedDeleted);
        if (!affected) {
            continue;
        }
        tab->filePath.clear();
        tab->savedContent.clear();
        tab->dirty = true;
        changed = true;
    }
    return changed;
}

QString DocumentWorkspace::nextUntitledTitle(Type type)
{
    return tr("未命名 %1%2")
        .arg(m_untitledSequence++)
        .arg(DocumentTypes::extension(type));
}
