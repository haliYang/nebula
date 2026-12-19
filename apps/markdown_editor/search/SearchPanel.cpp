#include "SearchPanel.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QAbstractItemView>
#include <QAction>
#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPalette>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace {

enum ResultRole {
    FilePathRole = Qt::UserRole + 1,
    LineRole,
    ColumnRole,
    MatchLengthRole,
    FileNameRole,
    DirectoryLabelRole,
    PreviewRole,
    HighlightStartRole,
    HighlightLengthRole
};

constexpr int kResultRowHeight = 62;
constexpr int kMaximumResults = 500;

QColor mutedColor(const QPalette& palette)
{
    QColor color = palette.color(QPalette::WindowText);
    if (color.alpha() == 255) {
        color.setAlpha(145);
    }
    return color;
}

class SearchResultDelegate final : public QStyledItemDelegate
{
public:
    explicit SearchResultDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    QSize sizeHint(
        const QStyleOptionViewItem& option,
        const QModelIndex& index) const override
    {
        Q_UNUSED(index)
        return QSize(option.rect.width(), kResultRowHeight);
    }

    void paint(
        QPainter* painter,
        const QStyleOptionViewItem& option,
        const QModelIndex& index) const override
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const QRect row = opt.rect;
        const QColor textColor =
            opt.palette.color(QPalette::Text);
        const QColor muted = mutedColor(opt.palette);
        QColor accent = opt.palette.color(QPalette::Highlight);

        if (opt.state & QStyle::State_Selected) {
            QColor fill = accent;
            fill.setAlpha(30);
            painter->fillRect(row, fill);
        } else if (opt.state & QStyle::State_MouseOver) {
            QColor fill = textColor;
            fill.setAlpha(13);
            painter->fillRect(row, fill);
        }

        const QIcon icon =
            index.data(Qt::DecorationRole).value<QIcon>();
        const QRect iconRect(
            row.left() + 10, row.top() + 10, 16, 16);
        if (!icon.isNull()) {
            icon.paint(painter, iconRect);
        }

        const int textLeft = row.left() + 34;
        const int right = row.right() - 10;
        const int availableWidth = qMax(20, right - textLeft);
        const QString fileName =
            index.data(FileNameRole).toString();
        const QString directoryLabel =
            index.data(DirectoryLabelRole).toString();

        QFont nameFont = opt.font;
        nameFont.setBold(true);
        const QFontMetrics nameMetrics(nameFont);
        const int nameWidth = qMin(
            nameMetrics.horizontalAdvance(fileName),
            qMax(40, availableWidth * 55 / 100));
        const QString drawnName = nameMetrics.elidedText(
            fileName, Qt::ElideRight, nameWidth);
        const int drawnNameWidth =
            nameMetrics.horizontalAdvance(drawnName);

        painter->setFont(nameFont);
        painter->setPen(textColor);
        painter->drawText(
            QRect(
                textLeft,
                row.top() + 6,
                drawnNameWidth,
                22),
            Qt::AlignLeft | Qt::AlignVCenter,
            drawnName);

        const int directoryLeft =
            textLeft + drawnNameWidth + 8;
        if (directoryLeft < right
            && !directoryLabel.isEmpty()) {
            const QFontMetrics directoryMetrics(opt.font);
            const QString drawnDirectory =
                directoryMetrics.elidedText(
                    directoryLabel,
                    Qt::ElideMiddle,
                    right - directoryLeft);
            painter->setFont(opt.font);
            painter->setPen(muted);
            painter->drawText(
                QRect(
                    directoryLeft,
                    row.top() + 6,
                    right - directoryLeft,
                    22),
                Qt::AlignLeft | Qt::AlignVCenter,
                drawnDirectory);
        }

        const int line = index.data(LineRole).toInt();
        const int previewLeft =
            line > 0 ? row.left() + 45 : textLeft;
        const QRect previewRect(
            previewLeft,
            row.top() + 32,
            qMax(20, right - previewLeft),
            24);

