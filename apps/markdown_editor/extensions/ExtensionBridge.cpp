#include "ExtensionBridge.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>

namespace {

QProcessEnvironment isolatedGitEnvironment()
{
    QProcessEnvironment environment =
        QProcessEnvironment::systemEnvironment();
    for (const QString& name : environment.keys()) {
        if (name.startsWith(QStringLiteral("GIT_"))) {
            environment.remove(name);
        }
    }
    environment.insert(
        QStringLiteral("GIT_PAGER"),
        QStringLiteral("cat"));
    environment.insert(
        QStringLiteral("GIT_OPTIONAL_LOCKS"),
        QStringLiteral("0"));
    environment.insert(
        QStringLiteral("GIT_TERMINAL_PROMPT"),
        QStringLiteral("0"));
    return environment;
}

} // namespace

ExtensionBridge::ExtensionBridge(
    QStringList permissions,
    QObject* parent)
    : QObject(parent)
    , m_permissions(std::move(permissions))
{
}

void ExtensionBridge::setDocument(
    const QString& url,
    const QString& name,
    const QString& localPath)
{
    m_documentUrl = url;
    m_documentName = name;
    m_documentLocalPath = localPath;
    m_documentSize = QFileInfo(localPath).size();
}

void ExtensionBridge::setStorageDirectory(const QString& path)
{
    m_storageDirectory = path;
}

void ExtensionBridge::setCommandContext(
    const QString& commandId,
    int anchorPosition,
    int selectionStart,
    int selectionEnd)
{
    m_commandId = commandId;
    m_documentAnchorPosition = anchorPosition;
    m_documentSelectionStart = selectionStart;
    m_documentSelectionEnd = selectionEnd;
}

QString ExtensionBridge::documentUrl() const
{
    return m_documentUrl;
}

QString ExtensionBridge::documentName() const
{
    return m_documentName;
}

qint64 ExtensionBridge::documentSize() const
{
    return m_documentSize;
}

QString ExtensionBridge::commandId() const
{
    return m_commandId;
}

int ExtensionBridge::documentAnchorPosition() const
{
    return m_documentAnchorPosition;
}

int ExtensionBridge::documentSelectionStart() const
{
    return m_documentSelectionStart;
}

int ExtensionBridge::documentSelectionEnd() const
{
    return m_documentSelectionEnd;
}

void ExtensionBridge::saveFile(
    const QString& suggestedName,
    const QString& mimeType,
    const QString& base64Data)
{
    Q_UNUSED(mimeType)
    if (!allowed(QStringLiteral("file.save"))) {
        reject(QStringLiteral("file.save"));
        return;
    }
    const QByteArray::FromBase64Result decoded =
        QByteArray::fromBase64Encoding(
            base64Data.toLatin1(),
            QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded || decoded.decoded.size() > 24 * 1024 * 1024) {
        emit statusMessage(tr("插件提交的保存数据无效或超过 24 MB。"));
        return;
    }
    emit saveFileRequested(
        suggestedName, mimeType, decoded.decoded);
}

void ExtensionBridge::copyText(const QString& text)
{
    if (!allowed(QStringLiteral("clipboard.write"))) {
        reject(QStringLiteral("clipboard.write"));
        return;
    }
    if (text.size() > 1024 * 1024) {
        emit statusMessage(tr("插件请求复制的文本超过 1 MB。"));
        return;
    }
    QApplication::clipboard()->setText(text);
    emit statusMessage(tr("插件已将内容复制到剪贴板。"));
}

void ExtensionBridge::insertMarkdown(const QString& markdown)
{
    if (!allowed(QStringLiteral("document.insertMarkdown"))) {
        reject(QStringLiteral("document.insertMarkdown"));
        return;
    }
    if (markdown.size() > 2 * 1024 * 1024) {
        emit statusMessage(tr("插件请求插入的内容超过 2 MB。"));
        return;
    }
    emit markdownInsertionRequested(markdown);
}

void ExtensionBridge::setTitle(const QString& title)
{
    const QString normalized = title.trimmed().left(120);
    if (normalized.isEmpty()) {
        return;
    }
    emit titleChangeRequested(normalized);
}

void ExtensionBridge::requestDocumentChunk(
    const QString& requestId,
    qint64 offset,
    int length)
{
    if (m_documentLocalPath.isEmpty()
        || offset < 0
        || offset > m_documentSize
        || length <= 0
        || length > 2 * 1024 * 1024) {
        emit documentChunkReady(
            requestId, QString(), true,
            tr("文档读取请求无效。"));
        return;
    }
    QFile file(m_documentLocalPath);
    if (!file.open(QIODevice::ReadOnly)
        || !file.seek(offset)) {
        emit documentChunkReady(
            requestId, QString(), true,
            tr("无法读取文档：%1").arg(file.errorString()));
        return;
    }
    const QByteArray data = file.read(length);
    if (data.isEmpty() && offset < m_documentSize) {
        emit documentChunkReady(
            requestId, QString(), true,
            tr("读取文档数据失败。"));
        return;
    }
    emit documentChunkReady(
        requestId,
        QString::fromLatin1(data.toBase64()),
        offset + data.size() >= m_documentSize,
        QString());
}

