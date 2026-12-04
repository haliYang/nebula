#include "nebula/extensions/ExtensionMarket.h"

#include "nebula/extensions/ExtensionRuntime.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <algorithm>
#include <utility>

namespace Nebula::Extensions {
namespace {

constexpr qint64 kMaximumCatalogBytes = 2 * 1024 * 1024;
constexpr qint64 kMaximumBundleBytes = 48 * 1024 * 1024;
constexpr int kMaximumCatalogEntries = 500;

QString normalizedHash(QString hash)
{
    hash = hash.trimmed().toLower();
    if (hash.startsWith(QStringLiteral("sha256:"))) {
        hash.remove(0, 7);
    }
    return hash;
}

bool validHash(const QString& hash)
{
    if (hash.size() != 64) {
        return false;
    }
    for (QChar character : hash) {
        if (!((character >= QLatin1Char('0')
               && character <= QLatin1Char('9'))
              || (character >= QLatin1Char('a')
                  && character <= QLatin1Char('f')))) {
            return false;
        }
    }
    return true;
}

QNetworkRequest sourceRequest(const QUrl& url)
{
    QNetworkRequest request(url);
    request.setRawHeader(
        "Accept", QByteArrayLiteral("application/json"));
    request.setRawHeader(
        "User-Agent",
        QByteArrayLiteral("NebulaExtensionMarket/1.0"));
#if QT_VERSION >= QT_VERSION_CHECK(5, 9, 0)
    request.setAttribute(
        QNetworkRequest::RedirectPolicyAttribute,
        QNetworkRequest::NoLessSafeRedirectPolicy);
#endif
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    request.setTransferTimeout(30000);
#endif
    return request;
}

} // namespace

MarketClient::MarketClient(
    Runtime* runtime,
    QObject* parent)
    : QObject(parent)
    , m_runtime(runtime)
    , m_network(new QNetworkAccessManager(this))
{
    qRegisterMetaType<Nebula::Extensions::MarketEntry>();
}

void MarketClient::loadCatalog(const QUrl& catalogUrl)
{
    if (isCatalogLoading() || isInstalling()) {
        emit catalogFailed(tr("扩展市场正在处理其他任务。"));
        return;
    }
    if (!supportedSource(catalogUrl)) {
        emit catalogFailed(
            tr("市场地址必须使用 HTTPS、localhost HTTP、qrc 或本地文件。"));
        return;
    }
    m_catalogUrl = catalogUrl;
    m_catalogName.clear();
    m_entries.clear();
    m_catalogReply =
        m_network->get(sourceRequest(catalogUrl));
    emit catalogLoading();
    connect(
        m_catalogReply, &QNetworkReply::finished,
        this, [this] {
            if (m_catalogReply) {
                finishCatalog(m_catalogReply);
            }
        });
}

void MarketClient::installExtension(
    const QString& id,
    bool update)
{
    if (isCatalogLoading() || isInstalling()) {
        emit installFailed(id, tr("扩展市场正在处理其他任务。"));
        return;
    }
    const MarketEntry* entry = find(id);
    if (!entry) {
        emit installFailed(
            id, tr("未找到市场扩展：%1").arg(id));
        return;
    }
    if (!compatibleSource(
            m_catalogUrl, entry->downloadUrl)) {
        emit installFailed(id, tr("扩展下载地址不受支持。"));
        return;
    }
    m_updateInstall = update;
    m_installReply =
        m_network->get(sourceRequest(entry->downloadUrl));
    emit installStarted(id);
    connect(
        m_installReply, &QNetworkReply::finished,
        this, [this, id] {
            if (m_installReply) {
                finishInstall(m_installReply, id);
            }
        });
}

bool MarketClient::isCatalogLoading() const
{
    return m_catalogReply != nullptr;
}

bool MarketClient::isInstalling() const
{
    return m_installReply != nullptr;
}

QString MarketClient::catalogName() const
{
    return m_catalogName;
}

QVector<MarketEntry> MarketClient::entries() const
{
    return m_entries;
}

const MarketEntry* MarketClient::find(const QString& id) const
{
    for (const MarketEntry& entry : m_entries) {
        if (entry.id == id) {
            return &entry;
        }
    }
    return nullptr;
}

bool MarketClient::supportedSource(const QUrl& url) const
{
    if (!url.isValid()) {
        return false;
    }
    if (url.isLocalFile()
        || url.scheme() == QStringLiteral("qrc")
        || url.scheme() == QStringLiteral("https")) {
        return true;
    }
    return url.scheme() == QStringLiteral("http")
        && (url.host() == QStringLiteral("localhost")
            || url.host() == QStringLiteral("127.0.0.1")
            || url.host() == QStringLiteral("::1"));
}

bool MarketClient::compatibleSource(
    const QUrl& catalogUrl,
    const QUrl& downloadUrl) const
{
    if (!supportedSource(downloadUrl)) {
        return false;
    }
    if (catalogUrl.isLocalFile()
        || catalogUrl.scheme() == QStringLiteral("qrc")) {
        return true;
    }
    if (catalogUrl.scheme() == QStringLiteral("https")) {
        return downloadUrl.scheme() == QStringLiteral("https");
    }
    return downloadUrl.scheme() == QStringLiteral("http")
        && (downloadUrl.host() == QStringLiteral("localhost")
            || downloadUrl.host() == QStringLiteral("127.0.0.1")
            || downloadUrl.host() == QStringLiteral("::1"));
}

void MarketClient::finishCatalog(QNetworkReply* reply)
{
    const QByteArray body = reply->readAll();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString networkMessage = reply->errorString();
    releaseReply(m_catalogReply);
    if (networkError != QNetworkReply::NoError) {
        emit catalogFailed(
            tr("扩展市场索引加载失败：%1").arg(networkMessage));
        return;
    }
    if (body.isEmpty() || body.size() > kMaximumCatalogBytes) {
        emit catalogFailed(
            tr("扩展市场索引为空或超过 2 MB。"));
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        emit catalogFailed(
            tr("扩展市场索引 JSON 无效：%1")
                .arg(parseError.errorString()));
        return;
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt(-1) != 1) {
        emit catalogFailed(tr("不支持的扩展市场索引版本。"));
        return;
    }
    const QJsonArray extensionValues =
        root.value(QStringLiteral("extensions")).toArray();
    if (extensionValues.size() > kMaximumCatalogEntries) {
        emit catalogFailed(tr("扩展市场条目超过 500 个。"));
        return;
    }

    QVector<MarketEntry> entries;
    for (const QJsonValue& value : extensionValues) {
        const QJsonObject object = value.toObject();
        MarketEntry entry;
        entry.id =
            object.value(QStringLiteral("id")).toString().trimmed();
        entry.name =
            object.value(QStringLiteral("name")).toString().trimmed();
        entry.version =
            object.value(QStringLiteral("version")).toString().trimmed();
        entry.description =
            object.value(QStringLiteral("description")).toString();
        entry.publisher =
            object.value(QStringLiteral("publisher")).toString().trimmed();
        entry.minimumEditorVersion =
            object.value(QStringLiteral("minEditorVersion"))
                .toString().trimmed();
        entry.downloadUrl = m_catalogUrl.resolved(
            QUrl(object.value(QStringLiteral("downloadUrl"))
                     .toString().trimmed()));
        entry.sha256 = normalizedHash(
            object.value(QStringLiteral("sha256")).toString());
        entry.size = object.contains(QStringLiteral("size"))
            ? object.value(QStringLiteral("size"))
                  .toVariant().toLongLong()
            : -1;
        for (const QJsonValue& permission :
             object.value(QStringLiteral("permissions")).toArray()) {
            const QString name = permission.toString().trimmed();
            if (!name.isEmpty()) {
                entry.permissions.append(name);
            }
        }
        for (const QJsonValue& category :
             object.value(QStringLiteral("categories")).toArray()) {
            const QString name = category.toString().trimmed();
            if (!name.isEmpty()) {
                entry.categories.append(name);
            }
        }
        if (entry.id.isEmpty() || entry.name.isEmpty()
            || entry.version.isEmpty()
            || !entry.downloadUrl.isValid()
            || !validHash(entry.sha256)) {
            continue;
        }
        const bool duplicate =
            std::any_of(
                entries.cbegin(), entries.cend(),
                [&entry](const MarketEntry& existing) {
                    return existing.id == entry.id;
                });
        if (!duplicate) {
            entries.append(entry);
        }
    }
    m_catalogName = root.value(QStringLiteral("name"))
                        .toString(tr("Nebula 扩展市场"))
                        .trimmed();
    m_entries = std::move(entries);
    emit catalogLoaded(m_catalogName, m_entries);
}

void MarketClient::finishInstall(
    QNetworkReply* reply,
    const QString& id)
{
    const QByteArray body = reply->readAll();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString networkMessage = reply->errorString();
    releaseReply(m_installReply);
    const bool update = m_updateInstall;
    m_updateInstall = false;
    if (networkError != QNetworkReply::NoError) {
        emit installFailed(
            id, tr("扩展下载失败：%1").arg(networkMessage));
        return;
    }
    const MarketEntry* entry = find(id);
    if (!entry) {
        emit installFailed(id, tr("市场条目已失效。"));
        return;
    }
    if (body.isEmpty() || body.size() > kMaximumBundleBytes) {
        emit installFailed(id, tr("扩展包为空或超过 48 MB。"));
        return;
    }
    if (entry->size >= 0 && body.size() != entry->size) {
        emit installFailed(
            id, tr("扩展包大小与市场索引不一致。"));
        return;
    }
    const QString actualHash = QString::fromLatin1(
        QCryptographicHash::hash(
            body, QCryptographicHash::Sha256).toHex());
    if (actualHash != entry->sha256) {
        emit installFailed(id, tr("扩展包 SHA-256 校验失败。"));
        return;
    }
    QString error;
    const bool installed = update
        ? m_runtime->updateFromBundle(body, id, &error)
        : m_runtime->installFromBundle(body, id, &error);
    if (!installed) {
        emit installFailed(id, error);
        return;
    }
    emit installFinished(id);
}

void MarketClient::releaseReply(QNetworkReply*& reply)
{
    if (!reply) {
        return;
    }
    reply->deleteLater();
    reply = nullptr;
}

} // namespace Nebula::Extensions