        if (line > 0) {
            painter->setFont(opt.font);
            painter->setPen(muted);
            painter->drawText(
                QRect(
                    row.left() + 10,
                    previewRect.top(),
                    30,
                    previewRect.height()),
                Qt::AlignRight | Qt::AlignVCenter,
                QString::number(line));
        }

        const QString preview =
            index.data(PreviewRole).toString();
        const QFontMetrics previewMetrics(opt.font);
        QString drawnPreview = previewMetrics.elidedText(
            preview, Qt::ElideRight, previewRect.width());
        int visibleCharacters = drawnPreview.size();
        if (drawnPreview.endsWith(QChar(0x2026))) {
            --visibleCharacters;
        } else if (drawnPreview.endsWith(QStringLiteral("..."))) {
            visibleCharacters -= 3;
        }

        const int highlightStart =
            index.data(HighlightStartRole).toInt();
        const int highlightLength =
            index.data(HighlightLengthRole).toInt();

        painter->setClipRect(previewRect);
        painter->setFont(opt.font);
        if (highlightStart >= 0
            && highlightStart < visibleCharacters
            && highlightLength > 0) {
            const int shownLength = qMin(
                highlightLength,
                visibleCharacters - highlightStart);
            const QString before =
                drawnPreview.left(highlightStart);
            const QString hit =
                drawnPreview.mid(highlightStart, shownLength);
            const QString after =
                drawnPreview.mid(highlightStart + shownLength);
            int x = previewRect.left();

            painter->setPen(textColor);
            painter->drawText(
                QRect(
                    x,
                    previewRect.top(),
                    previewRect.width(),
                    previewRect.height()),
                Qt::AlignLeft | Qt::AlignVCenter,
                before);
            x += previewMetrics.horizontalAdvance(before);

            const int hitWidth =
                previewMetrics.horizontalAdvance(hit);
            QColor highlightFill = accent;
            highlightFill.setAlpha(42);
            painter->setPen(Qt::NoPen);
            painter->setBrush(highlightFill);
            painter->drawRoundedRect(
                QRect(x - 1, previewRect.top() + 2,
                      hitWidth + 2, previewRect.height() - 4),
                3, 3);
            painter->setPen(accent);
            painter->drawText(
                QRect(
                    x,
                    previewRect.top(),
                    hitWidth + 2,
                    previewRect.height()),
                Qt::AlignLeft | Qt::AlignVCenter,
                hit);
            x += hitWidth;
            painter->setPen(textColor);
            painter->drawText(
                QRect(
                    x,
                    previewRect.top(),
                    previewRect.right() - x + 1,
                    previewRect.height()),
                Qt::AlignLeft | Qt::AlignVCenter,
                after);
        } else {
            painter->setPen(textColor);
            painter->drawText(
                previewRect,
                Qt::AlignLeft | Qt::AlignVCenter,
                drawnPreview);
        }
        painter->restore();

        QColor separator = muted;
        separator.setAlpha(38);
        painter->setPen(separator);
        painter->drawLine(
            row.left() + 10,
            row.bottom(),
            row.right() - 10,
            row.bottom());
    }
};

QIcon themedIcon(const QString& name, int size = 16)
{
    return Nebula::Icons::icon(
        name,
        size,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8"))));
}

} // namespace

