#include <QtTest>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "update/UpdateService.h"

class UpdateServiceTest final : public QObject
{
    Q_OBJECT

private slots:
    void comparesVersions();
    void parsesReleaseForCurrentPlatform();
    void rejectsReleaseWithoutSha256();
    void listsAndSelectsRollbackRelease();
    void downloadsAndVerifiesUpdate();
    void rejectsCorruptedDownload();
    void restoresPreparedUpdate();
    void stagesSelfContainedUpdaterRuntime();

private:
    static QByteArray releaseJson(
        const QByteArray& payload,
        const QString& assetUrl,
        const QString& digest);
};

QByteArray UpdateServiceTest::releaseJson(
    const QByteArray& payload,
    const QString& assetUrl,
    const QString& digest)
{
    QJsonObject windowsAsset;
    windowsAsset.insert(
        QStringLiteral("name"),
        QStringLiteral("Nebula-9.9.9-Windows-x64.zip"));
    windowsAsset.insert(
        QStringLiteral("browser_download_url"), assetUrl);
    windowsAsset.insert(
        QStringLiteral("size"), payload.size());
    windowsAsset.insert(QStringLiteral("digest"), digest);

    QJsonObject sdkAsset;
    sdkAsset.insert(
        QStringLiteral("name"),
        QStringLiteral("Nebula-SDK-9.9.9-Windows-x64.zip"));
    sdkAsset.insert(
        QStringLiteral("browser_download_url"),
        QStringLiteral("https://example.invalid/sdk.zip"));
    sdkAsset.insert(QStringLiteral("size"), 10);
    sdkAsset.insert(
        QStringLiteral("digest"),
        QStringLiteral("sha256:")
            + QString(64, QLatin1Char('0')));

    QJsonObject release;
    release.insert(
        QStringLiteral("tag_name"), QStringLiteral("v9.9.9"));
    release.insert(QStringLiteral("draft"), false);
    release.insert(QStringLiteral("prerelease"), false);
    release.insert(
        QStringLiteral("html_url"),
        QStringLiteral("https://github.com/haliYang/nebula/releases/tag/v9.9.9"));
    release.insert(
        QStringLiteral("assets"),
        QJsonArray{sdkAsset, windowsAsset});
    return QJsonDocument(release).toJson(
        QJsonDocument::Compact);
}

void UpdateServiceTest::comparesVersions()
{
    QVERIFY(UpdateService::compareVersions(
                QStringLiteral("1.5.0"),
                QStringLiteral("v1.6.0")) < 0);
    QCOMPARE(UpdateService::compareVersions(
                 QStringLiteral("1.10.0"),
                 QStringLiteral("1.9.9")),
             1);
    QCOMPARE(UpdateService::compareVersions(
                 QStringLiteral("v1.5.0"),
                 QStringLiteral("1.5.0")),
             0);
}

void UpdateServiceTest::parsesReleaseForCurrentPlatform()
{
    const QByteArray payload("test update payload");
    const QString digest =
        QStringLiteral("sha256:")
        + QString::fromLatin1(
            QCryptographicHash::hash(
                payload, QCryptographicHash::Sha256).toHex());
    QString error;
    const UpdateService::ReleaseInfo info =
        UpdateService::parseRelease(
            releaseJson(
                payload,
                QStringLiteral("https://example.invalid/update.zip"),
                digest),
            QStringLiteral("1.5.0"),
            &error);

    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(info.available);
    QCOMPARE(info.version, QStringLiteral("9.9.9"));
    QCOMPARE(
        info.assetName,
        QStringLiteral("Nebula-9.9.9-Windows-x64.zip"));
    QCOMPARE(info.assetSize, static_cast<qint64>(payload.size()));
    QCOMPARE(info.sha256, digest.mid(7));
}

void UpdateServiceTest::rejectsReleaseWithoutSha256()
{
    const QByteArray payload("test update payload");
    QString error;
    const UpdateService::ReleaseInfo info =
        UpdateService::parseRelease(
            releaseJson(
                payload,
                QStringLiteral("https://example.invalid/update.zip"),
                QString()),
            QStringLiteral("1.5.0"),
            &error);

    QVERIFY(!error.isEmpty());
    QVERIFY(!info.available || info.sha256.isEmpty());
}

