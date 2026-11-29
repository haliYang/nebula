#include "NotebookWorkflow.h"

#include "NotebookRepository.h"
#include "NewNoteDialog.h"
#include "../document/DocumentTypes.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSaveFile>

namespace {
QString safeEntryName(QString value)
{
    value = value.trimmed();
    value.replace(QRegularExpression(
        QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1F]")),
        QStringLiteral("_"));
    while (value.endsWith(QLatin1Char('.'))
           || value.endsWith(QLatin1Char(' '))) {
        value.chop(1);
    }
    return value;
}

QString normalizedPath(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    return QDir::cleanPath(
        QDir::fromNativeSeparators(
            QFileInfo(path).absoluteFilePath()));
}

Qt::CaseSensitivity pathSensitivity()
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
               pathSensitivity()) == 0;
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
            candidate, parent, pathSensitivity()) == 0) {
        return true;
    }
    const QString prefix = parent.endsWith(QLatin1Char('/'))
        ? parent : parent + QLatin1Char('/');
    return candidate.startsWith(prefix, pathSensitivity());
}
} // namespace

NotebookWorkflow::NotebookWorkflow(
    NotebookRepository* repository,
    NotebookPanel* panel,
    QWidget* dialogParent,
    QObject* parent)
    : QObject(parent)
    , m_repository(repository)
    , m_panel(panel)
    , m_dialogParent(dialogParent)
{
}

void NotebookWorkflow::createNotebook()
{
    bool accepted = false;
    const QString name = QInputDialog::getText(
        m_dialogParent, tr("新建笔记本"), tr("笔记本名称："),
        QLineEdit::Normal, tr("我的新笔记本"), &accepted).trimmed();
    if (!accepted || name.isEmpty()) {
        return;
    }
    const QString safeName = safeEntryName(name);
    if (safeName.isEmpty()) {
        return;
    }
    const QString baseDirectory =
        m_repository->defaultNotebookRoot();
    QDir().mkpath(baseDirectory);
    QString rootPath = QDir(baseDirectory).filePath(safeName);
    int suffix = 2;
    while (QFileInfo::exists(rootPath)) {
        rootPath = QDir(baseDirectory).filePath(
            QStringLiteral("%1 %2").arg(safeName).arg(suffix++));
    }
    if (!QDir().mkpath(rootPath)) {
        QMessageBox::warning(
            m_dialogParent, tr("无法创建笔记本"),
            tr("无法创建目录：%1")
                .arg(QDir::toNativeSeparators(rootPath)));
        return;
    }
    m_repository->append(name, rootPath);
    QString error;
    if (!m_repository->save(&error)) {
        QMessageBox::warning(
            m_dialogParent, tr("无法保存笔记本"),
            error);
    }
    emit notebooksChanged();
    emit notebooksPageRequested();
}

void NotebookWorkflow::addExistingNotebook()
{
    const QString rootPath = QFileDialog::getExistingDirectory(
        m_dialogParent, tr("选择笔记本文件夹"));
    if (rootPath.isEmpty()) {
        return;
    }
    const QString absolutePath = QDir(rootPath).absolutePath();
    if (m_repository->containsRoot(absolutePath)) {
        QMessageBox::information(
            m_dialogParent, tr("笔记本已存在"),
            tr("该文件夹已经作为笔记本添加。"));
        return;
    }
    QString name = QFileInfo(absolutePath).fileName();
    if (name.isEmpty()) {
        name = tr("未命名笔记本");
    }
    m_repository->append(name, absolutePath);
    QString error;
    if (!m_repository->save(&error)) {
        QMessageBox::warning(
            m_dialogParent, tr("无法保存笔记本"), error);
    }
    emit notebooksChanged();
    emit notebooksPageRequested();
}