SearchPanel::SearchPanel(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("SearchPanel"));
    setMinimumWidth(280);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_modeTabs = new QTabBar(this);
    m_modeTabs->setObjectName(QStringLiteral("SearchModeTabs"));
    m_modeTabs->setDrawBase(false);
    m_modeTabs->setExpanding(false);
    m_modeTabs->setUsesScrollButtons(false);
    m_modeTabs->addTab(tr("内容搜索"));
    m_modeTabs->addTab(tr("文件搜索"));
    rootLayout->addWidget(m_modeTabs);

    auto* content = new QWidget(this);
    content->setObjectName(QStringLiteral("SearchContent"));
    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(12, 10, 12, 0);
    contentLayout->setSpacing(7);

    constexpr int kFilterToggleWidth = 22;
    constexpr int kFilterToggleSpacing = 6;

    auto* queryRow = new QHBoxLayout();
    queryRow->setContentsMargins(0, 0, 0, 0);
    queryRow->setSpacing(kFilterToggleSpacing);

    m_filterToggle = new QToolButton(content);
    m_filterToggle->setObjectName(
        QStringLiteral("SearchFilterToggle"));
    m_filterToggle->setAutoRaise(true);
    m_filterToggle->setFixedSize(kFilterToggleWidth, 34);
    m_filterToggle->setIconSize(QSize(14, 14));
    m_filterToggle->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    queryRow->addWidget(
        m_filterToggle, 0, Qt::AlignVCenter);

    m_queryFrame = new QFrame(content);
    m_queryFrame->setObjectName(
        QStringLiteral("SearchQueryFrame"));
    m_queryFrame->setFixedHeight(34);
    m_queryFrame->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* queryFrameLayout = new QHBoxLayout(m_queryFrame);
    queryFrameLayout->setContentsMargins(8, 0, 3, 0);
    queryFrameLayout->setSpacing(1);

    m_queryEdit = new QLineEdit(m_queryFrame);
    m_queryEdit->setObjectName(QStringLiteral("SearchQueryEdit"));
    m_queryEdit->setFrame(false);
    m_queryEdit->setClearButtonEnabled(true);
    m_queryEdit->setPlaceholderText(tr("搜索内容"));
    queryFrameLayout->addWidget(m_queryEdit, 1);

    auto createOptionButton = [this, queryFrameLayout](
                                  const QString& text,
                                  const QString& objectName,
                                  const QString& toolTip) {
        auto* button = new QToolButton(m_queryFrame);
        button->setObjectName(objectName);
        button->setText(text);
        button->setCheckable(true);
        button->setAutoRaise(true);
        button->setFixedSize(26, 26);
        button->setToolButtonStyle(
            Qt::ToolButtonTextOnly);
        button->setToolTip(toolTip);
        button->setAccessibleName(toolTip);
        queryFrameLayout->addWidget(button);
        return button;
    };
    m_caseButton = createOptionButton(
        QStringLiteral("Aa"),
        QStringLiteral("SearchCaseSensitiveButton"),
        tr("区分大小写"));
    m_wholeWordButton = createOptionButton(
        QStringLiteral("ab"),
        QStringLiteral("SearchWholeWordButton"),
        tr("全词匹配"));
    m_regexButton = createOptionButton(
        QStringLiteral(".*"),
        QStringLiteral("SearchRegexButton"),
        tr("使用正则表达式"));
    queryRow->addWidget(m_queryFrame, 1);
    contentLayout->addLayout(queryRow);

    m_filtersContainer = new QWidget(content);
    m_filtersContainer->setObjectName(
        QStringLiteral("SearchFilters"));
    auto* filtersLayout = new QVBoxLayout(m_filtersContainer);
    filtersLayout->setContentsMargins(
        kFilterToggleWidth + kFilterToggleSpacing, 0, 0, 0);
    filtersLayout->setSpacing(4);

    auto* includeHeader = new QHBoxLayout();
    includeHeader->setContentsMargins(0, 0, 0, 0);
    includeHeader->setSpacing(2);
    auto* includeLabel = new QLabel(
        tr("要包含的文件"), m_filtersContainer);
    includeLabel->setObjectName(
        QStringLiteral("SearchFilterLabel"));
    includeHeader->addWidget(includeLabel);
    includeHeader->addStretch();

    m_filterOptionsButton = new QToolButton(m_filtersContainer);
    m_filterOptionsButton->setObjectName(
        QStringLiteral("SearchFilterOptionsButton"));
    m_filterOptionsButton->setAutoRaise(true);
    m_filterOptionsButton->setFixedSize(24, 22);
    m_filterOptionsButton->setIconSize(QSize(16, 16));
    m_filterOptionsButton->setPopupMode(
        QToolButton::InstantPopup);
    m_filterOptionsButton->setToolTip(tr("文件筛选选项"));
    auto* filterMenu = new QMenu(m_filterOptionsButton);
    QAction* markdownOnlyAction = filterMenu->addAction(
        tr("仅搜索 Markdown 文件"));
    QAction* clearFiltersAction = filterMenu->addAction(
        tr("清空包含与排除规则"));
    m_filterOptionsButton->setMenu(filterMenu);
    includeHeader->addWidget(m_filterOptionsButton);
    filtersLayout->addLayout(includeHeader);

    m_includeEdit = new QLineEdit(m_filtersContainer);
    m_includeEdit->setObjectName(
        QStringLiteral("SearchIncludeEdit"));
    m_includeEdit->setClearButtonEnabled(true);
    m_includeEdit->setPlaceholderText(
        tr("例如 *.md, notes/**"));
    filtersLayout->addWidget(m_includeEdit);

    auto* excludeLabel = new QLabel(
        tr("要排除的文件"), m_filtersContainer);
    excludeLabel->setObjectName(
        QStringLiteral("SearchFilterLabel"));
    filtersLayout->addWidget(excludeLabel);

    m_excludeEdit = new QLineEdit(m_filtersContainer);
    m_excludeEdit->setObjectName(
        QStringLiteral("SearchExcludeEdit"));
    m_excludeEdit->setClearButtonEnabled(true);
    m_excludeEdit->setPlaceholderText(
        tr("例如 node_modules, dist"));
    filtersLayout->addWidget(m_excludeEdit);
    contentLayout->addWidget(m_filtersContainer);

    m_statusLabel = new QLabel(
        tr("输入关键词开始搜索"), content);
    m_statusLabel->setObjectName(
        QStringLiteral("SearchStatusLabel"));
    contentLayout->addWidget(m_statusLabel);

    m_resultsStack = new QStackedWidget(content);
    m_resultsStack->setObjectName(
        QStringLiteral("SearchResultsStack"));

    m_resultsList = new QListWidget(m_resultsStack);
    m_resultsList->setObjectName(
        QStringLiteral("SearchResultList"));
    m_resultsList->setFrameShape(QFrame::NoFrame);
    m_resultsList->setUniformItemSizes(true);
    m_resultsList->setSpacing(0);
    m_resultsList->setMouseTracking(true);
    m_resultsList->setSelectionMode(
        QAbstractItemView::SingleSelection);
    m_resultsList->setVerticalScrollMode(
        QAbstractItemView::ScrollPerPixel);
    m_resultsList->setHorizontalScrollBarPolicy(
        Qt::ScrollBarAlwaysOff);
    m_resultsList->setIconSize(QSize(16, 16));
    m_resultsList->setItemDelegate(
        new SearchResultDelegate(m_resultsList));
    m_resultsStack->addWidget(m_resultsList);

    auto* emptyPage = new QWidget(m_resultsStack);
    emptyPage->setObjectName(QStringLiteral("SearchEmptyPage"));
    auto* emptyLayout = new QVBoxLayout(emptyPage);
    emptyLayout->setContentsMargins(24, 24, 24, 24);
    emptyLayout->setSpacing(0);
    emptyLayout->addStretch();
    m_emptyLabel = new QLabel(
        tr("输入关键词搜索笔记内容"), emptyPage);
    m_emptyLabel->setObjectName(
        QStringLiteral("SearchEmptyLabel"));
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);
    emptyLayout->addWidget(m_emptyLabel);
    emptyLayout->addStretch();
    m_resultsStack->addWidget(emptyPage);
    m_resultsStack->setCurrentIndex(1);
    contentLayout->addWidget(m_resultsStack, 1);

    rootLayout->addWidget(content, 1);

    m_searchTimer = new QTimer(this);
    m_searchTimer->setSingleShot(true);
    m_searchTimer->setInterval(220);
    connect(
        m_searchTimer, &QTimer::timeout,
        this, &SearchPanel::startPendingSearch);

    m_watcherBase =
        new QFutureWatcher<DocumentSearchResponse>(this);
    connect(
        static_cast<QFutureWatcher<DocumentSearchResponse>*>(
            m_watcherBase),
        &QFutureWatcher<DocumentSearchResponse>::finished,
        this, &SearchPanel::handleSearchFinished);

    connect(m_filterToggle, &QToolButton::clicked,
            this, [this] {
                setFiltersExpanded(!m_filtersExpanded);
            });
    connect(m_modeTabs, &QTabBar::currentChanged,
            this, [this](int) {
                updateModeUi();
                scheduleSearch(true);
            });
    connect(m_queryEdit, &QLineEdit::textChanged,
            this, [this](const QString&) {
                scheduleSearch(false);
            });
    connect(m_queryEdit, &QLineEdit::returnPressed,
            this, [this] { scheduleSearch(true); });
    connect(m_includeEdit, &QLineEdit::textChanged,
            this, [this](const QString&) {
                scheduleSearch(false);
            });
    connect(m_excludeEdit, &QLineEdit::textChanged,
            this, [this](const QString&) {
                scheduleSearch(false);
            });
    connect(m_caseButton, &QToolButton::toggled,
            this, [this](bool) { scheduleSearch(false); });
    connect(m_wholeWordButton, &QToolButton::toggled,
            this, [this](bool) { scheduleSearch(false); });
    connect(m_regexButton, &QToolButton::toggled,
            this, [this](bool) { scheduleSearch(false); });
    connect(markdownOnlyAction, &QAction::triggered,
            this, [this] {
                m_includeEdit->setText(
                    QStringLiteral("*.md, *.markdown, *.mdown"));
            });
    connect(clearFiltersAction, &QAction::triggered,
            this, [this] {
                m_includeEdit->clear();
                m_excludeEdit->clear();
            });
    connect(m_resultsList, &QListWidget::itemClicked,
            this, [this](QListWidgetItem* item) {
                openResultItem(item);
            });
    connect(m_resultsList, &QListWidget::itemActivated,
            this, [this](QListWidgetItem* item) {
                openResultItem(item);
            });

    setFiltersExpanded(true);
    updateModeUi();
    refreshIcons();
}

