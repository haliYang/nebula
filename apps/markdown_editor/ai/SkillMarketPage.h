#pragma once

#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTextBrowser;

namespace Nebula::Skills {
class MarketClient;
class Runtime;
}

class SkillMarketPage final : public QWidget
{
    Q_OBJECT

public:
    SkillMarketPage(
        Nebula::Skills::MarketClient* market,
        Nebula::Skills::Runtime* runtime,
        QWidget* parent = nullptr);

signals:
    void statusMessage(const QString& message);

private:
    void loadCatalog();
    void installSelected();
    void refreshCatalog();
    void showEntry(const QString& id);
    void updateButtons();

    Nebula::Skills::MarketClient* m_market = nullptr;
    Nebula::Skills::Runtime* m_runtime = nullptr;
    QLineEdit* m_url = nullptr;
    QPushButton* m_loadButton = nullptr;
    QPushButton* m_installButton = nullptr;
    QLabel* m_status = nullptr;
    QListWidget* m_list = nullptr;
    QTextBrowser* m_details = nullptr;
};