void ExtensionBridge::writeStorage(
    const QString& fileName,
    const QString& base64Data)
{
    if (!allowed(QStringLiteral("plugin.storage"))
        || m_storageDirectory.isEmpty()) {
        emit storageChanged(
            fileName, false,
            tr("插件未声明 plugin.storage 权限。"));
        return;
    }
    const QString safeName = QFileInfo(fileName).fileName();
    if (safeName.isEmpty() || safeName != fileName
        || safeName.contains(QLatin1Char(':'))
        || safeName == QStringLiteral(".")
        || safeName == QStringLiteral("..")) {
        emit storageChanged(
            fileName, false, tr("插件存储文件名无效。"));
        return;
    }
    const QByteArray::FromBase64Result decoded =
        QByteArray::fromBase64Encoding(
            base64Data.toLatin1(),
            QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded || decoded.decoded.size() > 8 * 1024 * 1024) {
        emit storageChanged(
            fileName, false,
            tr("插件存储数据无效或超过 8 MB。"));
        return;
    }
    if (!QDir().mkpath(m_storageDirectory)) {
        emit storageChanged(
            fileName, false, tr("无法创建插件存储目录。"));
        return;
    }
    QSaveFile file(
        QDir(m_storageDirectory).filePath(safeName));
    if (!file.open(QIODevice::WriteOnly)
        || file.write(decoded.decoded) != decoded.decoded.size()
        || !file.commit()) {
        emit storageChanged(
            fileName, false, file.errorString());
        return;
    }
    emit storageChanged(fileName, true, QString());
}

void ExtensionBridge::readStorage(
    const QString& requestId,
    const QString& fileName)
{
    if (!allowed(QStringLiteral("plugin.storage"))
        || m_storageDirectory.isEmpty()) {
        emit storageReadFinished(
            requestId, QString(),
            tr("插件未声明 plugin.storage 权限。"));
        return;
    }
    const QString safeName = QFileInfo(fileName).fileName();
    if (safeName.isEmpty() || safeName != fileName) {
        emit storageReadFinished(
            requestId, QString(),
            tr("插件存储文件名无效。"));
        return;
    }
    QFile file(QDir(m_storageDirectory).filePath(safeName));
    if (!file.open(QIODevice::ReadOnly)) {
        emit storageReadFinished(
            requestId, QString(), QString());
        return;
    }
    const QByteArray data = file.read(8 * 1024 * 1024 + 1);
    if (data.size() > 8 * 1024 * 1024) {
        emit storageReadFinished(
            requestId, QString(),
            tr("插件存储文件超过 8 MB。"));
        return;
    }
    emit storageReadFinished(
        requestId,
        QString::fromLatin1(data.toBase64()),
        QString());
}

void ExtensionBridge::removeStorage(const QString& fileName)
{
    if (!allowed(QStringLiteral("plugin.storage"))
        || m_storageDirectory.isEmpty()) {
        emit storageChanged(
            fileName, false,
            tr("插件未声明 plugin.storage 权限。"));
        return;
    }
    const QString safeName = QFileInfo(fileName).fileName();
    if (safeName.isEmpty() || safeName != fileName) {
        emit storageChanged(
            fileName, false, tr("插件存储文件名无效。"));
        return;
    }
    QFile file(QDir(m_storageDirectory).filePath(safeName));
    if (file.exists() && !file.remove()) {
        emit storageChanged(
            fileName, false, file.errorString());
        return;
    }
    emit storageChanged(fileName, true, QString());
}

void ExtensionBridge::replaceDocumentRange(
    int start,
    int end,
    const QString& expectedSha256,
    const QString& replacement)
{
    if (!allowed(QStringLiteral("document.replace"))) {
        reject(QStringLiteral("document.replace"));
        return;
    }
    static const QRegularExpression hash(
        QStringLiteral("^[a-fA-F0-9]{64}$"));
    if (start < 0 || end < start
        || replacement.size() > 4 * 1024 * 1024
        || !hash.match(expectedSha256).hasMatch()) {
        emit statusMessage(tr("文档替换请求参数无效。"));
        return;
    }
    emit documentReplacementRequested(
        start, end, expectedSha256.toLower(), replacement);
}

