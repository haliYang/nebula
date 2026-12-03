#pragma once

#include <QSet>
#include <QVector>
#include <QtGlobal>

class TabNavigationHistory
{
public:
    void reset()
    {
        m_entries.clear();
        m_index = -1;
    }

    void record(quint64 tabId)
    {
        if (tabId == 0) {
            return;
        }
        if (m_index >= 0
            && m_index < m_entries.size()
            && m_entries.at(m_index) == tabId) {
            return;
        }
        if (m_index + 1 < m_entries.size()) {
            m_entries.resize(m_index + 1);
        }
        m_entries.append(tabId);
        constexpr int kMaximumEntries = 100;
        while (m_entries.size() > kMaximumEntries) {
            m_entries.removeFirst();
        }
        m_index = m_entries.size() - 1;
    }

    void prune(
        const QSet<quint64>& validIds,
        quint64 currentTabId)
    {
        const int previousIndex = m_index;
        QVector<quint64> filtered;
        int filteredCurrentIndex = -1;
        for (int index = 0; index < m_entries.size(); ++index) {
            const quint64 tabId = m_entries.at(index);
            if (!validIds.contains(tabId)) {
                continue;
            }
            if (!filtered.isEmpty()
                && filtered.constLast() == tabId) {
                continue;
            }
            if (index == previousIndex) {
                filteredCurrentIndex = filtered.size();
            }
            filtered.append(tabId);
        }
        m_entries = filtered;

        if (currentTabId != 0) {
            if (filteredCurrentIndex >= 0
                && filteredCurrentIndex < m_entries.size()
                && m_entries.at(filteredCurrentIndex)
                    == currentTabId) {
                m_index = filteredCurrentIndex;
            } else {
                const int currentIndex =
                    m_entries.lastIndexOf(currentTabId);
                if (currentIndex >= 0) {
                    m_index = currentIndex;
                } else {
                    m_entries.append(currentTabId);
                    m_index = m_entries.size() - 1;
                }
            }
        } else {
            m_index = m_entries.isEmpty()
                ? -1 : m_entries.size() - 1;
        }
    }

    bool canGoBack() const
    {
        return m_index > 0;
    }

    bool canGoForward() const
    {
        return m_index >= 0
            && m_index + 1 < m_entries.size();
    }

    quint64 goBack()
    {
        if (!canGoBack()) {
            return 0;
        }
        --m_index;
        return m_entries.at(m_index);
    }

    quint64 goForward()
    {
        if (!canGoForward()) {
            return 0;
        }
        ++m_index;
        return m_entries.at(m_index);
    }

    int currentIndex() const
    {
        return m_index;
    }

    const QVector<quint64>& entries() const
    {
        return m_entries;
    }

private:
    QVector<quint64> m_entries;
    int m_index = -1;
};
