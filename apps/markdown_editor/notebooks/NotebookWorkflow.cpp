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
#include <functional>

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

QString uniqueChildPath(
    const QString& directory, const QString& preferredName,
    bool directoryTarget)
{
    QDir parent(directory);
    const QFileInfo nameInfo(preferredName);
    const QString suffix = directoryTarget
        ? QString() : nameInfo.completeSuffix();
    const QString baseName = directoryTarget
        ? preferredName
        : (suffix.isEmpty()
               ? preferredName : nameInfo.completeBaseName());
    QString candidate = parent.filePath(preferredName);
    int copyIndex = 2;
    while (QFileInfo::exists(candidate)) {
        const QString copyName = suffix.isEmpty()
            ? NotebookWorkflow::tr("%1 (%2)")
                  .arg(baseName).arg(copyIndex++)
            : NotebookWorkflow::tr("%1 (%2).%3")
                  .arg(baseName).arg(copyIndex++).arg(suffix);
        candidate = parent.filePath(copyName);
    }
    return candidate;
}

bool copyDirectoryContents(
    const QString& sourcePath, const QString& destinationPath,
    int* copiedFiles, QStringList* errors)
{
    if (!QDir().mkpath(destinationPath)) {
        errors->append(
            NotebookWorkflow::tr("无法创建目录：%1")
                .arg(QDir::toNativeSeparators(destinationPath)));
        return false;
    }
    const QFileInfoList entries =
        QDir(sourcePath).entryInfoList(
            QDir::Dirs | QDir::Files | QDir::Hidden
                | QDir::NoDotAndDotDot | QDir::NoSymLinks,
            QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo& entry : entries) {
        const QString targetPath =
            QDir(destinationPath).filePath(entry.fileName());
        if (entry.isDir()) {
            if (!copyDirectoryContents(
                    entry.absoluteFilePath(), targetPath,
                    copiedFiles, errors)) {
                return false;
            }
        } else if (entry.isFile()) {
            if (!QFile::copy(entry.absoluteFilePath(), targetPath)) {
                errors->append(
                    NotebookWorkflow::tr("无法复制：%1")
                        .arg(QDir::toNativeSeparators(
                            entry.absoluteFilePath())));
                return false;
            }
            ++(*copiedFiles);
        }
    }
    return true;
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
        m_dialogParent, tr("新建知识库"), tr("知识库名称："),
        QLineEdit::Normal, tr("我的新知识库"), &accepted).trimmed();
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
            m_dialogParent, tr("无法创建知识库"),
            tr("无法创建目录：%1")
                .arg(QDir::toNativeSeparators(rootPath)));
        return;
    }
    m_repository->append(name, rootPath);
    QString error;
    if (!m_repository->save(&error)) {
        QMessageBox::warning(
            m_dialogParent, tr("无法保存知识库"),
            error);
    }
    emit notebooksChanged();
    emit notebooksPageRequested();
}

void NotebookWorkflow::addExistingNotebook()
{
    const QString rootPath = QFileDialog::getExistingDirectory(
        m_dialogParent, tr("选择知识库文件夹"));
    if (rootPath.isEmpty()) {
        return;
    }
    const QString absolutePath = QDir(rootPath).absolutePath();
    if (m_repository->containsRoot(absolutePath)) {
        QMessageBox::information(
            m_dialogParent, tr("知识库已存在"),
            tr("该文件夹已经作为知识库添加。"));
        return;
    }
    QString name = QFileInfo(absolutePath).fileName();
    if (name.isEmpty()) {
        name = tr("未命名知识库");
    }
    m_repository->append(name, absolutePath);
    QString error;
    if (!m_repository->save(&error)) {
        QMessageBox::warning(
            m_dialogParent, tr("无法保存知识库"), error);
    }
    emit notebooksChanged();
    emit notebooksPageRequested();
}

