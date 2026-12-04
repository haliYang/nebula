#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

class QNetworkAccessManager;
class QNetworkReply;

namespace Nebula::Extensions {

class Runtime;

struct MarketEntry
{
    QString id;
    QString name;
    QString version;
    QString description;
    QString publisher;
    QString minimumEditorVersion;
    QUrl downloadUrl;
    QString sha256;
    qint64 size = -1;
    QStringList permissions;
    QStringList categories;
};

class MarketClient final : public QObject
{
    Q_OBJECT

public:
    explicit MarketClient(
        Runtime* runtime,
        QObject* parent = nullptr);

    void loadCatalog(const QUrl& catalogUrl);
    void installExtension(
        const QString& id,
        bool update = false);

    bool isCatalogLoading() const;
    bool isInstalling() const;
    QString catalogName() const;
    QVector<MarketEntry> entries() const;
    const MarketEntry* find(const QString& id) const;

signals:
    void catalogLoading();
    void catalogLoaded(
        const QString& name,
        const QVector<Nebula::Extensions::MarketEntry>& entries);
    void catalogFailed(const QString& error);
    void installStarted(const QString& id);
    void installFinished(const QString& id);
    void installFailed(
        const QString& id,
        const QString& error);

private:
    bool supportedSource(const QUrl& url) const;
    bool compatibleSource(
        const QUrl& catalogUrl,
        const QUrl& downloadUrl) const;
    void finishCatalog(QNetworkReply* reply);
    void finishInstall(
        QNetworkReply* reply,
        const QString& id);
    void releaseReply(QNetworkReply*& reply);

    Runtime* m_runtime = nullptr;
    QNetworkAccessManager* m_network = nullptr;
    QNetworkReply* m_catalogReply = nullptr;
    QNetworkReply* m_installReply = nullptr;
    QUrl m_catalogUrl;
    QString m_catalogName;
    QVector<MarketEntry> m_entries;
    bool m_updateInstall = false;
};

} // namespace Nebula::Extensions

Q_DECLARE_METATYPE(Nebula::Extensions::MarketEntry)