SearchPanel::~SearchPanel()
{
    if (m_searchTimer) {
        m_searchTimer->stop();
    }
    if (m_runningCancelled) {
        m_runningCancelled->store(
            true, std::memory_order_relaxed);
    }
    if (m_watcherBase) {
        auto* watcher =
            static_cast<QFutureWatcher<DocumentSearchResponse>*>(
                m_watcherBase);
        if (watcher->isRunning()) {
            watcher->waitForFinished();
        }
    }
}

void SearchPanel::setSearchRoots(const QStringList& roots)
{
    QStringList normalized;
    for (const QString& root : roots) {
        const QFileInfo info(root);
        if (root.trimmed().isEmpty()
            || !info.exists() || !info.isDir()) {
            continue;
        }
        const QString canonical = info.canonicalFilePath().isEmpty()
            ? info.absoluteFilePath()
            : info.canonicalFilePath();
        if (!normalized.contains(canonical, Qt::CaseInsensitive)) {
            normalized.append(canonical);
        }
    }
    if (normalized == m_roots) {
        return;
    }
    m_roots = normalized;
    if (m_roots.isEmpty()) {
        ++m_searchSerial;
        m_searchTimer->stop();
        m_pendingSearch = false;
        if (m_runningCancelled) {
            m_runningCancelled->store(
                true, std::memory_order_relaxed);
        }
        clearResults(tr("没有可搜索的知识库"));
        m_statusLabel->setText(tr("没有可搜索的知识库"));
        return;
    }
    if (!m_queryEdit->text().trimmed().isEmpty()) {
        scheduleSearch(true);
    }
}

