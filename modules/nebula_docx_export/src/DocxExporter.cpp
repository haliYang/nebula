#include <nebula/docx_export/DocxExporter.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

#include <memory>

namespace Nebula::DocxExport {
namespace {

constexpr int kWorkerTimeoutMs = 180000;

QString environmentPath(const char* name)
{
    return qEnvironmentVariable(name).trimmed();
}

QString resolvedPath(const QString& path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

} // namespace

Exporter::Exporter(QObject* parent)
    : QObject(parent)
    , m_timeoutTimer(new QTimer(this))
{
    m_process.setProcessChannelMode(QProcess::SeparateChannels);
    m_timeoutTimer->setSingleShot(true);
    m_timeoutTimer->setInterval(kWorkerTimeoutMs);

    connect(&m_process,
            qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this,
            [this](int, QProcess::ExitStatus) {
                if (!m_running) {
                    return;
                }
                m_timeoutTimer->stop();
                finishFromResponseFile();
            });
    connect(&m_process,
            &QProcess::errorOccurred,
            this,
            [this](QProcess::ProcessError error) {
                if (!m_running
                    || error == QProcess::Crashed) {
                    return;
                }
                failAndCleanup(
                    tr("无法启动 Word 导出进程：%1")
                        .arg(m_process.errorString()));
            });
    connect(&m_process,
            &QProcess::readyReadStandardError,
            this,
            [this] {
                m_stderr += QString::fromUtf8(
                    m_process.readAllStandardError());
            });
    connect(m_timeoutTimer, &QTimer::timeout, this, [this] {
        if (!m_running) {
            return;
        }
        m_process.kill();
        failAndCleanup(tr("Word 导出超时，请缩小文档或减少图片后重试。"));
    });
}

Exporter::~Exporter()
{
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(3000);
    }
}

bool Exporter::isRunning() const
{
    return m_running;
}

QString Exporter::workerPath() const
{
    const QString overridePath = environmentPath("NEBULA_DOCX_WORKER");
    if (!overridePath.isEmpty()) {
        return resolvedPath(overridePath);
    }
#ifdef Q_OS_WIN
    const QString executable = QStringLiteral("nebula_docx_worker.exe");
#else
    const QString executable = QStringLiteral("nebula_docx_worker");
#endif
    return QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("docx-runtime/") + executable);
}

QString Exporter::pythonHome() const
{
    const QString overridePath = environmentPath("NEBULA_DOCX_PYTHON_HOME");
    if (!overridePath.isEmpty()) {
        return resolvedPath(overridePath);
    }
    return QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("docx-runtime/python"));
}

QString Exporter::appDir() const
{
    const QString overridePath = environmentPath("NEBULA_DOCX_APP_DIR");
    if (!overridePath.isEmpty()) {
        return resolvedPath(overridePath);
    }
    return QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("docx-runtime/app"));
}

bool Exporter::isAvailable(QString* reason) const
{
    const QString worker = workerPath();
    if (!QFileInfo(worker).isFile()) {
        if (reason) {
            *reason = tr("未找到内置 Word 导出组件：%1").arg(worker);
        }
        return false;
    }
    const QString python = pythonHome();
    if (!QDir(python).exists()) {
        if (reason) {
            *reason = tr("未找到 Word 导出 Python 运行时：%1").arg(python);
        }
        return false;
    }
    const QString app = appDir();
    if (!QFileInfo::exists(
            QDir(app).filePath(QStringLiteral("nebula_docx/converter.py")))) {
        if (reason) {
            *reason = tr("未找到 Word 转换脚本：%1").arg(app);
        }
        return false;
    }
    return true;
}

