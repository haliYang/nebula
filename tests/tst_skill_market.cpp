#include <nebula/skills/SkillMarket.h>
#include <nebula/skills/SkillRuntime.h>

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
    const QString& name,
    const QString& version = QStringLiteral("1.2.0"))
{
    QJsonObject publisher;
    publisher.insert(QStringLiteral("id"), QStringLiteral("market-tests"));
    publisher.insert(QStringLiteral("name"), QStringLiteral("Market Tests"));
    QJsonObject manifest;
    manifest.insert(QStringLiteral("schemaVersion"), 1);
    manifest.insert(QStringLiteral("id"), id);
    manifest.insert(QStringLiteral("name"), name);
    manifest.insert(QStringLiteral("version"), version);
    manifest.insert(
        QStringLiteral("description"),
        QStringLiteral("Market test skill"));
    manifest.insert(QStringLiteral("publisher"), publisher);
    QJsonObject files;
    files.insert(
        QStringLiteral("manifest.json"),
        QString::fromLatin1(
            QJsonDocument(manifest)
                .toJson(QJsonDocument::Compact)
                .toBase64()));
    files.insert(
        QStringLiteral("SKILL.md"),
        QString::fromLatin1(
            QByteArrayLiteral(
                "# Market Test\n\nFollow the market test instructions.")
                .toBase64()));
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("files"), files);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QString catalogFor(
    const QString& bundleFile,
    const QByteArray& bundle,
    const QString& hash,
    const QString& version = QStringLiteral("1.2.0"))
{
    QJsonObject skill;
    skill.insert(
        QStringLiteral("id"), QStringLiteral("market-test"));
    skill.insert(
        QStringLiteral("name"), QStringLiteral("Market Test"));
    skill.insert(
        QStringLiteral("version"), version);
    skill.insert(
        QStringLiteral("description"),
        QStringLiteral("Installed from a test catalog."));
    skill.insert(
        QStringLiteral("publisher"), QStringLiteral("Market Tests"));
    skill.insert(
        QStringLiteral("downloadUrl"), bundleFile);
    skill.insert(QStringLiteral("sha256"), hash);
    skill.insert(
        QStringLiteral("size"), static_cast<double>(bundle.size()));
    QJsonArray skills;
    skills.append(skill);
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(
        QStringLiteral("name"), QStringLiteral("Test Market"));
    root.insert(QStringLiteral("skills"), skills);
    return QString::fromUtf8(
        QJsonDocument(root).toJson(QJsonDocument::Compact));
}
} // namespace

class SkillMarketTest final : public QObject
{
    Q_OBJECT

private slots:
    void installsVerifiedBundle();
    void rejectsTamperedBundle();
};

void SkillMarketTest::installsVerifiedBundle()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray bundle = bundleFor(
        QStringLiteral("market-test"),
        QStringLiteral("Market Test"));
    const QString bundlePath = QStringLiteral("skill.skill.json");
    writeFile(directory.filePath(bundlePath), bundle);
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(
            bundle, QCryptographicHash::Sha256)
            .toHex());
    writeFile(
        directory.filePath(QStringLiteral("catalog.json")),
        catalogFor(
            bundlePath, bundle, hash).toUtf8());

    Nebula::Skills::Runtime runtime(
        directory.filePath(QStringLiteral("builtin")),
        directory.filePath(QStringLiteral("user")),
        directory.filePath(QStringLiteral("state.json")));
    Nebula::Skills::MarketClient market(&runtime);
    bool catalogLoaded = false;
    bool installed = false;
    QString error;
    connect(
        &market, &Nebula::Skills::MarketClient::catalogLoaded,
        &market, [&](const QString& name, const auto& entries) {
            catalogLoaded = name == QStringLiteral("Test Market")
                && entries.size() == 1;
        });
    connect(
        &market, &Nebula::Skills::MarketClient::catalogFailed,
        &market, [&](const QString& message) {
            error = message;
        });
    connect(
        &market, &Nebula::Skills::MarketClient::installFinished,
        &market, [&](const QString& id) {
            installed = id == QStringLiteral("market-test");
        });
    connect(
        &market, &Nebula::Skills::MarketClient::installFailed,
        &market, [&](const QString&, const QString& message) {
            error = message;
        });

    market.loadCatalog(QUrl::fromLocalFile(
        directory.filePath(QStringLiteral("catalog.json"))));
    QTRY_VERIFY_WITH_TIMEOUT(catalogLoaded, 3000);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    market.installSkill(QStringLiteral("market-test"));
    QTRY_VERIFY_WITH_TIMEOUT(installed, 3000);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(runtime.find(QStringLiteral("market-test")));

    const QByteArray updated = bundleFor(
        QStringLiteral("market-test"),
        QStringLiteral("Market Test"),
        QStringLiteral("1.3.0"));
    writeFile(directory.filePath(bundlePath), updated);
    const QString updatedHash = QString::fromLatin1(
        QCryptographicHash::hash(
            updated, QCryptographicHash::Sha256)
            .toHex());
    writeFile(
        directory.filePath(QStringLiteral("catalog.json")),
        catalogFor(
            bundlePath, updated, updatedHash,
            QStringLiteral("1.3.0")).toUtf8());
    catalogLoaded = false;
    installed = false;
    market.loadCatalog(QUrl::fromLocalFile(
        directory.filePath(QStringLiteral("catalog.json"))));
    QTRY_VERIFY_WITH_TIMEOUT(catalogLoaded, 3000);
    market.installSkill(
        QStringLiteral("market-test"), true);
    QTRY_VERIFY_WITH_TIMEOUT(installed, 3000);
    const Nebula::Skills::Skill* updatedSkill =
        runtime.find(QStringLiteral("market-test"));
    QVERIFY(updatedSkill);
    QCOMPARE(updatedSkill->version, QStringLiteral("1.3.0"));
}

void SkillMarketTest::rejectsTamperedBundle()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray bundle = bundleFor(
        QStringLiteral("market-test"),
        QStringLiteral("Market Test"));
    const QString bundlePath = QStringLiteral("skill.skill.json");
    writeFile(directory.filePath(bundlePath), bundle);
    const QString wrongHash(64, QLatin1Char('0'));
    writeFile(
        directory.filePath(QStringLiteral("catalog.json")),
        catalogFor(
            bundlePath, bundle, wrongHash).toUtf8());

    Nebula::Skills::Runtime runtime(
        directory.filePath(QStringLiteral("builtin")),
        directory.filePath(QStringLiteral("user")),
        directory.filePath(QStringLiteral("state.json")));
    Nebula::Skills::MarketClient market(&runtime);
    bool catalogLoaded = false;
    bool installFailed = false;
    connect(
        &market, &Nebula::Skills::MarketClient::catalogLoaded,
        &market, [&](const QString&, const auto&) {
            catalogLoaded = true;
        });
    connect(
        &market, &Nebula::Skills::MarketClient::installFailed,
        &market, [&](const QString&, const QString& message) {
            installFailed = message.contains(
                QStringLiteral("SHA-256"));
        });
    market.loadCatalog(QUrl::fromLocalFile(
        directory.filePath(QStringLiteral("catalog.json"))));
    QTRY_VERIFY_WITH_TIMEOUT(catalogLoaded, 3000);
    market.installSkill(QStringLiteral("market-test"));
    QTRY_VERIFY_WITH_TIMEOUT(installFailed, 3000);
    QVERIFY(!runtime.find(QStringLiteral("market-test")));
}

QTEST_MAIN(SkillMarketTest)

#include "tst_skill_market.moc"