void UpdateServiceTest::listsAndSelectsRollbackRelease()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray payload("test update payload");
    const QString digest =
        QStringLiteral("sha256:")
        + QString::fromLatin1(
            QCryptographicHash::hash(
                payload, QCryptographicHash::Sha256).toHex());
    const QString assetUrl =
        QUrl::fromLocalFile(
            directory.filePath(
                QStringLiteral("update.zip"))).toString();
    const QJsonObject newer = QJsonDocument::fromJson(
        releaseJson(payload, assetUrl, digest)).object();
    QJsonObject older = newer;
    older.insert(
        QStringLiteral("tag_name"), QStringLiteral("v1.4.0"));
    QJsonArray olderAssets =
        older.value(QStringLiteral("assets")).toArray();
    QJsonObject olderAsset = olderAssets.at(1).toObject();
    olderAsset.insert(
        QStringLiteral("name"),
        QStringLiteral("Nebula-1.4.0-Windows-x64.zip"));
    olderAssets.replace(1, olderAsset);
    older.insert(QStringLiteral("assets"), olderAssets);
    const QJsonArray releases{older, newer};
    const QByteArray json =
        QJsonDocument(releases).toJson(
            QJsonDocument::Compact);
    const QString releasesPath =
        directory.filePath(QStringLiteral("releases.json"));
    QFile releasesFile(releasesPath);
    QVERIFY(releasesFile.open(QIODevice::WriteOnly));
    QCOMPARE(releasesFile.write(json), json.size());
    releasesFile.close();

    UpdateService service;
    service.setCurrentVersion(QStringLiteral("1.5.0"));
    service.setReleasesUrl(
        QUrl::fromLocalFile(releasesPath));
    service.fetchReleases(true);
    QTRY_COMPARE_WITH_TIMEOUT(
        service.versionListState(),
        UpdateService::VersionListState::Ready,
        5000);
    QCOMPARE(service.releases().size(), 2);
    QCOMPARE(service.releases().at(0).version,
             QStringLiteral("9.9.9"));
    QCOMPARE(service.releases().at(1).version,
             QStringLiteral("1.4.0"));
    QVERIFY(service.selectRelease(
        QStringLiteral("1.4.0"), true));
    QCOMPARE(service.targetVersion(),
             QStringLiteral("1.4.0"));
    QVERIFY(service.targetIsDowngrade());
    QCOMPARE(
        service.state(),
        UpdateService::State::UpdateAvailable);
}

void UpdateServiceTest::downloadsAndVerifiesUpdate()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray payload("test update payload");
    const QString payloadPath =
        directory.filePath(QStringLiteral("update.zip"));
    QFile payloadFile(payloadPath);
    QVERIFY(payloadFile.open(QIODevice::WriteOnly));
    QCOMPARE(payloadFile.write(payload), payload.size());
    payloadFile.close();

    const QString digest =
        QStringLiteral("sha256:")
        + QString::fromLatin1(
            QCryptographicHash::hash(
                payload, QCryptographicHash::Sha256).toHex());
    const QByteArray json = releaseJson(
        payload,
        QUrl::fromLocalFile(payloadPath).toString(),
        digest);
    const QString apiPath =
        directory.filePath(QStringLiteral("latest.json"));
    QFile apiFile(apiPath);
    QVERIFY(apiFile.open(QIODevice::WriteOnly));
    QCOMPARE(apiFile.write(json), json.size());
    apiFile.close();

    UpdateService service;
    service.setCurrentVersion(QStringLiteral("1.5.0"));
    service.setApiUrl(QUrl::fromLocalFile(apiPath));
    service.setDownloadDirectory(
        directory.filePath(QStringLiteral("updates")));
    QSignalSpy readySpy(
        &service, &UpdateService::downloadReady);
    QSignalSpy errorSpy(
        &service, &UpdateService::errorOccurred);

    service.checkForUpdates(true, true);
    QTRY_COMPARE_WITH_TIMEOUT(
        service.state(),
        UpdateService::State::UpdateAvailable,
        5000);
    service.downloadUpdate(true);
    QTRY_COMPARE_WITH_TIMEOUT(
        service.state(),
        UpdateService::State::ReadyToInstall,
        5000);

    QCOMPARE(errorSpy.count(), 0);
    QCOMPARE(readySpy.count(), 1);
    QFile downloaded(service.archivePath());
    QVERIFY(downloaded.open(QIODevice::ReadOnly));
    QCOMPARE(downloaded.readAll(), payload);
}

