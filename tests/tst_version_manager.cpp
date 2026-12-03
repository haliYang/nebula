#include <QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>

#include "update/UpdateService.h"
#include "update/VersionManagerDialog.h"

class VersionManagerTest final : public QObject
{
    Q_OBJECT

private slots:
    void listsUpgradeCurrentAndRollbackVersions();
};

namespace {
QJsonObject releaseObject(const QString& version)
{
    QJsonObject asset;
    asset.insert(
        QStringLiteral("name"),
        QStringLiteral("Nebula-%1-Windows-x64.zip")
            .arg(version));
    asset.insert(
        QStringLiteral("browser_download_url"),
        QStringLiteral("https://example.invalid/%1.zip")
            .arg(version));
    asset.insert(QStringLiteral("size"), 1024);
    asset.insert(
        QStringLiteral("digest"),
        QStringLiteral("sha256:")
            + QString(64, QLatin1Char('a')));

    QJsonObject release;
    release.insert(
        QStringLiteral("tag_name"),
        QStringLiteral("v") + version);
    release.insert(QStringLiteral("draft"), false);
    release.insert(QStringLiteral("prerelease"), false);
    release.insert(
        QStringLiteral("html_url"),
        QStringLiteral("https://example.invalid/v%1")
            .arg(version));
    release.insert(
        QStringLiteral("published_at"),
        QStringLiteral("2026-12-01T00:00:00Z"));
    release.insert(
        QStringLiteral("assets"),
        QJsonArray{asset});
    return release;
}
}

void VersionManagerTest::listsUpgradeCurrentAndRollbackVersions()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QJsonArray releases{
        releaseObject(QStringLiteral("1.4.0")),
        releaseObject(QStringLiteral("1.6.0")),
        releaseObject(QStringLiteral("1.5.0"))
    };
    const QByteArray json =
        QJsonDocument(releases).toJson(
            QJsonDocument::Compact);
    const QString path =
        directory.filePath(QStringLiteral("releases.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(json), json.size());
    file.close();

    UpdateService service;
    service.setCurrentVersion(QStringLiteral("1.5.0"));
    service.setReleasesUrl(QUrl::fromLocalFile(path));
    VersionManagerDialog dialog(&service);
    dialog.show();

    auto* list = dialog.findChild<QListWidget*>(
        QStringLiteral("VersionManagerList"));
    auto* apply = dialog.findChild<QPushButton*>(
        QStringLiteral("VersionManagerApply"));
    QVERIFY(list);
    QVERIFY(apply);
    QTRY_COMPARE_WITH_TIMEOUT(list->count(), 3, 5000);
    QCOMPARE(list->item(0)->data(Qt::UserRole).toString(),
             QStringLiteral("1.6.0"));
    QCOMPARE(list->item(1)->data(Qt::UserRole).toString(),
             QStringLiteral("1.5.0"));
    QCOMPARE(list->item(2)->data(Qt::UserRole).toString(),
             QStringLiteral("1.4.0"));

    list->setCurrentItem(list->item(2));
    QTRY_COMPARE_WITH_TIMEOUT(
        apply->text(),
        QStringLiteral("回退到 v1.4.0"),
        1000);
    QVERIFY(apply->isEnabled());
    QVERIFY(list->item(1)->text().contains(
        QStringLiteral("当前版本")));
}

QTEST_MAIN(VersionManagerTest)

#include "tst_version_manager.moc"
