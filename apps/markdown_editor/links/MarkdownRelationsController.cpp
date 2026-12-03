#include "MarkdownRelationsController.h"

#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrent>

MarkdownRelationsController::MarkdownRelationsController(
    QObject* parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
    , m_watcherBase(
          new QFutureWatcher<MarkdownRelationsResult>(this))
    , m_index(std::make_shared<MarkdownRelationsIndex>())
{
    m_timer->setSingleShot(true);
    m_timer->setInterval(320);
    connect(m_timer, &QTimer::timeout,
            this,
            &MarkdownRelationsController::startPendingScan);
    connect(
        static_cast<QFutureWatcher<MarkdownRelationsResult>*>(
            m_watcherBase),
        &QFutureWatcher<MarkdownRelationsResult>::finished,
        this,
        &MarkdownRelationsController::handleFinished);
}

void MarkdownRelationsController::request(
    const QStringList& rootPaths,
    const QString& currentPath,
    const QString& currentTitle,
    const QString& currentContent)
{
    m_pending = {
        rootPaths,
        currentPath,
        currentTitle,
        currentContent
    };
    if (m_running && m_runningCancelled) {
        m_runningCancelled->store(
            true, std::memory_order_relaxed);
    }
    ++m_generation;
    m_pendingReady = true;
    m_timer->start();
}

void MarkdownRelationsController::cancel()
{
    m_timer->stop();
    m_pendingReady = false;
    if (m_runningCancelled) {
        m_runningCancelled->store(
            true, std::memory_order_relaxed);
    }
    ++m_generation;
}

void MarkdownRelationsController::startPendingScan()
{
    if (m_running || !m_pendingReady) {
        return;
    }
    const Inputs inputs = m_pending;
    m_pendingReady = false;
    m_running = true;
    m_runningGeneration = m_generation;
    m_runningCancelled =
        std::make_shared<std::atomic_bool>(false);
    const auto index = m_index;
    const auto cancelled = m_runningCancelled;
    emit scanStarted();

    auto* watcher =
        static_cast<QFutureWatcher<MarkdownRelationsResult>*>(
            m_watcherBase);
    watcher->setFuture(QtConcurrent::run(
        [index, cancelled, inputs] {
            return index->refresh(
                inputs.rootPaths,
                inputs.currentPath,
                inputs.currentTitle,
                inputs.currentContent,
                cancelled);
        }));
}

void MarkdownRelationsController::handleFinished()
{
    auto* watcher =
        static_cast<QFutureWatcher<MarkdownRelationsResult>*>(
            m_watcherBase);
    const MarkdownRelationsResult result = watcher->result();
    m_running = false;
    m_runningCancelled.reset();
    if (!result.cancelled
        && m_runningGeneration == m_generation) {
        emit relationsReady(result);
    }
    if (m_pendingReady
        || m_generation != m_runningGeneration) {
        startPendingScan();
    }
}
