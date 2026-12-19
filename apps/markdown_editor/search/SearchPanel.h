#pragma once

#include "SearchService.h"

#include <QIcon>
#include <QStringList>
#include <QWidget>

#include <atomic>
#include <memory>

class QFrame;
class QFutureWatcherBase;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QStackedWidget;
class QTabBar;
class QTimer;
class QToolButton;

class SearchPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit SearchPanel(QWidget* parent = nullptr);
    ~SearchPanel() override;

    void setSearchRoots(const QStringList& roots);
    QStringList searchRoots() const;
    void focusSearchInput();
    void refreshIcons();
    DocumentSearchMode searchMode() const;
    QSize sizeHint() const override;

signals:
    void openResultRequested(
        const QString& filePath,
        int line,
        int column,
        int length);
    void statusMessage(const QString& message);

private:
    void scheduleSearch(bool immediate = false);
    void startPendingSearch();
    void handleSearchFinished();
    void applyResponse(const DocumentSearchResponse& response);
    void rebuildResultItems(
        const QVector<DocumentSearchResult>& results);
    void clearResults(const QString& emptyText);
    void updateModeUi();
    void setFiltersExpanded(bool expanded);
    void openResultItem(QListWidgetItem* item);
    DocumentSearchRequest currentRequest() const;
    QIcon iconForPath(const QString& path) const;

    QTabBar* m_modeTabs = nullptr;
    QToolButton* m_filterToggle = nullptr;
    QFrame* m_queryFrame = nullptr;
    QLineEdit* m_queryEdit = nullptr;
    QToolButton* m_caseButton = nullptr;
    QToolButton* m_wholeWordButton = nullptr;
    QToolButton* m_regexButton = nullptr;
    QWidget* m_filtersContainer = nullptr;
    QLineEdit* m_includeEdit = nullptr;
    QLineEdit* m_excludeEdit = nullptr;
    QToolButton* m_filterOptionsButton = nullptr;
    QLabel* m_statusLabel = nullptr;
    QStackedWidget* m_resultsStack = nullptr;
    QListWidget* m_resultsList = nullptr;
    QLabel* m_emptyLabel = nullptr;
    QTimer* m_searchTimer = nullptr;
    QFutureWatcherBase* m_watcherBase = nullptr;

    QStringList m_roots;
    std::shared_ptr<std::atomic_bool> m_runningCancelled;
    quint64 m_searchSerial = 0;
    quint64 m_runningSerial = 0;
    bool m_running = false;
    bool m_pendingSearch = false;
    bool m_filtersExpanded = true;
};