void ExtensionBridge::requestGitOperation(
    const QString& requestId,
    const QString& operation,
    const QString& argumentsJson)
{
    if (!allowed(QStringLiteral("git.read"))) {
        reject(QStringLiteral("git.read"));
        emit gitOperationFinished(
            requestId, QString(),
            tr("插件未声明 git.read 权限。"));
        return;
    }
    static const QRegularExpression requestPattern(
        QStringLiteral("^[A-Za-z0-9._-]{1,120}$"));
    if (!requestPattern.match(requestId).hasMatch()) {
        emit gitOperationFinished(
            requestId, QString(), tr("Git 请求 ID 无效。"));
        return;
    }
    QJsonObject arguments;
    if (!argumentsJson.trimmed().isEmpty()) {
        QJsonParseError parseError;
        const QJsonDocument document =
            QJsonDocument::fromJson(
                argumentsJson.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError
            || !document.isObject()) {
            emit gitOperationFinished(
                requestId, QString(),
                tr("Git 参数不是有效 JSON。"));
            return;
        }
        arguments = document.object();
    }
    const QFileInfo documentInfo(m_documentLocalPath);
    if (!documentInfo.isFile()) {
        emit gitOperationFinished(
            requestId, QString(),
            tr("当前文档尚未保存，无法读取 Git 历史。"));
        return;
    }
    auto* process = new QProcess(this);
    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    const QString documentPath =
        documentInfo.absoluteFilePath();
    connect(
        process,
        QOverload<int, QProcess::ExitStatus>::of(
            &QProcess::finished),
        this,
        [this, process, timer, requestId, operation, arguments,
         documentPath](int exitCode, QProcess::ExitStatus status) {
            timer->stop();
            timer->deleteLater();
            const QString output =
                QString::fromUtf8(
                    process->readAllStandardOutput()).trimmed();
            const QString processError =
                QString::fromUtf8(
                    process->readAllStandardError()).trimmed();
            process->deleteLater();
            if (status != QProcess::NormalExit
                || exitCode != 0
                || output.isEmpty()) {
                emit gitOperationFinished(
                    requestId, QString(),
                    !processError.isEmpty()
                        ? processError
                        : tr("当前文件不在 Git 仓库中。"));
                return;
            }
            const QString repository =
                QDir::cleanPath(output);
            const QString relativePath =
                QDir(repository).relativeFilePath(documentPath);
            if (relativePath.isEmpty()
                || QDir::isAbsolutePath(relativePath)
                || relativePath == QStringLiteral("..")
                || relativePath.startsWith(
                    QStringLiteral("../"))) {
                emit gitOperationFinished(
                    requestId, QString(),
                    tr("当前文件不在 Git 仓库工作区内。"));
                return;
            }
            finishGitOperation(
                requestId, operation, repository,
                relativePath, arguments);
        });
    connect(
        process, &QProcess::errorOccurred, this,
        [this, process, timer, requestId](
            QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart) {
                return;
            }
            timer->stop();
            timer->deleteLater();
            process->disconnect(this);
            process->deleteLater();
            emit gitOperationFinished(
                requestId, QString(),
                tr("无法启动 Git，请确认 git 已安装并位于 PATH。"));
        });
    connect(
        timer, &QTimer::timeout, this,
        [this, process, timer, requestId] {
            process->disconnect(this);
            process->kill();
            process->deleteLater();
            timer->deleteLater();
            emit gitOperationFinished(
                requestId, QString(),
                tr("Git 命令超时。"));
        });
    process->setWorkingDirectory(
        documentInfo.absolutePath());
    process->setProcessEnvironment(
        isolatedGitEnvironment());
    process->start(
        QStringLiteral("git"),
        {QStringLiteral("-C"),
         documentInfo.absolutePath(),
         QStringLiteral("rev-parse"),
         QStringLiteral("--show-toplevel")});
    timer->start(12000);
}