void UpdateServiceTest::rejectsCorruptedDownload()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray payload("test update payload");
    const QString payloadPath =
        directory.filePath(QStringLiteral("update.zip"));
    QFile payloadFile(payloadPath);
    QVERIFY(payloadFile.open(QIODevice::WriteOnly));
    QCOMPARE(payloadFile.write(payload), payload.size());
    payloadFile.close();

    const QByteArray json = releaseJson(
        payload,
        QUrl::fromLocalFile(payloadPath).toString(),
        QStringLiteral("sha256:") + QString(64, QLatin1Char('0')));
    const QString apiPath =
        directory.filePath(QStringLiteral("latest.json"));
    QFile apiFile(apiPath);
    QVERIFY(apiFile.open(QIODevice::WriteOnly));
    QCOMPARE(apiFile.write(json), json.size());
    apiFile.close();

    UpdateService service;
    service.setCurrentVersion(QStringLiteral("1.5.0"));
    service.setApiUrl(QUrl::fromLocalFile(apiPath));
    service.setDownloadDirectory(
        directory.filePath(QStringLiteral("updates")));
    QSignalSpy errorSpy(
        &service, &UpdateService::errorOccurred);

    service.checkForUpdates(true, true);
    QTRY_COMPARE_WITH_TIMEOUT(
        service.state(),
        UpdateService::State::UpdateAvailable,
        5000);
    service.downloadUpdate(true);
    QTRY_COMPARE_WITH_TIMEOUT(
        service.state(),
        UpdateService::State::Error,
        5000);
    QVERIFY(errorSpy.count() >= 1);
    QVERIFY(!QFileInfo::exists(
        service.archivePath()));
}

void UpdateServiceTest::restoresPreparedUpdate()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray payload("persistent update payload");
    const QString payloadPath =
        directory.filePath(QStringLiteral("update.zip"));
    QFile payloadFile(payloadPath);
    QVERIFY(payloadFile.open(QIODevice::WriteOnly));
    QCOMPARE(payloadFile.write(payload), payload.size());
    payloadFile.close();

    const QString digest =
        QStringLiteral("sha256:")
        + QString::fromLatin1(
            QCryptographicHash::hash(
                payload, QCryptographicHash::Sha256).toHex());
    const QByteArray json = releaseJson(
        payload,
        QUrl::fromLocalFile(payloadPath).toString(),
        digest);
    const QString apiPath =
        directory.filePath(QStringLiteral("latest.json"));
    QFile apiFile(apiPath);
    QVERIFY(apiFile.open(QIODevice::WriteOnly));
    QCOMPARE(apiFile.write(json), json.size());
    apiFile.close();

    const QString updatesDirectory =
        directory.filePath(QStringLiteral("updates"));
    {
        UpdateService service;
        service.setCurrentVersion(QStringLiteral("1.5.0"));
        service.setApiUrl(QUrl::fromLocalFile(apiPath));
        service.setDownloadDirectory(updatesDirectory);
        QSignalSpy readySpy(
            &service, &UpdateService::downloadReady);
        service.checkForUpdates(true, true);
        QTRY_COMPARE_WITH_TIMEOUT(
            service.state(),
            UpdateService::State::UpdateAvailable,
            5000);
        service.downloadUpdate(true);
        QTRY_COMPARE_WITH_TIMEOUT(
            service.state(),
            UpdateService::State::ReadyToInstall,
            5000);
        QCOMPARE(readySpy.count(), 1);
    }
    const QString preparedPath = QDir(updatesDirectory).filePath(
        QStringLiteral("prepared-update.json"));
    QVERIFY(QFileInfo::exists(preparedPath));

    {
        UpdateService restored;
        restored.setCurrentVersion(QStringLiteral("1.5.0"));
        restored.setDownloadDirectory(updatesDirectory);
        QCOMPARE(
            restored.state(),
            UpdateService::State::ReadyToInstall);
        QCOMPARE(
            restored.targetVersion(),
            QStringLiteral("9.9.9"));
        QVERIFY(QFileInfo::exists(restored.archivePath()));
    }

    {
        UpdateService completed;
        completed.setCurrentVersion(QStringLiteral("9.9.9"));
        completed.setDownloadDirectory(updatesDirectory);
        QCOMPARE(completed.state(), UpdateService::State::Idle);
        QVERIFY(!QFileInfo::exists(preparedPath));
    }
}

void UpdateServiceTest::stagesSelfContainedUpdaterRuntime()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString runtimeDirectory =
        directory.filePath(QStringLiteral("runtime"));
    QString error;
    QVERIFY2(
        UpdateService::prepareUpdaterRuntime(
            QCoreApplication::applicationFilePath(),
            runtimeDirectory,
            &error),
        qPrintable(error));
    const QDir runtime(runtimeDirectory);
    QVERIFY(QFileInfo(runtime.filePath(
        QStringLiteral("nebula_updater.exe"))).size() > 0);
#ifdef Q_OS_WIN
    const QStringList coreLibraries = runtime.entryList(
        {QStringLiteral("Qt*Core*.dll")}, QDir::Files);
    QCOMPARE(coreLibraries.size(), 1);
    QVERIFY(QFileInfo(
        runtime.filePath(coreLibraries.first())).size() > 0);
#endif
}

QTEST_GUILESS_MAIN(UpdateServiceTest)

#include "tst_update_service.moc"