QStringList SearchPanel::searchRoots() const
{
    return m_roots;
}

void SearchPanel::focusSearchInput()
{
    m_queryEdit->setFocus(Qt::ShortcutFocusReason);
    m_queryEdit->selectAll();
}

void SearchPanel::refreshIcons()
{
    const QString chevron = m_filtersExpanded
        ? QStringLiteral("ic_fluent_chevron_down_20_regular")
        : QStringLiteral("ic_fluent_chevron_right_20_regular");
    m_filterToggle->setIcon(themedIcon(chevron, 14));
    m_filterOptionsButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_more_horizontal_20_regular"),
        16));
    for (int index = 0;
         index < m_resultsList->count(); ++index) {
        QListWidgetItem* item = m_resultsList->item(index);
        if (item) {
            item->setIcon(iconForPath(
                item->data(FilePathRole).toString()));
        }
    }
}

DocumentSearchMode SearchPanel::searchMode() const
{
    return m_modeTabs->currentIndex() == 1
        ? DocumentSearchMode::Files
        : DocumentSearchMode::Content;
}

QSize SearchPanel::sizeHint() const
{
    return QSize(420, 620);
}

void SearchPanel::scheduleSearch(bool immediate)
{
    ++m_searchSerial;
    m_pendingSearch = true;
    if (m_running && m_runningCancelled) {
        m_runningCancelled->store(
            true, std::memory_order_relaxed);
    }

    const bool hasQuery =
        !m_queryEdit->text().trimmed().isEmpty();
    if (!hasQuery) {
        m_searchTimer->stop();
        m_pendingSearch = false;
        const bool files =
            searchMode() == DocumentSearchMode::Files;
        clearResults(
            files
                ? tr("输入文件名或路径搜索笔记")
                : tr("输入关键词搜索笔记内容"));
        m_statusLabel->setText(
            files
                ? tr("输入文件名或路径开始搜索")
                : tr("输入关键词开始搜索"));
        return;
    }
    if (m_roots.isEmpty()) {
        m_searchTimer->stop();
        m_pendingSearch = false;
        clearResults(tr("没有可搜索的知识库"));
        m_statusLabel->setText(tr("没有可搜索的知识库"));
        return;
    }

    m_statusLabel->setText(tr("正在搜索..."));
    if (immediate) {
        m_searchTimer->stop();
        startPendingSearch();
    } else {
        m_searchTimer->start();
    }
}