bool Exporter::exportMarkdown(
    const QString& markdown,
    const QString& sourcePath,
    const QString& outputPath,
    const QList<MermaidDiagram>& mermaidDiagrams)
{
    if (m_running) {
        emit failed(outputPath, tr("已有 Word 导出任务正在运行。"));
        return false;
    }

    QString unavailableReason;
    if (!isAvailable(&unavailableReason)) {
        emit failed(outputPath, unavailableReason);
        return false;
    }
    if (outputPath.trimmed().isEmpty()) {
        emit failed(outputPath, tr("未指定 Word 输出路径。"));
        return false;
    }

    m_requestDir = new QTemporaryDir(
        QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
            .filePath(QStringLiteral("nebula-docx-XXXXXX")));
    if (!m_requestDir->isValid()) {
        delete m_requestDir;
        m_requestDir = nullptr;
        emit failed(outputPath, tr("无法创建 Word 导出临时目录。"));
        return false;
    }

    const QString requestPath =
        m_requestDir->filePath(QStringLiteral("request.json"));
    m_responsePath =
        m_requestDir->filePath(QStringLiteral("response.json"));
    QFile requestFile(requestPath);
    if (!requestFile.open(QIODevice::WriteOnly)) {
        const QString message = tr("无法写入 Word 导出请求。");
        delete m_requestDir;
        m_requestDir = nullptr;
        emit failed(outputPath, message);
        return false;
    }

    QJsonObject request;
    request.insert(QStringLiteral("markdown"), markdown);
    request.insert(
        QStringLiteral("sourcePath"),
        sourcePath);
    request.insert(QStringLiteral("outputPath"), outputPath);
    QJsonArray diagrams;
    for (const MermaidDiagram& diagram : mermaidDiagrams) {
        if (diagram.source.trimmed().isEmpty()
            || diagram.pngBase64.trimmed().isEmpty()) {
            continue;
        }
        QJsonObject value;
        value.insert(QStringLiteral("source"), diagram.source);
        value.insert(QStringLiteral("pngBase64"), diagram.pngBase64);
        diagrams.append(value);
    }
    request.insert(QStringLiteral("mermaidDiagrams"), diagrams);
    requestFile.write(
        QJsonDocument(request).toJson(QJsonDocument::Compact));
    requestFile.close();

    m_outputPath = outputPath;
    m_stderr.clear();
    m_running = true;
    m_finishing = false;
    m_cancelRequested = false;

    QProcessEnvironment environment =
        QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("PYTHONUTF8"), QStringLiteral("1"));
    environment.insert(
        QStringLiteral("PYTHONNOUSERSITE"), QStringLiteral("1"));
    environment.remove(QStringLiteral("PYTHONHOME"));
    environment.remove(QStringLiteral("PYTHONPATH"));
    m_process.setProcessEnvironment(environment);
    m_process.setWorkingDirectory(
        QFileInfo(outputPath).absolutePath());
    m_process.setProgram(workerPath());
    m_process.setArguments({
        QStringLiteral("--python-home"),
        pythonHome(),
        QStringLiteral("--app-dir"),
        appDir(),
        QStringLiteral("--request"),
        requestPath,
        QStringLiteral("--response"),
        m_responsePath,
    });
    emit started(outputPath);
    m_process.start();
    m_timeoutTimer->start();
    return true;
}

void Exporter::cancel()
{
    if (!m_running) {
        return;
    }
    m_cancelRequested = true;
    m_timeoutTimer->stop();
    m_process.kill();
    failAndCleanup(QString());
}

void Exporter::finishFromResponseFile()
{
    m_running = false;
    m_finishing = true;
    const QString output = m_outputPath;

    QString failure = tr("Word 导出组件没有返回有效结果。");
    QStringList warnings;
    bool ok = false;
    QFile responseFile(m_responsePath);
    if (responseFile.open(QIODevice::ReadOnly)) {
        const QJsonDocument document =
            QJsonDocument::fromJson(responseFile.readAll());
        if (document.isObject()) {
            const QJsonObject response = document.object();
            ok = response.value(QStringLiteral("ok")).toBool();
            failure = response.value(QStringLiteral("message"))
                          .toString(failure);
            const QJsonArray warningValues =
                response.value(QStringLiteral("warnings")).toArray();
            for (const QJsonValue& warning : warningValues) {
                const QString text = warning.toString().trimmed();
                if (!text.isEmpty()) {
                    warnings.append(text);
                }
            }
        }
    }

    if (!ok && !m_stderr.trimmed().isEmpty()) {
        failure += QStringLiteral("\n\n") + m_stderr.trimmed();
    } else if (ok && !QFileInfo::exists(output)) {
        ok = false;
        failure = tr("转换进程报告成功，但没有生成 Word 文件。");
    }

    if (m_requestDir) {
        delete m_requestDir;
        m_requestDir = nullptr;
    }
    m_responsePath.clear();
    m_outputPath.clear();
    m_stderr.clear();
    m_finishing = false;
    m_cancelRequested = false;
    if (ok) {
        emit completed(output, warnings);
    } else {
        emit failed(output, failure);
    }
}

void Exporter::failAndCleanup(const QString& message)
{
    if (m_finishing) {
        return;
    }
    m_running = false;
    m_finishing = true;
    const QString output = m_outputPath;
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(2000);
    }
    m_timeoutTimer->stop();
    const QString detail = m_stderr.trimmed();
    if (m_requestDir) {
        delete m_requestDir;
        m_requestDir = nullptr;
    }
    m_responsePath.clear();
    m_outputPath.clear();
    m_stderr.clear();
    m_finishing = false;
    if (m_cancelRequested) {
        m_cancelRequested = false;
        emit canceled(output);
    } else {
        emit failed(
            output,
            detail.isEmpty()
                ? message
                : message + QStringLiteral("\n\n") + detail);
    }
}

} // namespace Nebula::DocxExport