void NotebookWorkflow::importNotes()
{
    const QString targetDirectory = selectedDirectory();
    if (targetDirectory.isEmpty()) {
        return;
    }
    const QStringList sourcePaths = QFileDialog::getOpenFileNames(
        m_dialogParent, tr("导入笔记"), QString(),
        DocumentTypes::fileFilter());
    if (sourcePaths.isEmpty()) {
        return;
    }

    QStringList importedPaths;
    QStringList skippedNames;
    QStringList errors;
    for (const QString& sourcePath : sourcePaths) {
        const QFileInfo sourceInfo(sourcePath);
        if (!sourceInfo.isFile()
            || !DocumentTypes::isSupportedPath(sourcePath)) {
            skippedNames.append(sourceInfo.fileName());
            continue;
        }
        QString destinationPath = QDir(targetDirectory).filePath(
            sourceInfo.fileName());
        if (pathsEqual(sourcePath, destinationPath)) {
            skippedNames.append(sourceInfo.fileName());
            continue;
        }
        destinationPath = uniqueChildPath(
            targetDirectory, sourceInfo.fileName(), false);
        if (!QFile::copy(sourcePath, destinationPath)) {
            errors.append(
                tr("无法复制：%1")
                    .arg(QDir::toNativeSeparators(sourcePath)));
            continue;
        }
        importedPaths.append(destinationPath);
    }

    if (!importedPaths.isEmpty()) {
        emit notebooksChanged();
        if (m_panel) {
            m_panel->selectPath(importedPaths.first());
        }
        emit openNoteRequested(importedPaths.first());
    } else if (errors.isEmpty()) {
        QMessageBox::information(
            m_dialogParent, tr("没有可导入的文件"),
            tr("所选文件格式不受支持，或已经位于目标文件夹中。"));
    }
    if (!errors.isEmpty()) {
        QMessageBox::warning(
            m_dialogParent, tr("部分文件导入失败"),
            errors.mid(0, 8).join(QLatin1Char('\n')));
    }
    emit statusMessage(
        tr("已导入 %1 个文件，跳过 %2 个文件")
            .arg(importedPaths.size())
            .arg(skippedNames.size()),
        4000);
}

void NotebookWorkflow::importFolder()
{
    const QString targetDirectory = selectedDirectory();
    if (targetDirectory.isEmpty()) {
        return;
    }
    const QString sourcePath = QFileDialog::getExistingDirectory(
        m_dialogParent, tr("导入文件夹"));
    if (sourcePath.isEmpty()) {
        return;
    }
    const QString source = normalizedPath(sourcePath);
    const QString target = normalizedPath(targetDirectory);
    if (pathIsEqualOrChild(target, source)) {
        QMessageBox::warning(
            m_dialogParent, tr("无法导入文件夹"),
            tr("不能把文件夹导入到它自身或其子目录中。"));
        return;
    }

    QString folderName = safeEntryName(
        QFileInfo(source).fileName());
    if (folderName.isEmpty()) {
        folderName = tr("导入的文件夹");
    }
    QString destinationPath = QDir(targetDirectory).filePath(
        folderName);
    if (pathsEqual(sourcePath, destinationPath)) {
        QMessageBox::information(
            m_dialogParent, tr("文件夹已存在"),
            tr("该文件夹已经是当前节点的子文件夹。"));
        return;
    }
    destinationPath = uniqueChildPath(
        targetDirectory, folderName, true);

    int copiedFiles = 0;
    QStringList errors;
    if (!copyDirectoryContents(
            sourcePath, destinationPath,
            &copiedFiles, &errors)) {
        QDir(destinationPath).removeRecursively();
        QMessageBox::warning(
            m_dialogParent, tr("导入文件夹失败"),
            errors.mid(0, 8).join(QLatin1Char('\n')));
        return;
    }
    emit notebooksChanged();
    if (m_panel) {
        m_panel->selectPath(destinationPath);
    }
    emit statusMessage(
        tr("已导入文件夹“%1”，包含 %2 个文件")
            .arg(QFileInfo(destinationPath).fileName())
            .arg(copiedFiles),
        4000);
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
            m_dialogParent, tr("重命名知识库"), tr("知识库名称："),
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
                m_dialogParent, tr("无法保存知识库"), error);
        }
        emit notebooksChanged();
        emit statusMessage(
            tr("已将知识库重命名为“%1”").arg(name), 3000);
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
        } else if (!DocumentTypes::isSupportedExtension(newName)) {
            QMessageBox::warning(
                m_dialogParent, tr("无法重命名"),
                tr("笔记必须使用 .md、.markdown、.mdown、"
                   ".html、.htm、.txt、.pdf 或常见图片/视频扩展名。"));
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
            m_dialogParent, tr("移除知识库"),
            tr("确定要从列表中移除知识库“%1”吗？\n\n"
               "此操作不会删除磁盘中的文件夹。").arg(name),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (choice == QMessageBox::Yes) {
            m_repository->removeRoot(path);
            QString error;
            if (!m_repository->save(&error)) {
                QMessageBox::warning(
                    m_dialogParent, tr("无法保存知识库"), error);
            }
            emit notebooksChanged();
            emit statusMessage(
                tr("已从列表中移除知识库“%1”").arg(name), 3000);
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
            tr("该节点不在已注册的知识库目录中，已阻止删除。"));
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