void SearchPanel::startPendingSearch()
{
    if (m_running || !m_pendingSearch) {
        return;
    }
    const DocumentSearchRequest request = currentRequest();
    if (request.query.isEmpty() || request.roots.isEmpty()) {
        m_pendingSearch = false;
        return;
    }

    m_pendingSearch = false;
    m_running = true;
    m_runningSerial = m_searchSerial;
    m_runningCancelled =
        std::make_shared<std::atomic_bool>(false);
    const auto cancelled = m_runningCancelled;
    auto* watcher =
        static_cast<QFutureWatcher<DocumentSearchResponse>*>(
            m_watcherBase);
    watcher->setFuture(QtConcurrent::run(
        [request, cancelled] {
            return DocumentSearchService::search(
                request, cancelled);
        }));
}

void SearchPanel::handleSearchFinished()
{
    auto* watcher =
        static_cast<QFutureWatcher<DocumentSearchResponse>*>(
            m_watcherBase);
    const DocumentSearchResponse response = watcher->result();
    const quint64 finishedSerial = m_runningSerial;
    m_running = false;
    m_runningCancelled.reset();

    if (!response.cancelled
        && finishedSerial == m_searchSerial) {
        applyResponse(response);
    }
    if (m_pendingSearch && !m_searchTimer->isActive()) {
        startPendingSearch();
    }
}

void SearchPanel::applyResponse(
    const DocumentSearchResponse& response)
{
    if (!response.error.isEmpty()) {
        clearResults(tr("搜索失败"));
        m_statusLabel->setText(
            tr("搜索失败：%1").arg(response.error));
        emit statusMessage(
            tr("搜索失败：%1").arg(response.error));
        return;
    }

    rebuildResultItems(response.results);
    if (response.results.isEmpty()) {
        clearResults(
            searchMode() == DocumentSearchMode::Files
                ? tr("没有匹配的文件")
                : tr("未找到匹配结果"));
        m_statusLabel->setText(tr("0 个结果"));
        return;
    }

    m_resultsStack->setCurrentIndex(0);
    m_statusLabel->setText(
        response.truncated
            ? tr("%1 个结果（仅显示前 %2 个）")
                  .arg(response.results.size())
                  .arg(response.results.size())
            : tr("%1 个结果").arg(response.results.size()));
}

