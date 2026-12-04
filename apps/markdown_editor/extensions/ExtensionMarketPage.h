#pragma once

#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTextBrowser;

namespace Nebula::Extensions {
struct MarketEntry;
class MarketClient;
class Runtime;
}

class ExtensionMarketPage final : public QWidget
{
    Q_OBJECT

public:
    ExtensionMarketPage(
        Nebula::Extensions::Runtime* runtime,
        Nebula::Extensions::MarketClient* market,
        QWidget* parent = nullptr);

    void refresh();

signals:
    void openExtensionRequested(const QString& id);
    void statusMessage(const QString& message);

private:
    void loadCatalog();
    void importDirectory();
    void installSelected();
    void openSelected();
    void removeSelected();
    void refreshList();
    void showEntry(const QString& id);
    void updateButtons();
    bool selectedMarketEntry(
        QString* id,
        const Nebula::Extensions::MarketEntry** entry = nullptr) const;

    Nebula::Extensions::Runtime* m_runtime = nullptr;
    Nebula::Extensions::MarketClient* m_market = nullptr;
    QLineEdit* m_url = nullptr;
    QPushButton* m_loadButton = nullptr;
    QPushButton* m_importButton = nullptr;
    QPushButton* m_installButton = nullptr;
    QPushButton* m_openButton = nullptr;
    QPushButton* m_removeButton = nullptr;
    QListWidget* m_list = nullptr;
    QTextBrowser* m_details = nullptr;
    QLabel* m_status = nullptr;
    bool m_refreshing = false;
};