void ExtensionBridge::finishGitOperation(
    const QString& requestId,
    const QString& operation,
    const QString& repository,
    const QString& relativePath,
    const QJsonObject& arguments)
{
    QStringList gitArguments;
    if (operation == QStringLiteral("history")) {
        int limit = arguments.value(
            QStringLiteral("limit")).toInt(80);
        limit = qBound(1, limit, 200);
        gitArguments = QStringList{
            QStringLiteral("-C"), repository,
            QStringLiteral("log"),
            QStringLiteral("--follow"),
            QStringLiteral("--date=iso-strict"),
            QStringLiteral("--format=%H%x1f%h%x1f%an%x1f%ad%x1f%s"),
            QStringLiteral("-n"), QString::number(limit),
            QStringLiteral("--"), relativePath
        };
    } else if (operation == QStringLiteral("diff")) {
        const QString sha =
            arguments.value(QStringLiteral("sha"))
                .toString().trimmed();
        static const QRegularExpression shaPattern(
            QStringLiteral("^[a-fA-F0-9]{7,64}$"));
        if (!shaPattern.match(sha).hasMatch()) {
            emit gitOperationFinished(
                requestId, QString(), tr("提交 ID 无效。"));
            return;
        }
        gitArguments = QStringList{
            QStringLiteral("-C"), repository,
            QStringLiteral("show"),
            QStringLiteral("--format="),
            QStringLiteral("--no-color"),
            QStringLiteral("--no-ext-diff"),
            QStringLiteral("--no-textconv"),
            QStringLiteral("--unified=3"),
            sha,
            QStringLiteral("--"), relativePath
        };
    } else if (operation == QStringLiteral("version")) {
        const QString sha =
            arguments.value(QStringLiteral("sha"))
                .toString().trimmed();
        static const QRegularExpression shaPattern(
            QStringLiteral("^[a-fA-F0-9]{7,64}$"));
        if (!shaPattern.match(sha).hasMatch()) {
            emit gitOperationFinished(
                requestId, QString(), tr("提交 ID 无效。"));
            return;
        }
        gitArguments = QStringList{
            QStringLiteral("-C"), repository,
            QStringLiteral("show"),
            sha + QLatin1Char(':') + relativePath
        };
    } else if (operation == QStringLiteral("working-diff")) {
        gitArguments = QStringList{
            QStringLiteral("-C"), repository,
            QStringLiteral("diff"),
            QStringLiteral("--no-color"),
            QStringLiteral("--no-ext-diff"),
            QStringLiteral("--no-textconv"),
            QStringLiteral("--unified=3"),
            QStringLiteral("--"), relativePath
        };
    } else {
        emit gitOperationFinished(
            requestId, QString(),
            tr("不支持的 Git 操作：%1").arg(operation));
        return;
    }
    runGit(requestId, repository, gitArguments);
}

void ExtensionBridge::runGit(
    const QString& requestId,
    const QString& repository,
    const QStringList& arguments,
    int timeoutMs)
{
    auto* process = new QProcess(this);
    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    connect(
        process,
        QOverload<int, QProcess::ExitStatus>::of(
            &QProcess::finished),
        this,
        [this, process, timer, requestId, repository](
            int exitCode,
            QProcess::ExitStatus status) {
            timer->stop();
            timer->deleteLater();
            const QByteArray standardOutput =
                process->readAllStandardOutput();
            const QString standardError =
                QString::fromUtf8(
                    process->readAllStandardError()).trimmed();
            process->deleteLater();
            if (status != QProcess::NormalExit
                || (exitCode != 0
                    && standardOutput.isEmpty())) {
                emit gitOperationFinished(
                    requestId, QString(),
                    standardError.isEmpty()
                        ? tr("Git 命令执行失败。")
                        : standardError);
                return;
            }
            if (standardOutput.size() > 8 * 1024 * 1024) {
                emit gitOperationFinished(
                    requestId, QString(),
                    tr("Git 输出超过 8 MB，已停止加载。"));
                return;
            }
            QJsonObject result;
            result.insert(
                QStringLiteral("repository"), repository);
            result.insert(
                QStringLiteral("content"),
                QString::fromUtf8(standardOutput));
            emit gitOperationFinished(
                requestId,
                QString::fromUtf8(
                    QJsonDocument(result).toJson(
                        QJsonDocument::Compact)),
                QString());
        });
    connect(
        process, &QProcess::errorOccurred, this,
        [this, process, timer, requestId](
            QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart) {
                return;
            }
            timer->stop();
            timer->deleteLater();
            process->disconnect(this);
            process->deleteLater();
            emit gitOperationFinished(
                requestId, QString(),
                tr("无法启动 Git，请确认 git 已安装并位于 PATH。"));
        });
    connect(
        timer, &QTimer::timeout, this,
        [this, process, timer, requestId] {
            process->disconnect(this);
            process->kill();
            process->deleteLater();
            timer->deleteLater();
            emit gitOperationFinished(
                requestId, QString(),
                tr("Git 命令超时。"));
        });
    process->setWorkingDirectory(repository);
    process->setProcessEnvironment(
        isolatedGitEnvironment());
    process->start(QStringLiteral("git"), arguments);
    timer->start(timeoutMs);
}

bool ExtensionBridge::allowed(const QString& permission) const
{
    return m_permissions.contains(permission);
}

void ExtensionBridge::reject(const QString& permission)
{
    emit statusMessage(
        tr("插件未声明权限：%1").arg(permission));
}
