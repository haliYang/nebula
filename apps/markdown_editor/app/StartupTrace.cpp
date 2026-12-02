#include "StartupTrace.h"

#include <QElapsedTimer>
#include <QDebug>
#include <QDir>
#include <QFile>

namespace {
bool traceEnabled = false;
QElapsedTimer traceTimer;
QString traceFile;

void ensureStarted()
{
    if (!traceTimer.isValid()) {
        traceTimer.start();
    }
}
} // namespace

void StartupTrace::setEnabled(bool enabled)
{
    traceEnabled = enabled;
    if (enabled) {
        traceFile = qEnvironmentVariable(
            "NEBULA_STARTUP_TRACE_FILE",
            QDir::temp().filePath(
                QStringLiteral("nebula-markdown-startup-trace.log")));
        QFile file(traceFile);
        if (file.open(
                QIODevice::WriteOnly | QIODevice::Text
                | QIODevice::Truncate)) {
            file.write("Nebula Markdown Editor startup trace\n");
        }
        ensureStarted();
        mark(QStringLiteral("trace.start"));
    }
}

bool StartupTrace::enabled()
{
    return traceEnabled;
}

void StartupTrace::mark(const QString& phase)
{
    if (!traceEnabled) {
        return;
    }
    ensureStarted();
    const QString line =
        QStringLiteral("[startup] %1 ms  %2")
            .arg(traceTimer.elapsed(), 6)
            .arg(phase);
    qInfo().noquote() << line;
    QFile file(traceFile);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append
                  | QIODevice::Text)) {
        file.write(line.toUtf8());
        file.write("\n");
    }
}
