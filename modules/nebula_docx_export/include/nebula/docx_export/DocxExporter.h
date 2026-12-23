#pragma once

#include <QObject>
#include <QList>
#include <QProcess>
#include <QStringList>

class QTemporaryDir;
class QTimer;

namespace Nebula::DocxExport {

struct MermaidDiagram
{
    QString source;
    QString pngBase64;
};

// A GUI-independent facade for the Python DOCX worker. Requests contain the
// current editor buffer rather than a file path so unsaved edits are exported.
class Exporter final : public QObject
{
    Q_OBJECT

public:
    explicit Exporter(QObject* parent = nullptr);
    ~Exporter() override;

    bool isRunning() const;
    bool isAvailable(QString* reason = nullptr) const;
    bool exportMarkdown(
        const QString& markdown,
        const QString& sourcePath,
        const QString& outputPath,
        const QList<MermaidDiagram>& mermaidDiagrams = {});
    void cancel();

signals:
    void started(const QString& outputPath);
    void canceled(const QString& outputPath);
    void completed(
        const QString& outputPath, const QStringList& warnings);
    void failed(const QString& outputPath, const QString& message);

private:
    void finishFromResponseFile();
    void failAndCleanup(const QString& message);
    QString workerPath() const;
    QString pythonHome() const;
    QString appDir() const;

    QProcess m_process;
    QTimer* m_timeoutTimer = nullptr;
    QTemporaryDir* m_requestDir = nullptr;
    QString m_responsePath;
    QString m_outputPath;
    QString m_stderr;
    bool m_running = false;
    bool m_finishing = false;
    bool m_cancelRequested = false;
};

} // namespace Nebula::DocxExport
