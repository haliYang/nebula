#include <nebula/skills/SkillMarket.h>

#include <nebula/skills/SkillRuntime.h>

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace Nebula::Skills {
namespace {

constexpr qint64 kMaximumCatalogBytes = 2 * 1024 * 1024;
constexpr qint64 kMaximumBundleBytes = 16 * 1024 * 1024;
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
        "User-Agent", QByteArrayLiteral("NebulaSkillMarket/1.0"));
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
    qRegisterMetaType<Nebula::Skills::MarketEntry>();
}

void MarketClient::loadCatalog(const QUrl& catalogUrl)
{
    if (isCatalogLoading() || isInstalling()) {
        emit catalogFailed(tr("市场正在处理其他任务。"));
        return;
    }
    if (!supportedSource(catalogUrl)) {
        emit catalogFailed(
            tr("市场地址必须使用 HTTPS、localhost HTTP 或本地文件。"));
        return;
    }
    m_catalogUrl = catalogUrl;
    m_catalogName.clear();
    m_entries.clear();
    m_catalogReply = m_network->get(sourceRequest(catalogUrl));
    emit catalogLoading();
    connect(
        m_catalogReply, &QNetworkReply::finished,
        this, [this] {
            QNetworkReply* reply = m_catalogReply;
            if (reply) {
                finishCatalog(reply);
            }
        });
}

void MarketClient::installSkill(
    const QString& id, bool update)
{
    if (isCatalogLoading() || isInstalling()) {
        emit installFailed(id, tr("市场正在处理其他任务。"));
        return;
    }
    const MarketEntry* entry = find(id);
    if (!entry) {
        emit installFailed(id, tr("未找到市场 Skill：%1").arg(id));
        return;
    }
    if (!compatibleSource(
            m_catalogUrl, entry->downloadUrl)) {
        emit installFailed(
            id, tr("Skill 下载地址不受支持。"));
        return;
    }
    m_installingId = id;
    m_updateInstall = update;
    m_installReply =
        m_network->get(sourceRequest(entry->downloadUrl));
    emit installStarted(id);
    connect(
        m_installReply, &QNetworkReply::finished,
        this, [this, id] {
            QNetworkReply* reply = m_installReply;
            if (reply) {
                finishInstall(reply, id);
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
    if (url.isLocalFile()) {
        return true;
    }
    if (url.scheme() == QStringLiteral("https")) {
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
    if (catalogUrl.isLocalFile()) {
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
    const QNetworkReply::NetworkError networkError =
        reply->error();
    const QString networkMessage = reply->errorString();
    releaseReply(m_catalogReply);
    if (networkError != QNetworkReply::NoError) {
        emit catalogFailed(
            tr("市场索引加载失败：%1").arg(networkMessage));
        return;
    }
    if (body.isEmpty() || body.size() > kMaximumCatalogBytes) {
        emit catalogFailed(
            tr("市场索引为空或超过 2 MB。"));
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        emit catalogFailed(
            tr("市场索引 JSON 无效：%1")
                .arg(parseError.errorString()));
        return;
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt(-1) != 1) {
        emit catalogFailed(tr("不支持的市场索引版本。"));
        return;
    }
    const QJsonArray skills =
        root.value(QStringLiteral("skills")).toArray();
    if (skills.size() > kMaximumCatalogEntries) {
        emit catalogFailed(tr("市场条目超过 500 个。"));
        return;
    }

    QVector<MarketEntry> entries;
    for (const QJsonValue& value : skills) {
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
            entry.permissions.append(permission.toString());
        }
        if (entry.id.isEmpty() || entry.name.isEmpty()
            || entry.version.isEmpty()
            || !entry.downloadUrl.isValid()
            || !validHash(entry.sha256)) {
            continue;
        }
        bool duplicate = false;
        for (const MarketEntry& existing : entries) {
            if (existing.id == entry.id) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            entries.append(entry);
        }
    }
    m_catalogName = root.value(QStringLiteral("name"))
                        .toString(tr("Skill 市场"))
                        .trimmed();
    m_entries = entries;
    emit catalogLoaded(m_catalogName, m_entries);
}

void MarketClient::finishInstall(
    QNetworkReply* reply,
    const QString& id)
{
    const QByteArray body = reply->readAll();
    const QNetworkReply::NetworkError networkError =
        reply->error();
    const QString networkMessage = reply->errorString();
    releaseReply(m_installReply);
    m_installingId.clear();
    const bool update = m_updateInstall;
    m_updateInstall = false;
    if (networkError != QNetworkReply::NoError) {
        emit installFailed(
            id, tr("Skill 下载失败：%1").arg(networkMessage));
        return;
    }
    const MarketEntry* entry = find(id);
    if (!entry) {
        emit installFailed(id, tr("市场条目已失效。"));
        return;
    }
    if (body.isEmpty() || body.size() > kMaximumBundleBytes) {
        emit installFailed(
            id, tr("Skill 包为空或超过 16 MB。"));
        return;
    }
    if (entry->size >= 0 && body.size() != entry->size) {
        emit installFailed(
            id, tr("Skill 包大小与市场索引不一致。"));
        return;
    }
    const QString actualHash = QString::fromLatin1(
        QCryptographicHash::hash(
            body, QCryptographicHash::Sha256)
            .toHex());
    if (actualHash != entry->sha256) {
        emit installFailed(
            id, tr("Skill 包 SHA-256 校验失败。"));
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

} // namespace Nebula::Skills
