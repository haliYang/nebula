#pragma once

#include "MarkdownRelations.h"

#include <QObject>
#include <QString>
#include <QStringList>

#include <atomic>
#include <memory>

class QFutureWatcherBase;
class QTimer;

class MarkdownRelationsController final : public QObject
{
    Q_OBJECT

public:
    explicit MarkdownRelationsController(
        QObject* parent = nullptr);

    void request(
        const QStringList& rootPaths,
        const QString& currentPath,
        const QString& currentTitle,
        const QString& currentContent);
    void cancel();

signals:
    void scanStarted();
    void relationsReady(
        const MarkdownRelationsResult& result);

private:
    struct Inputs {
        QStringList rootPaths;
        QString currentPath;
        QString currentTitle;
        QString currentContent;
    };

    void startPendingScan();
    void handleFinished();

    QTimer* m_timer = nullptr;
    QFutureWatcherBase* m_watcherBase = nullptr;
    std::shared_ptr<MarkdownRelationsIndex> m_index;
    std::shared_ptr<std::atomic_bool> m_runningCancelled;
    Inputs m_pending;
    quint64 m_generation = 0;
    quint64 m_runningGeneration = 0;
    bool m_running = false;
    bool m_pendingReady = false;
};