void SearchPanel::rebuildResultItems(
    const QVector<DocumentSearchResult>& results)
{
    m_resultsList->clear();
    for (const DocumentSearchResult& result : results) {
        auto* item = new QListWidgetItem(m_resultsList);
        item->setIcon(iconForPath(result.filePath));
        item->setData(FilePathRole, result.filePath);
        item->setData(LineRole, result.line);
        item->setData(ColumnRole, result.column);
        item->setData(MatchLengthRole, result.matchLength);
        item->setData(FileNameRole, result.fileName);
        item->setData(
            DirectoryLabelRole, result.directoryLabel);
        item->setData(PreviewRole, result.preview);
        item->setData(
            HighlightStartRole, result.highlightStart);
        item->setData(
            HighlightLengthRole, result.highlightLength);
        item->setSizeHint(QSize(0, kResultRowHeight));
        QString toolTip =
            QDir::toNativeSeparators(result.filePath);
        if (result.line > 0) {
            toolTip += tr("\n第 %1 行").arg(result.line);
        }
        item->setToolTip(toolTip);
    }
}

void SearchPanel::clearResults(const QString& emptyText)
{
    m_resultsList->clear();
    m_emptyLabel->setText(emptyText);
    m_resultsStack->setCurrentIndex(1);
}

void SearchPanel::updateModeUi()
{
    const bool files =
        searchMode() == DocumentSearchMode::Files;
    m_queryEdit->setPlaceholderText(
        files ? tr("搜索文件名或路径") : tr("搜索内容"));
    if (m_queryEdit->text().trimmed().isEmpty()
        && !m_running) {
        m_emptyLabel->setText(
            files
                ? tr("输入文件名或路径搜索笔记")
                : tr("输入关键词搜索笔记内容"));
        m_resultsStack->setCurrentIndex(1);
        m_statusLabel->setText(
            files
                ? tr("输入文件名或路径开始搜索")
                : tr("输入关键词开始搜索"));
    }
}

void SearchPanel::setFiltersExpanded(bool expanded)
{
    m_filtersExpanded = expanded;
    m_filtersContainer->setVisible(expanded);
    m_filterToggle->setIcon(themedIcon(
        expanded
            ? QStringLiteral(
                  "ic_fluent_chevron_down_20_regular")
            : QStringLiteral(
                  "ic_fluent_chevron_right_20_regular"),
        14));
    const QString toolTip = expanded
        ? tr("收起文件筛选")
        : tr("展开文件筛选");
    m_filterToggle->setToolTip(toolTip);
    m_filterToggle->setAccessibleName(toolTip);
}

void SearchPanel::openResultItem(QListWidgetItem* item)
{
    if (!item) {
        return;
    }
    const QString filePath =
        item->data(FilePathRole).toString();
    if (filePath.isEmpty()) {
        return;
    }
    m_resultsList->setCurrentItem(item);
    emit openResultRequested(
        filePath,
        item->data(LineRole).toInt(),
        item->data(ColumnRole).toInt(),
        item->data(MatchLengthRole).toInt());
}

DocumentSearchRequest SearchPanel::currentRequest() const
{
    DocumentSearchRequest request;
    request.roots = m_roots;
    request.query = m_queryEdit->text().trimmed();
    request.includePatterns = m_includeEdit->text();
    request.excludePatterns = m_excludeEdit->text();
    request.mode = searchMode();
    request.caseSensitive = m_caseButton->isChecked();
    request.wholeWord = m_wholeWordButton->isChecked();
    request.useRegex = m_regexButton->isChecked();
    request.maxResults = kMaximumResults;
    return request;
}

QIcon SearchPanel::iconForPath(const QString& path) const
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    const bool markdown =
        suffix == QStringLiteral("md")
        || suffix == QStringLiteral("markdown")
        || suffix == QStringLiteral("mdown");
    return themedIcon(
        markdown
            ? QStringLiteral(
                  "ic_fluent_document_markdown_20_regular")
            : QStringLiteral("ic_fluent_document_20_regular"),
        16);
}