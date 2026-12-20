#include "UpdateService.h"

#include <QCryptographicHash>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryFile>
#include <QTimer>
#include <QUuid>
#include <QVersionNumber>

#include <algorithm>
#include <iterator>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {
constexpr auto kLastCheckKey = "updates/lastCheckUtc";
constexpr auto kPreparedUpdateFileName = "prepared-update.json";
constexpr int kCheckCacheSeconds = 24 * 60 * 60;
constexpr int kCheckTimeoutMs = 30 * 1000;
constexpr int kDownloadTimeoutMs = 2 * 60 * 1000;
constexpr qint64 kReservedDiskBytes = 64LL * 1024 * 1024;

#ifdef Q_OS_WIN
QString loadedQtCoreLibraryPath()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#if defined(QT_DEBUG) || defined(_DEBUG)
    constexpr wchar_t libraryName[] = L"Qt6Cored.dll";
#else
    constexpr wchar_t libraryName[] = L"Qt6Core.dll";
#endif
#else
#if defined(QT_DEBUG) || defined(_DEBUG)
    constexpr wchar_t libraryName[] = L"Qt5Cored.dll";
#else
    constexpr wchar_t libraryName[] = L"Qt5Core.dll";
#endif
#endif
    HMODULE module = GetModuleHandleW(libraryName);
    if (!module) {
        return QString();
    }
    wchar_t buffer[32768];
    const DWORD length = GetModuleFileNameW(
        module, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer)) {
        return QString();
    }
    return QDir::fromNativeSeparators(
        QString::fromWCharArray(buffer, static_cast<int>(length)));
}
#endif

QNetworkRequest makeRequest(const QUrl& url)
{
    QNetworkRequest request(url);
    request.setAttribute(
        QNetworkRequest::RedirectPolicyAttribute,
        QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader(
        QByteArrayLiteral("User-Agent"),
        QByteArrayLiteral("Nebula-Markdown-Editor/")
            + QCoreApplication::applicationVersion().toUtf8());
    request.setRawHeader(
        QByteArrayLiteral("Accept"),
        QByteArrayLiteral("application/vnd.github+json"));
    request.setRawHeader(
        QByteArrayLiteral("X-GitHub-Api-Version"),
        QByteArrayLiteral("2022-11-28"));
    return request;
}

bool writeAll(QSaveFile* file, const QByteArray& data)
{
    qint64 offset = 0;
    while (offset < data.size()) {
        const qint64 written =
            file->write(data.constData() + offset,
                        data.size() - offset);
        if (written <= 0) {
            return false;
        }
        offset += written;
    }
    return true;
}

void pruneOldUpdateDirectories(
    const QString& root, int ageDays)
{
    const QDateTime threshold =
        QDateTime::currentDateTimeUtc().addDays(-ageDays);
    const QFileInfoList entries =
        QDir(root).entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot,
            QDir::Time);
    for (const QFileInfo& entry : entries) {
        if (entry.lastModified().toUTC() < threshold) {
            QDir(entry.absoluteFilePath()).removeRecursively();
        }
    }
}
}