void NotebookWorkflow::createFolder()
{
    const QString parentPath = selectedDirectory();
    if (parentPath.isEmpty()) {
        return;
    }
    bool accepted = false;
    const QString name = QInputDialog::getText(
        m_dialogParent, tr("新建文件夹"), tr("文件夹名称："),
        QLineEdit::Normal, tr("新建文件夹"), &accepted).trimmed();
    const QString safeName = safeEntryName(name);
    if (!accepted || safeName.isEmpty()) {
        return;
    }
    const QString path = QDir(parentPath).filePath(safeName);
    if (!QDir().mkpath(path)) {
        QMessageBox::warning(
            m_dialogParent, tr("无法创建文件夹"),
            tr("无法创建目录：%1")
                .arg(QDir::toNativeSeparators(path)));
        return;
    }
    emit notebooksChanged();
}

void NotebookWorkflow::createNote()
{
    const QString parentPath = selectedDirectory();
    if (parentPath.isEmpty()) {
        return;
    }
    QString name;
    DocumentWorkspace::Type type =
        DocumentWorkspace::Type::Markdown;
    if (!NewNoteDialog::getNoteInfo(
            m_dialogParent, &name, &type, tr("新笔记"))) {
        return;
    }
    name = safeEntryName(name);
    if (name.isEmpty()) {
        return;
    }
    name = DocumentTypes::normalizedFileName(name, type);
    const QString path = QDir(parentPath).filePath(name);
    if (QFileInfo::exists(path)) {
        QMessageBox::information(
            m_dialogParent, tr("笔记已存在"),
            tr("同目录下已经存在：%1").arg(name));
        return;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(
            m_dialogParent, tr("无法创建笔记"),
            tr("无法写入：%1")
                .arg(QDir::toNativeSeparators(path)));
        return;
    }
    const QString title = QFileInfo(name).completeBaseName();
    file.write(DocumentTypes::defaultContent(type, title).toUtf8());
    if (!file.commit()) {
        return;
    }
    emit notebooksChanged();
    emit openNoteRequested(path);
}

void NotebookWorkflow::renameItem(
    const QString& oldPath, int nodeType)
{
    if (oldPath.isEmpty()) {
        return;
    }
    if (nodeType
        == static_cast<int>(NotebookPanel::NodeType::Notebook)) {
        NotebookInfo* notebook = m_repository->findRoot(oldPath);
        const QString currentName = notebook
            ? notebook->name : QFileInfo(oldPath).fileName();
        bool accepted = false;
        const QString name = QInputDialog::getText(
            m_dialogParent, tr("重命名笔记本"), tr("笔记本名称："),
            QLineEdit::Normal, currentName, &accepted).trimmed();
        if (!accepted || name.isEmpty() || name == currentName) {
            return;
        }
        notebook = m_repository->findRoot(oldPath);
        if (!notebook) {
            return;
        }
        notebook->name = name;
        QString error;
        if (!m_repository->save(&error)) {
            QMessageBox::warning(
                m_dialogParent, tr("无法保存笔记本"), error);
        }
        emit notebooksChanged();
        emit statusMessage(
            tr("已将笔记本重命名为“%1”").arg(name), 3000);
        return;
    }

    const QFileInfo oldInfo(oldPath);
    const bool directory = oldInfo.isDir();
    bool accepted = false;
    const QString enteredName = QInputDialog::getText(
        m_dialogParent, tr("重命名"), tr("新名称："),
        QLineEdit::Normal, oldInfo.fileName(), &accepted).trimmed();
    if (!accepted || enteredName.isEmpty()) {
        return;
    }
    QString newName = safeEntryName(enteredName);
    if (newName.isEmpty()) {
        return;
    }
    if (!directory) {
        const QString suffix = QFileInfo(newName).suffix().toLower();
        if (suffix.isEmpty()) {
            newName += oldInfo.suffix().isEmpty()
                ? QStringLiteral(".md")
                : QLatin1Char('.') + oldInfo.suffix();
        } else if (suffix != QStringLiteral("md")
                   && suffix != QStringLiteral("markdown")
                   && suffix != QStringLiteral("mdown")
                   && suffix != QStringLiteral("html")
                   && suffix != QStringLiteral("htm")
                   && suffix != QStringLiteral("txt")
                   && suffix != QStringLiteral("text")) {
            QMessageBox::warning(
                m_dialogParent, tr("无法重命名"),
                tr("笔记必须使用 .md、.markdown、.mdown、"
                   ".html、.htm 或 .txt 扩展名。"));
            return;
        }
    }
    const QString newPath = oldInfo.dir().filePath(newName);
    if (pathsEqual(oldPath, newPath)) {
        return;
    }
    if (QFileInfo::exists(newPath)) {
        QMessageBox::information(
            m_dialogParent, tr("名称已存在"),
            tr("同一位置已经存在：%1").arg(newName));
        return;
    }
    const bool renamed = directory
        ? QDir().rename(oldPath, newPath)
        : QFile::rename(oldPath, newPath);
    if (!renamed) {
        QMessageBox::warning(
            m_dialogParent, tr("无法重命名"),
            tr("无法将“%1”重命名为“%2”。")
                .arg(oldInfo.fileName(), newName));
        return;
    }
    emit pathRenamed(oldPath, newPath, directory);
    emit notebooksChanged();
    if (m_panel) {
        m_panel->selectPath(newPath);
    }
    emit statusMessage(
        tr("已重命名为“%1”").arg(newName), 3000);
}

