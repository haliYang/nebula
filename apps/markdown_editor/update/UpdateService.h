#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QVector>

class QNetworkAccessManager;
class QNetworkReply;
class QCryptographicHash;
class QSaveFile;
class QTimer;

class UpdateService final : public QObject
{
    Q_OBJECT

public:
    enum class State {
        Idle,
        Checking,
        UpToDate,
        UpdateAvailable,
        Downloading,
        ReadyToInstall,
        Installing,
        Error
    };
    Q_ENUM(State)

    enum class VersionListState {
        Idle,
        Loading,
        Ready,
        Error
    };
    Q_ENUM(VersionListState)

    struct ReleaseInfo {
        bool available = false;
        QString version;
        QString tagName;
        QString releaseUrl;
        QString assetName;
        QString downloadUrl;
        QString sha256;
        qint64 assetSize = 0;
        QString publishedAt;
    };

    explicit UpdateService(QObject* parent = nullptr);
    ~UpdateService() override;

    State state() const;
    QString currentVersion() const;
    QString latestVersion() const;
    QString releaseUrl() const;
    QString archivePath() const;
    qint64 assetSize() const;
    QString targetVersion() const;
    bool targetIsDowngrade() const;
    bool targetIsReinstall() const;
    VersionListState versionListState() const;
    QVector<ReleaseInfo> releases() const;

    void setCurrentVersion(const QString& version);
    void setApiUrl(const QUrl& url);
    void setReleasesUrl(const QUrl& url);
    void setDownloadDirectory(const QString& directory);
    void checkForUpdates(bool force = false, bool userInitiated = false);
    void fetchReleases(bool userInitiated = true);
    bool selectRelease(
        const QString& version, bool userInitiated = true);
    void downloadUpdate(bool userInitiated = true);
    void cancelDownload();
    bool launchUpdater(QString* error = nullptr);
    bool installDirectoryWritable(QString* error = nullptr) const;

    static bool prepareUpdaterRuntime(
        const QString& updaterPath,
        const QString& runtimeDirectory,
        QString* error = nullptr);
    static ReleaseInfo parseRelease(
        const QByteArray& json,
        const QString& currentVersion,
        QString* error = nullptr);
    static int compareVersions(
        const QString& first, const QString& second);

signals:
    void stateChanged(UpdateService::State state);
    void checkStarted(bool userInitiated);
    void upToDate(
        const QString& currentVersion,
        const QString& latestVersion,
        bool userInitiated);
    void updateAvailable(
        const QString& version,
        qint64 assetSize,
        const QString& releaseUrl,
        bool userInitiated);
    void downloadStarted(const QString& version, qint64 totalBytes);
    void downloadProgress(qint64 receivedBytes, qint64 totalBytes);
    void downloadReady(const QString& version, bool userInitiated);
    void downloadCancelled();
    void installerLaunched();
    void versionListLoading(bool userInitiated);
    void versionListReady(int releaseCount);
    void versionListError(const QString& message);
    void errorOccurred(
        const QString& message, bool userInitiated);

private:
    enum class RequestKind {
        None,
        Check,
        Download
    };

    void setState(State state);
    void startRequestTimer(int timeoutMs);
    void finishCheckRequest(QNetworkReply* reply);
    void finishDownloadRequest(QNetworkReply* reply);
    void finishVersionListRequest(QNetworkReply* reply);
    void handleDownloadData();
    void failDownload(const QString& message);
    void cleanupDownloadObjects(bool cancelWriting);
    void persistPreparedUpdate();
    void restorePreparedUpdate();
    void clearPreparedUpdate() const;
    QString preparedUpdatePath() const;
    bool verifyArchive(
        const QString& path,
        qint64 expectedSize,
        const QString& expectedSha256,
        QString* error = nullptr) const;
    static QString normalizedVersion(
        const QString& value, bool* ok = nullptr);

    QNetworkAccessManager* m_network = nullptr;
    QPointer<QNetworkReply> m_activeReply;
    QPointer<QNetworkReply> m_versionListReply;
    QTimer* m_timeoutTimer = nullptr;
    QTimer* m_versionListTimer = nullptr;
    QSaveFile* m_downloadFile = nullptr;
    QCryptographicHash* m_downloadHash = nullptr;
    RequestKind m_requestKind = RequestKind::None;
    State m_state = State::Idle;
    ReleaseInfo m_release;
    QVector<ReleaseInfo> m_releases;
    QUrl m_apiUrl;
    QUrl m_releasesUrl;
    QString m_currentVersion;
    QString m_downloadDirectory;
    QString m_archivePath;
    QString m_partialPath;
    qint64 m_receivedBytes = 0;
    bool m_userInitiated = false;
    bool m_timedOut = false;
    bool m_cancelRequested = false;
    VersionListState m_versionListState =
        VersionListState::Idle;
    bool m_versionListUserInitiated = false;
};
