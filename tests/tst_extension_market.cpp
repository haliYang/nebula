#include <nebula/extensions/ExtensionMarket.h>
#include <nebula/extensions/ExtensionRuntime.h>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

namespace {
void writeFile(const QString& path, const QByteArray& content)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return;
    }
    file.write(content);
}

QByteArray bundleFor(
    const QString& id,
    const QString& version = QStringLiteral("1.0.0"))
{
    QJsonObject manifest;
    manifest.insert(QStringLiteral("schemaVersion"), 1);
    manifest.insert(QStringLiteral("apiVersion"), 1);
    manifest.insert(QStringLiteral("id"), id);
    manifest.insert(QStringLiteral("name"), QStringLiteral("Market Plugin"));
    manifest.insert(QStringLiteral("version"), version);
    manifest.insert(QStringLiteral("entry"), QStringLiteral("index.html"));
    manifest.insert(
        QStringLiteral("permissions"),
        QJsonArray{QStringLiteral("file.save")});
    QJsonObject files;
    files.insert(
        QStringLiteral("manifest.json"),
        QString::fromLatin1(
            QJsonDocument(manifest)
                .toJson(QJsonDocument::Compact)
                .toBase64()));
    files.insert(
        QStringLiteral("index.html"),
        QString::fromLatin1(
            QByteArrayLiteral(
                "<!doctype html><title>Market Plugin</title>")
                .toBase64()));
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("files"), files);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QByteArray catalogFor(
    const QString& bundleFile,
    const QByteArray& bundle,
    const QString& hash,
    const QString& version = QStringLiteral("1.0.0"))
{
    QJsonObject extension;
    extension.insert(
        QStringLiteral("id"), QStringLiteral("market-plugin"));
    extension.insert(
        QStringLiteral("name"), QStringLiteral("Market Plugin"));
    extension.insert(QStringLiteral("version"), version);
    extension.insert(
        QStringLiteral("publisher"), QStringLiteral("Market Tests"));
    extension.insert(QStringLiteral("downloadUrl"), bundleFile);
    extension.insert(QStringLiteral("sha256"), hash);
    extension.insert(
        QStringLiteral("size"),
        static_cast<double>(bundle.size()));
    QJsonArray extensions;
    extensions.append(extension);
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(
        QStringLiteral("name"), QStringLiteral("Test Extensions"));
    root.insert(QStringLiteral("extensions"), extensions);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}
} // namespace

class ExtensionMarketTest final : public QObject
{
    Q_OBJECT

private slots:
    void installsAndUpdatesVerifiedBundle();
    void rejectsTamperedBundle();
};

void ExtensionMarketTest::installsAndUpdatesVerifiedBundle()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString bundleName =
        QStringLiteral("plugin.extension.json");
    QByteArray content =
        bundleFor(QStringLiteral("market-plugin"));
    writeFile(directory.filePath(bundleName), content);
    QString hash = QString::fromLatin1(
        QCryptographicHash::hash(
            content, QCryptographicHash::Sha256).toHex());
    writeFile(
        directory.filePath(QStringLiteral("catalog.json")),
        catalogFor(bundleName, content, hash));

    Nebula::Extensions::Runtime runtime(
        directory.filePath(QStringLiteral("builtin")),
        directory.filePath(QStringLiteral("user")),
        directory.filePath(QStringLiteral("data")),
        directory.filePath(QStringLiteral("state.json")));
    Nebula::Extensions::MarketClient market(&runtime);
    bool catalogLoaded = false;
    bool installed = false;
    QString error;
    connect(
        &market,
        &Nebula::Extensions::MarketClient::catalogLoaded,
        &market,
        [&](const QString&, const auto& entries) {
            catalogLoaded = entries.size() == 1;
        });
    connect(
        &market,
        &Nebula::Extensions::MarketClient::catalogFailed,
        &market,
        [&](const QString& message) {
            error = message;
        });
    connect(
        &market,
        &Nebula::Extensions::MarketClient::installFinished,
        &market,
        [&](const QString& id) {
            installed = id == QStringLiteral("market-plugin");
        });
    connect(
        &market,
        &Nebula::Extensions::MarketClient::installFailed,
        &market,
        [&](const QString&, const QString& message) {
            error = message;
        });

    market.loadCatalog(QUrl::fromLocalFile(
        directory.filePath(QStringLiteral("catalog.json"))));
    QTRY_VERIFY_WITH_TIMEOUT(catalogLoaded, 3000);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    market.installExtension(QStringLiteral("market-plugin"));
    QTRY_VERIFY_WITH_TIMEOUT(installed, 3000);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(runtime.find(QStringLiteral("market-plugin")));

    content = bundleFor(
        QStringLiteral("market-plugin"),
        QStringLiteral("1.1.0"));
    writeFile(directory.filePath(bundleName), content);
    hash = QString::fromLatin1(
        QCryptographicHash::hash(
            content, QCryptographicHash::Sha256).toHex());
    writeFile(
        directory.filePath(QStringLiteral("catalog.json")),
        catalogFor(
            bundleName, content, hash,
            QStringLiteral("1.1.0")));
    catalogLoaded = false;
    installed = false;
    market.loadCatalog(QUrl::fromLocalFile(
        directory.filePath(QStringLiteral("catalog.json"))));
    QTRY_VERIFY_WITH_TIMEOUT(catalogLoaded, 3000);
    market.installExtension(
        QStringLiteral("market-plugin"), true);
    QTRY_VERIFY_WITH_TIMEOUT(installed, 3000);
    const Nebula::Extensions::Extension* extension =
        runtime.find(QStringLiteral("market-plugin"));
    QVERIFY(extension);
    QCOMPARE(extension->version, QStringLiteral("1.1.0"));
}

void ExtensionMarketTest::rejectsTamperedBundle()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray content =
        bundleFor(QStringLiteral("market-plugin"));
    writeFile(
        directory.filePath(QStringLiteral("plugin.json")),
        content);
    writeFile(
        directory.filePath(QStringLiteral("catalog.json")),
        catalogFor(
            QStringLiteral("plugin.json"), content,
            QString(64, QLatin1Char('0'))));

    Nebula::Extensions::Runtime runtime(
        directory.filePath(QStringLiteral("builtin")),
        directory.filePath(QStringLiteral("user")),
        directory.filePath(QStringLiteral("data")),
        directory.filePath(QStringLiteral("state.json")));
    Nebula::Extensions::MarketClient market(&runtime);
    bool catalogLoaded = false;
    bool rejected = false;
    connect(
        &market,
        &Nebula::Extensions::MarketClient::catalogLoaded,
        &market,
        [&](const QString&, const auto&) {
            catalogLoaded = true;
        });
    connect(
        &market,
        &Nebula::Extensions::MarketClient::installFailed,
        &market,
        [&](const QString&, const QString& message) {
            rejected = message.contains(QStringLiteral("SHA-256"));
        });
    market.loadCatalog(QUrl::fromLocalFile(
        directory.filePath(QStringLiteral("catalog.json"))));
    QTRY_VERIFY_WITH_TIMEOUT(catalogLoaded, 3000);
    market.installExtension(QStringLiteral("market-plugin"));
    QTRY_VERIFY_WITH_TIMEOUT(rejected, 3000);
    QVERIFY(!runtime.find(QStringLiteral("market-plugin")));
}

QTEST_GUILESS_MAIN(ExtensionMarketTest)

#include "tst_extension_market.moc"