UpdateService::UpdateService(QObject* parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
    , m_timeoutTimer(new QTimer(this))
    , m_versionListTimer(new QTimer(this))
    , m_apiUrl(QUrl(QStringLiteral(
          "https://api.github.com/repos/haliYang/nebula/releases/latest")))
    , m_releasesUrl(QUrl(QStringLiteral(
          "https://api.github.com/repos/haliYang/nebula/releases?per_page=50")))
    , m_currentVersion(QCoreApplication::applicationVersion())
    , m_downloadDirectory(
          QStandardPaths::writableLocation(
              QStandardPaths::AppDataLocation)
          + QStringLiteral("/updates"))
{
    const QString apiOverride =
        qEnvironmentVariable("NEBULA_UPDATE_API_URL");
    if (!apiOverride.trimmed().isEmpty()) {
        m_apiUrl = QUrl(apiOverride);
    }
    const QString releasesOverride =
        qEnvironmentVariable("NEBULA_UPDATE_RELEASES_URL");
    if (!releasesOverride.trimmed().isEmpty()) {
        m_releasesUrl = QUrl(releasesOverride);
    }
    const QString downloadOverride =
        qEnvironmentVariable("NEBULA_UPDATE_DOWNLOAD_DIR");
    if (!downloadOverride.trimmed().isEmpty()) {
        m_downloadDirectory = downloadOverride;
    }

    m_timeoutTimer->setSingleShot(true);
    connect(m_timeoutTimer, &QTimer::timeout, this, [this] {
        if (!m_activeReply) {
            return;
        }
        m_timedOut = true;
        m_activeReply->abort();
    });
    m_versionListTimer->setSingleShot(true);
    connect(m_versionListTimer, &QTimer::timeout, this, [this] {
        if (m_versionListReply) {
            m_versionListReply->abort();
        }
    });
    pruneOldUpdateDirectories(
        QDir(m_downloadDirectory)
            .filePath(QStringLiteral("runtime")),
        7);
    pruneOldUpdateDirectories(
        QDir(m_downloadDirectory)
            .filePath(QStringLiteral("backups")),
        30);
    pruneOldUpdateDirectories(m_downloadDirectory, 30);
    restorePreparedUpdate();
}

UpdateService::~UpdateService()
{
    if (m_activeReply) {
        m_activeReply->abort();
    }
    if (m_versionListReply) {
        m_versionListReply->abort();
    }
    cleanupDownloadObjects(true);
}

UpdateService::State UpdateService::state() const
{
    return m_state;
}

QString UpdateService::currentVersion() const
{
    return m_currentVersion;
}

QString UpdateService::latestVersion() const
{
    return m_release.version;
}

QString UpdateService::releaseUrl() const
{
    return m_release.releaseUrl;
}

QString UpdateService::archivePath() const
{
    return m_archivePath;
}

qint64 UpdateService::assetSize() const
{
    return m_release.assetSize;
}

QString UpdateService::targetVersion() const
{
    return m_release.version;
}

bool UpdateService::targetIsDowngrade() const
{
    return compareVersions(
               m_currentVersion, m_release.version) > 0;
}

bool UpdateService::targetIsReinstall() const
{
    return compareVersions(
               m_currentVersion, m_release.version) == 0;
}

UpdateService::VersionListState
UpdateService::versionListState() const
{
    return m_versionListState;
}

QVector<UpdateService::ReleaseInfo>
UpdateService::releases() const
{
    return m_releases;
}

void UpdateService::setCurrentVersion(const QString& version)
{
    bool ok = false;
    const QString normalized = normalizedVersion(version, &ok);
    if (ok) {
        m_currentVersion = normalized;
        if (m_state == State::Idle) {
            restorePreparedUpdate();
        }
    }
}

void UpdateService::setApiUrl(const QUrl& url)
{
    if (!m_activeReply && url.isValid()) {
        m_apiUrl = url;
    }
}

void UpdateService::setReleasesUrl(const QUrl& url)
{
    if (!m_versionListReply && url.isValid()) {
        m_releasesUrl = url;
    }
}

void UpdateService::setDownloadDirectory(const QString& directory)
{
    if (!m_activeReply && !directory.trimmed().isEmpty()) {
        m_downloadDirectory = directory;
        if (m_state == State::Idle) {
            restorePreparedUpdate();
        }
    }
}

void UpdateService::fetchReleases(bool userInitiated)
{
    if (m_versionListReply
        || m_versionListState
            == VersionListState::Loading) {
        return;
    }
    if (!m_releasesUrl.isValid()) {
        m_versionListState = VersionListState::Error;
        emit versionListError(tr("版本列表地址无效。"));
        return;
    }

    m_versionListUserInitiated = userInitiated;
    m_versionListState = VersionListState::Loading;
    emit versionListLoading(userInitiated);
    QNetworkRequest request = makeRequest(m_releasesUrl);
    request.setAttribute(
        QNetworkRequest::CacheLoadControlAttribute,
        QNetworkRequest::AlwaysNetwork);
    m_versionListReply = m_network->get(request);
    m_versionListTimer->start(kCheckTimeoutMs);
    connect(m_versionListReply, &QNetworkReply::finished,
            this, [this, reply = m_versionListReply] {
                if (reply) {
                    finishVersionListRequest(reply);
                }
            });
}

bool UpdateService::selectRelease(
    const QString& version, bool userInitiated)
{
    if (m_state == State::Downloading
        || m_state == State::Installing) {
        return false;
    }
    bool ok = false;
    const QString normalized =
        normalizedVersion(version, &ok);
    if (!ok) {
        return false;
    }
    ReleaseInfo selected;
    for (const ReleaseInfo& release : m_releases) {
        if (release.version == normalized) {
            selected = release;
            break;
        }
    }
    if (selected.version.isEmpty()
        && m_release.version == normalized) {
        selected = m_release;
    }
    if (selected.version.isEmpty()
        || selected.downloadUrl.isEmpty()) {
        return false;
    }

    m_release = selected;
    m_archivePath.clear();
    clearPreparedUpdate();
    m_userInitiated = userInitiated;
    setState(State::UpdateAvailable);
    return true;
}

void UpdateService::checkForUpdates(
    bool force, bool userInitiated)
{
    if (m_activeReply
        || m_state == State::Checking
        || m_state == State::Downloading
        || m_state == State::ReadyToInstall
        || m_state == State::Installing) {
        return;
    }

    if (!force
        && m_apiUrl.host().compare(
               QStringLiteral("api.github.com"),
               Qt::CaseInsensitive) == 0) {
        const QDateTime lastCheck = QSettings().value(
            QString::fromLatin1(kLastCheckKey)).toDateTime();
        if (lastCheck.isValid()
            && lastCheck.secsTo(QDateTime::currentDateTimeUtc())
                < kCheckCacheSeconds) {
            return;
        }
    }

    if (!m_apiUrl.isValid()) {
        setState(State::Error);
        emit errorOccurred(
            tr("更新检查地址无效。"), userInitiated);
        return;
    }

    m_requestKind = RequestKind::Check;
    m_userInitiated = userInitiated;
    m_timedOut = false;
    m_cancelRequested = false;
    setState(State::Checking);
    emit checkStarted(userInitiated);

    QNetworkRequest request = makeRequest(m_apiUrl);
    request.setAttribute(
        QNetworkRequest::CacheLoadControlAttribute,
        QNetworkRequest::AlwaysNetwork);
    m_activeReply = m_network->get(request);
    startRequestTimer(kCheckTimeoutMs);
    connect(m_activeReply, &QNetworkReply::finished, this,
            [this, reply = m_activeReply] {
                if (reply) {
                    finishCheckRequest(reply);
                }
            });
}

void UpdateService::downloadUpdate(bool userInitiated)
{
    if (m_state != State::UpdateAvailable
        || m_release.downloadUrl.isEmpty()) {
        return;
    }

    m_userInitiated = userInitiated;
    const QString safeName =
        QFileInfo(m_release.assetName).fileName();
    if (safeName.isEmpty()) {
        setState(State::Error);
        emit errorOccurred(
            tr("更新包文件名无效。"), userInitiated);
        return;
    }

    const QString versionDirectory =
        QDir(m_downloadDirectory)
            .filePath(m_release.version);
    if (!QDir().mkpath(versionDirectory)) {
        setState(State::Error);
        emit errorOccurred(
            tr("无法创建更新缓存目录：%1")
                .arg(versionDirectory),
            userInitiated);
        return;
    }

    const QStorageInfo storage(versionDirectory);
    if (storage.isValid()
        && m_release.assetSize > 0
        && storage.bytesAvailable()
            < m_release.assetSize + kReservedDiskBytes) {
        setState(State::Error);
        emit errorOccurred(
            tr("磁盘空间不足，更新包需要 %1。")
                .arg(QLocale().formattedDataSize(
                    m_release.assetSize,
                    1,
                    QLocale::DataSizeTraditionalFormat)),
            userInitiated);
        return;
    }

    const QString archivePath =
        QDir(versionDirectory).filePath(safeName);
    QString verifyError;
    if (verifyArchive(
            archivePath,
            m_release.assetSize,
            m_release.sha256,
            &verifyError)) {
        m_archivePath = archivePath;
        persistPreparedUpdate();
        setState(State::ReadyToInstall);
        emit downloadReady(m_release.version, userInitiated);
        return;
    }
    if (QFileInfo::exists(archivePath)) {
        QFile::remove(archivePath);
    }

    m_requestKind = RequestKind::Download;
    m_timedOut = false;
    m_cancelRequested = false;
    m_receivedBytes = 0;
    m_archivePath.clear();
    m_partialPath = archivePath;
    m_downloadFile = new QSaveFile(archivePath, this);
    if (!m_downloadFile->open(QIODevice::WriteOnly)) {
        const QString message = tr("无法写入更新包：%1")
            .arg(m_downloadFile->errorString());
        cleanupDownloadObjects(false);
        setState(State::Error);
        emit errorOccurred(message, userInitiated);
        return;
    }
    m_downloadHash =
        new QCryptographicHash(QCryptographicHash::Sha256);

    setState(State::Downloading);
    emit downloadStarted(
        m_release.version, m_release.assetSize);

    QNetworkRequest request =
        makeRequest(QUrl(m_release.downloadUrl));
    request.setRawHeader(
        QByteArrayLiteral("Accept"),
        QByteArrayLiteral("application/octet-stream"));
    m_activeReply = m_network->get(request);
    startRequestTimer(kDownloadTimeoutMs);
    connect(m_activeReply, &QNetworkReply::readyRead,
            this, &UpdateService::handleDownloadData);
    connect(m_activeReply, &QNetworkReply::finished, this,
            [this, reply = m_activeReply] {
                if (reply) {
                    finishDownloadRequest(reply);
                }
            });
}

void UpdateService::cancelDownload()
{
    if (m_requestKind != RequestKind::Download
        || !m_activeReply) {
        return;
    }
    m_cancelRequested = true;
    m_activeReply->abort();
}

bool UpdateService::prepareUpdaterRuntime(
    const QString& updaterPath,
    const QString& runtimeDirectory,
    QString* error)
{
    const auto fail = [error](const QString& message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (updaterPath.trimmed().isEmpty()
        || !QFileInfo(updaterPath).isFile()) {
        return fail(tr("找不到更新器：%1").arg(updaterPath));
    }
    if (!QDir().mkpath(runtimeDirectory)) {
        return fail(tr("无法创建更新器运行目录。"));
    }
    const QDir runtime(runtimeDirectory);
    const QString helperPath = runtime.filePath(
        QStringLiteral("nebula_updater.exe"));
    if (!QFile::copy(
            QFileInfo(updaterPath).absoluteFilePath(),
            helperPath)) {
        return fail(tr("无法准备独立更新器。"));
    }

#ifdef Q_OS_WIN
    const QString coreLibraryPath = loadedQtCoreLibraryPath();
    if (coreLibraryPath.isEmpty()
        || !QFileInfo(coreLibraryPath).isFile()) {
        return fail(tr("无法定位独立更新器所需的 Qt 运行库。"));
    }
    const QString coreTarget =
        runtime.filePath(QFileInfo(coreLibraryPath).fileName());
    if (!QFile::copy(coreLibraryPath, coreTarget)) {
        return fail(tr("无法准备独立更新器的 Qt 运行库。"));
    }
#endif
    return true;
}

bool UpdateService::launchUpdater(QString* error)
{
    const auto fail = [error](const QString& message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    if (m_state != State::ReadyToInstall
        || !QFileInfo::exists(m_archivePath)) {
        return fail(tr("更新包尚未准备完成。"));
    }

    QString writableError;
    if (!installDirectoryWritable(&writableError)) {
        return fail(writableError);
    }

    QString updaterPath =
        qEnvironmentVariable("NEBULA_UPDATER_PATH");
    if (updaterPath.trimmed().isEmpty()) {
        updaterPath = QDir(QCoreApplication::applicationDirPath())
                          .filePath(QStringLiteral(
                              "nebula_updater.exe"));
    }
    if (!QFileInfo::exists(updaterPath)) {
        return fail(tr("找不到更新器：%1").arg(updaterPath));
    }

    const QFileInfo archiveInfo(m_archivePath);
    if (archiveInfo.size() != m_release.assetSize) {
        return fail(tr("更新包大小发生变化，请重新下载。"));
    }

    const QString runtimeRoot =
        QDir(m_downloadDirectory)
            .filePath(QStringLiteral("runtime"));
    const QString runtimeDirectory =
        QDir(runtimeRoot).filePath(
            m_release.version + QLatin1Char('-')
            + QUuid::createUuid().toString(
                QUuid::WithoutBraces));
    if (!prepareUpdaterRuntime(
            updaterPath, runtimeDirectory, error)) {
        return false;
    }
    const QString helperPath =
        QDir(runtimeDirectory).filePath(
            QStringLiteral("nebula_updater.exe"));

    const QString backupDirectory =
        QDir(m_downloadDirectory)
            .filePath(QStringLiteral("backups/")
                      + m_release.version + QLatin1Char('-')
                      + QDateTime::currentDateTimeUtc()
                            .toString(QStringLiteral(
                                "yyyyMMdd-HHmmss")));
    QStringList arguments = {
        QStringLiteral("--wait-pid"),
        QString::number(QCoreApplication::applicationPid()),
        QStringLiteral("--archive"),
        QFileInfo(m_archivePath).absoluteFilePath(),
        QStringLiteral("--install-dir"),
        QDir(QCoreApplication::applicationDirPath())
            .absolutePath(),
        QStringLiteral("--restart-exe"),
        QFileInfo(QCoreApplication::applicationFilePath())
            .absoluteFilePath(),
        QStringLiteral("--expected-version"),
        m_release.version,
        QStringLiteral("--sha256"),
        m_release.sha256,
        QStringLiteral("--backup-dir"),
        QDir(backupDirectory).absolutePath()
    };
    const QStringList restartArguments =
        QCoreApplication::arguments().mid(1);
    for (const QString& argument : restartArguments) {
        arguments.append(QStringLiteral("--restart-arg"));
        arguments.append(argument);
    }

    qint64 updaterPid = 0;
    if (!QProcess::startDetached(
            helperPath, arguments, runtimeDirectory,
            &updaterPid)) {
        return fail(tr("无法启动独立更新器。"));
    }

    setState(State::Installing);
    emit installerLaunched();
    return true;
}

bool UpdateService::installDirectoryWritable(
    QString* error) const
{
    const QString directory =
        QCoreApplication::applicationDirPath();
    QTemporaryFile probe(
        QDir(directory).filePath(
            QStringLiteral(".nebula-write-test-XXXXXX")));
    if (!probe.open()) {
        if (error) {
            *error = tr("安装目录不可写：%1\n请将程序移动到可写目录，或以管理员权限运行。")
                         .arg(directory);
        }
        return false;
    }
    probe.close();
    return true;
}

UpdateService::ReleaseInfo UpdateService::parseRelease(
    const QByteArray& json,
    const QString& currentVersion,
    QString* error)
{
    ReleaseInfo result;
    const QJsonDocument document =
        QJsonDocument::fromJson(json);
    if (!document.isObject()) {
        if (error) {
            *error = tr("更新服务返回了无效的 JSON。");
        }
        return result;
    }

    const QJsonObject release = document.object();
    if (release.value(QStringLiteral("draft")).toBool()
        || release.value(QStringLiteral("prerelease")).toBool()) {
        if (error) {
            *error = tr("最新发布仍是草稿或预发布版本。");
        }
        return result;
    }

    bool versionOk = false;
    result.tagName =
        release.value(QStringLiteral("tag_name")).toString();
    result.version =
        normalizedVersion(result.tagName, &versionOk);
    if (!versionOk) {
        if (error) {
            *error = tr("发布版本号格式无效：%1")
                         .arg(result.tagName);
        }
        return result;
    }

    const QVersionNumber latest =
        QVersionNumber::fromString(result.version);
    const QVersionNumber current =
        QVersionNumber::fromString(
            normalizedVersion(currentVersion));
    result.available =
        current.isNull()
        || QVersionNumber::compare(current, latest) < 0;
    result.releaseUrl =
        release.value(QStringLiteral("html_url")).toString();
    result.publishedAt =
        release.value(QStringLiteral("published_at")).toString();

    const QJsonArray assets =
        release.value(QStringLiteral("assets")).toArray();
    const QString expectedAsset =
        QStringLiteral("Nebula-%1-Windows-x64.zip")
            .arg(result.version);
    QJsonObject selectedAsset;
    for (const QJsonValue& value : assets) {
        const QJsonObject asset = value.toObject();
        const QString name =
            asset.value(QStringLiteral("name")).toString();
        if (name.compare(
                expectedAsset, Qt::CaseInsensitive) == 0) {
            selectedAsset = asset;
            break;
        }
    }
    if (selectedAsset.isEmpty()) {
        for (const QJsonValue& value : assets) {
            const QJsonObject asset = value.toObject();
            const QString name =
                asset.value(QStringLiteral("name")).toString();
            const QString lower = name.toLower();
            if (lower.startsWith(QStringLiteral("nebula-"))
                && lower.endsWith(
                    QStringLiteral("-windows-x64.zip"))
                && !lower.contains(QStringLiteral("sdk"))) {
                selectedAsset = asset;
                break;
            }
        }
    }
    if (selectedAsset.isEmpty()) {
        if (error) {
            *error = tr("发布中缺少 Windows x64 更新包。");
        }
        return result;
    }

    result.assetName =
        selectedAsset.value(QStringLiteral("name")).toString();
    result.downloadUrl =
        selectedAsset.value(
            QStringLiteral("browser_download_url")).toString();
    result.assetSize =
        selectedAsset.value(QStringLiteral("size"))
            .toVariant().toLongLong();

    QString digest =
        selectedAsset.value(QStringLiteral("digest")).toString();
    if (digest.startsWith(
            QStringLiteral("sha256:"),
            Qt::CaseInsensitive)) {
        digest = digest.mid(7);
    }
    static const QRegularExpression shaPattern(
        QStringLiteral("^[0-9a-fA-F]{64}$"));
    if (!shaPattern.match(digest).hasMatch()) {
        if (error) {
            *error = tr("发布包缺少有效的 SHA-256 校验值。");
        }
        return result;
    }
    result.sha256 = digest.toLower();

    if (result.downloadUrl.trimmed().isEmpty()
        || result.assetSize <= 0) {
        if (error) {
            *error = tr("发布包的下载信息不完整。");
        }
        return result;
    }
    return result;
}

int UpdateService::compareVersions(
    const QString& first, const QString& second)
{
    const QVersionNumber firstVersion =
        QVersionNumber::fromString(
            normalizedVersion(first));
    const QVersionNumber secondVersion =
        QVersionNumber::fromString(
            normalizedVersion(second));
    return QVersionNumber::compare(
        firstVersion, secondVersion);
}

void UpdateService::setState(State state)
{
    if (m_state == state) {
        return;
    }
    m_state = state;
    emit stateChanged(state);
}

void UpdateService::startRequestTimer(int timeoutMs)
{
    m_timeoutTimer->start(timeoutMs);
}

void UpdateService::finishCheckRequest(
    QNetworkReply* reply)
{
    if (reply != m_activeReply) {
        reply->deleteLater();
        return;
    }
    m_timeoutTimer->stop();
    const QNetworkReply::NetworkError networkError =
        reply->error();
    const int status =
        reply->attribute(
            QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray payload = reply->readAll();
    const QString networkMessage = reply->errorString();
    const bool userInitiated = m_userInitiated;
    m_activeReply = nullptr;
    m_requestKind = RequestKind::None;
    reply->deleteLater();

    if (networkError != QNetworkReply::NoError
        || (status >= 400 && status != 0)) {
        setState(State::Error);
        const QString message =
            m_timedOut
            ? tr("检查更新超时，请稍后重试。")
            : tr("无法检查更新：%1")
                  .arg(networkMessage);
        emit errorOccurred(message, userInitiated);
        return;
    }
    if (payload.size() > 2 * 1024 * 1024) {
        setState(State::Error);
        emit errorOccurred(
            tr("更新服务响应过大。"), userInitiated);
        return;
    }

    QString parseError;
    ReleaseInfo release = parseRelease(
        payload, m_currentVersion, &parseError);
    if (!parseError.isEmpty()) {
        setState(State::Error);
        emit errorOccurred(parseError, userInitiated);
        return;
    }

    m_release = release;
    QSettings().setValue(
        QString::fromLatin1(kLastCheckKey),
        QDateTime::currentDateTimeUtc());
    if (!release.available) {
        setState(State::UpToDate);
        emit upToDate(
            m_currentVersion, release.version,
            userInitiated);
        return;
    }

    setState(State::UpdateAvailable);
    emit updateAvailable(
        release.version, release.assetSize,
        release.releaseUrl, userInitiated);
}

void UpdateService::finishVersionListRequest(
    QNetworkReply* reply)
{
    if (reply != m_versionListReply) {
        reply->deleteLater();
        return;
    }
    m_versionListTimer->stop();
    const QNetworkReply::NetworkError networkError =
        reply->error();
    const int status =
        reply->attribute(
            QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray payload = reply->readAll();
    const QString networkMessage = reply->errorString();
    m_versionListReply = nullptr;
    reply->deleteLater();

    if (networkError != QNetworkReply::NoError
        || (status >= 400 && status != 0)) {
        m_versionListState = VersionListState::Error;
        emit versionListError(
            networkError == QNetworkReply::OperationCanceledError
            ? tr("获取版本列表超时，请稍后重试。")
            : tr("无法获取版本列表：%1").arg(networkMessage));
        return;
    }
    if (payload.size() > 5 * 1024 * 1024) {
        m_versionListState = VersionListState::Error;
        emit versionListError(tr("版本列表响应过大。"));
        return;
    }
    const QJsonDocument document =
        QJsonDocument::fromJson(payload);
    if (!document.isArray()) {
        m_versionListState = VersionListState::Error;
        emit versionListError(tr("版本列表 JSON 无效。"));
        return;
    }

    QVector<ReleaseInfo> releases;
    for (const QJsonValue& value :
         document.array()) {
        if (!value.isObject()) {
            continue;
        }
        QString parseError;
        const ReleaseInfo release = parseRelease(
            QJsonDocument(value.toObject()).toJson(
                QJsonDocument::Compact),
            m_currentVersion, &parseError);
        if (parseError.isEmpty()
            && !release.version.isEmpty()) {
            releases.append(release);
        }
    }
    std::sort(
        releases.begin(), releases.end(),
        [](const ReleaseInfo& left,
           const ReleaseInfo& right) {
            return compareVersions(
                       left.version, right.version) > 0;
        });
    QSet<QString> versions;
    m_releases.clear();
    for (const ReleaseInfo& release : releases) {
        if (!versions.contains(release.version)) {
            versions.insert(release.version);
            m_releases.append(release);
        }
    }
    if (m_releases.isEmpty()) {
        m_versionListState = VersionListState::Error;
        emit versionListError(
            tr("没有找到可安装的 Windows x64 正式版本。"));
        return;
    }

    m_versionListState = VersionListState::Ready;
    emit versionListReady(m_releases.size());
}

void UpdateService::finishDownloadRequest(
    QNetworkReply* reply)
{
    if (reply != m_activeReply) {
        reply->deleteLater();
        return;
    }
    m_timeoutTimer->stop();
    handleDownloadData();
    const QNetworkReply::NetworkError networkError =
        reply->error();
    const int status =
        reply->attribute(
            QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool cancelled = m_cancelRequested;
    const bool timedOut = m_timedOut;
    const QString networkMessage = reply->errorString();
    m_activeReply = nullptr;
    m_requestKind = RequestKind::None;
    reply->deleteLater();

    if (cancelled) {
        cleanupDownloadObjects(true);
        setState(State::UpdateAvailable);
        emit downloadCancelled();
        return;
    }
    if (networkError != QNetworkReply::NoError
        || (status >= 400 && status != 0)) {
        failDownload(
            timedOut
            ? tr("更新包下载超时，请重试。")
            : tr("更新包下载失败：%1")
                  .arg(networkMessage));
        return;
    }
    if (!m_downloadFile || !m_downloadHash) {
        failDownload(tr("更新下载状态无效。"));
        return;
    }
    if (m_receivedBytes != m_release.assetSize) {
        failDownload(
            tr("更新包大小不匹配：应为 %1 字节，实际为 %2 字节。")
                .arg(m_release.assetSize)
                .arg(m_receivedBytes));
        return;
    }

    const QString actualHash =
        QString::fromLatin1(
            m_downloadHash->result().toHex());
    if (actualHash.compare(
            m_release.sha256,
            Qt::CaseInsensitive) != 0) {
        failDownload(
            tr("更新包 SHA-256 校验失败，文件可能不完整。"));
        return;
    }
    if (!m_downloadFile->commit()) {
        failDownload(
            tr("无法完成更新包写入：%1")
                .arg(m_downloadFile->errorString()));
        return;
    }

    const QString finalPath = m_partialPath;
    delete m_downloadFile;
    m_downloadFile = nullptr;
    delete m_downloadHash;
    m_downloadHash = nullptr;
    m_archivePath = finalPath;
    m_partialPath.clear();
    persistPreparedUpdate();
    setState(State::ReadyToInstall);
    emit downloadReady(
        m_release.version, m_userInitiated);
}

void UpdateService::handleDownloadData()
{
    if (m_requestKind != RequestKind::Download
        || !m_activeReply
        || !m_downloadFile
        || !m_downloadHash) {
        return;
    }
    const QByteArray data = m_activeReply->readAll();
    if (data.isEmpty()) {
        return;
    }
    if (!writeAll(m_downloadFile, data)) {
        m_activeReply->abort();
        return;
    }
    m_downloadHash->addData(data);
    m_receivedBytes += data.size();
    m_timeoutTimer->start(kDownloadTimeoutMs);
    emit downloadProgress(
        m_receivedBytes, m_release.assetSize);
}

void UpdateService::failDownload(const QString& message)
{
    const bool userInitiated = m_userInitiated;
    cleanupDownloadObjects(true);
    setState(State::Error);
    emit errorOccurred(message, userInitiated);
}

void UpdateService::cleanupDownloadObjects(bool cancelWriting)
{
    if (m_downloadFile) {
        if (cancelWriting) {
            m_downloadFile->cancelWriting();
        }
        delete m_downloadFile;
        m_downloadFile = nullptr;
    }
    delete m_downloadHash;
    m_downloadHash = nullptr;
    if (cancelWriting && !m_partialPath.isEmpty()) {
        QFile::remove(m_partialPath);
    }
    m_partialPath.clear();
    m_receivedBytes = 0;
}

QString UpdateService::preparedUpdatePath() const
{
    return QDir(m_downloadDirectory).filePath(
        QString::fromLatin1(kPreparedUpdateFileName));
}

void UpdateService::clearPreparedUpdate() const
{
    const QString path = preparedUpdatePath();
    if (QFileInfo::exists(path)) {
        QFile::remove(path);
    }
}

void UpdateService::persistPreparedUpdate()
{
    if (m_archivePath.isEmpty()
        || m_release.version.isEmpty()
        || m_release.assetName.isEmpty()
        || m_release.sha256.size() != 64
        || m_release.assetSize <= 0
        || m_currentVersion.isEmpty()
        || compareVersions(
               m_currentVersion, m_release.version) == 0) {
        // Reinstalling the current version cannot be distinguished from a
        // completed reinstall by version number alone. Keep it session-only.
        clearPreparedUpdate();
        return;
    }

    QJsonObject state;
    state.insert(QStringLiteral("schema"), 1);
    state.insert(
        QStringLiteral("sourceVersion"), m_currentVersion);
    state.insert(
        QStringLiteral("targetVersion"), m_release.version);
    state.insert(
        QStringLiteral("assetName"), m_release.assetName);
    state.insert(
        QStringLiteral("assetSize"), m_release.assetSize);
    state.insert(
        QStringLiteral("sha256"), m_release.sha256);

    const QString path = preparedUpdatePath();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning("Nebula Markdown Editor: cannot persist prepared update: %s",
                 qPrintable(file.errorString()));
        return;
    }
    const QByteArray payload =
        QJsonDocument(state).toJson(QJsonDocument::Compact);
    if (file.write(payload) != payload.size()
        || !file.commit()) {
        qWarning("Nebula Markdown Editor: cannot commit prepared update state.");
    }
}

void UpdateService::restorePreparedUpdate()
{
    if (m_state != State::Idle || m_activeReply) {
        return;
    }
    const QString path = preparedUpdatePath();
    QFile file(path);
    if (!file.exists()) {
        return;
    }
    if (m_currentVersion.isEmpty() || file.size() > 64 * 1024
        || !file.open(QIODevice::ReadOnly)) {
        clearPreparedUpdate();
        return;
    }
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!document.isObject()) {
        clearPreparedUpdate();
        return;
    }
    const QJsonObject state = document.object();
    bool targetOk = false;
    bool sourceOk = false;
    const QString targetVersion = normalizedVersion(
        state.value(
            QStringLiteral("targetVersion")).toString(),
        &targetOk);
    const QString sourceVersion = normalizedVersion(
        state.value(
            QStringLiteral("sourceVersion")).toString(),
        &sourceOk);
    const QString assetName =
        state.value(QStringLiteral("assetName")).toString();
    const QString sha256 = state.value(
        QStringLiteral("sha256")).toString().toLower();
    const qint64 assetSize = state.value(
        QStringLiteral("assetSize")).toVariant().toLongLong();
    const bool safeAssetName =
        !assetName.isEmpty()
        && QFileInfo(assetName).fileName() == assetName
        && assetName != QStringLiteral(".")
        && assetName != QStringLiteral("..");
    if (state.value(QStringLiteral("schema")).toInt() != 1
        || !targetOk || !sourceOk
        || !safeAssetName
        || sha256.size() != 64
        || assetSize <= 0) {
        clearPreparedUpdate();
        return;
    }

    if (m_currentVersion == targetVersion
        || m_currentVersion != sourceVersion) {
        // The version change completed, or another version was installed.
        clearPreparedUpdate();
        return;
    }

    const QString archivePath =
        QDir(m_downloadDirectory)
            .filePath(targetVersion + QLatin1Char('/') + assetName);
    if (!verifyArchive(
            archivePath, assetSize, sha256)) {
        clearPreparedUpdate();
        return;
    }

    m_release = ReleaseInfo();
    m_release.version = targetVersion;
    m_release.tagName = QStringLiteral("v") + targetVersion;
    m_release.assetName = assetName;
    m_release.sha256 = sha256;
    m_release.assetSize = assetSize;
    m_archivePath = archivePath;
    m_userInitiated = false;
    setState(State::ReadyToInstall);
}

bool UpdateService::verifyArchive(
    const QString& path,
    qint64 expectedSize,
    const QString& expectedSha256,
    QString* error) const
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    if (expectedSize > 0 && file.size() != expectedSize) {
        if (error) {
            *error = tr("更新包大小不匹配。");
        }
        return false;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file)) {
        if (error) {
            *error = tr("无法读取更新包。");
        }
        return false;
    }
    const QString actual =
        QString::fromLatin1(hash.result().toHex());
    if (actual.compare(
            expectedSha256, Qt::CaseInsensitive) != 0) {
        if (error) {
            *error = tr("更新包 SHA-256 校验失败。");
        }
        return false;
    }
    return true;
}

QString UpdateService::normalizedVersion(
    const QString& value, bool* ok)
{
    QString normalized = value.trimmed();
    if (normalized.startsWith(
            QLatin1Char('v'), Qt::CaseInsensitive)) {
        normalized.remove(0, 1);
    }
    int suffixIndex = -1;
    const QVersionNumber version =
        QVersionNumber::fromString(
            normalized, &suffixIndex);
    const bool valid =
        !version.isNull()
        && suffixIndex == normalized.size();
    if (ok) {
        *ok = valid;
    }
    return valid ? version.toString() : normalized;
}