void NotebookWorkflow::deleteItem(
    const QString& path, int nodeType)
{
    if (path.isEmpty()) {
        return;
    }
    if (nodeType
        == static_cast<int>(NotebookPanel::NodeType::Notebook)) {
        const NotebookInfo* notebook =
            m_repository->findRoot(path);
        if (!notebook) {
            return;
        }
        const QString name = notebook->name;
        const auto choice = QMessageBox::question(
            m_dialogParent, tr("移除笔记本"),
            tr("确定要从列表中移除笔记本“%1”吗？\n\n"
               "此操作不会删除磁盘中的文件夹。").arg(name),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (choice == QMessageBox::Yes) {
            m_repository->removeRoot(path);
            QString error;
            if (!m_repository->save(&error)) {
                QMessageBox::warning(
                    m_dialogParent, tr("无法保存笔记本"), error);
            }
            emit notebooksChanged();
            emit statusMessage(
                tr("已从列表中移除笔记本“%1”").arg(name), 3000);
        }
        return;
    }

    const QFileInfo info(path);
    const bool directory = info.isDir();
    const QString canonicalPath = info.canonicalFilePath().isEmpty()
        ? normalizedPath(path)
        : normalizedPath(info.canonicalFilePath());
    bool withinNotebook = false;
    for (const NotebookInfo& notebook : m_repository->notebooks()) {
        const QFileInfo rootInfo(notebook.rootPath);
        const QString root = rootInfo.canonicalFilePath().isEmpty()
            ? normalizedPath(notebook.rootPath)
            : normalizedPath(rootInfo.canonicalFilePath());
        if (pathIsEqualOrChild(canonicalPath, root)) {
            withinNotebook = true;
            break;
        }
    }
    if (!withinNotebook) {
        QMessageBox::warning(
            m_dialogParent, tr("无法删除"),
            tr("该节点不在已注册的笔记本目录中，已阻止删除。"));
        return;
    }
    if (directory && info.isSymLink()) {
        QMessageBox::warning(
            m_dialogParent, tr("无法删除"),
            tr("为避免误删链接目标，当前版本不会递归删除"
               "符号链接文件夹。"));
        return;
    }
    const QString prompt = directory
        ? tr("确定要永久删除文件夹“%1”及其中的全部内容吗？\n\n"
             "此操作无法撤销。")
        : tr("确定要永久删除笔记“%1”吗？\n\n此操作无法撤销。");
    if (QMessageBox::question(
            m_dialogParent,
            directory ? tr("删除文件夹") : tr("删除笔记"),
            prompt.arg(info.fileName()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const bool removed = directory
        ? QDir(path).removeRecursively()
        : QFile::remove(path);
    if (!removed) {
        QMessageBox::warning(
            m_dialogParent, tr("无法删除"),
            tr("无法删除：%1")
                .arg(QDir::toNativeSeparators(path)));
        return;
    }
    emit pathDeleted(path, directory);
    emit notebooksChanged();
    emit statusMessage(
        tr("已删除“%1”").arg(info.fileName()), 3000);
}

QString NotebookWorkflow::selectedDirectory() const
{
    return m_panel
        ? m_panel->selectedDirectory(m_repository->firstRootPath())
        : QString();
}
