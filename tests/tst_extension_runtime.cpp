#include <nebula/extensions/ExtensionRuntime.h>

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
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return;
    }
    file.write(content);
}

QByteArray manifest(
    const QString& id,
    const QString& version = QStringLiteral("1.0.0"))
{
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("apiVersion"), 1);
    root.insert(QStringLiteral("id"), id);
    root.insert(QStringLiteral("name"), QStringLiteral("Test Canvas"));
    root.insert(QStringLiteral("version"), version);
    root.insert(QStringLiteral("entry"), QStringLiteral("index.html"));
    root.insert(
        QStringLiteral("permissions"),
        QJsonArray{QStringLiteral("file.save")});
    QJsonObject contributes;
    contributes.insert(
        QStringLiteral("fileTypes"),
        QJsonArray{
            QJsonObject{
                {QStringLiteral("extension"), QStringLiteral("fixture")},
                {QStringLiteral("name"), QStringLiteral("Fixture document")}
            }
        });
    contributes.insert(
        QStringLiteral("commands"),
        QJsonArray{
            QJsonObject{
                {QStringLiteral("id"), QStringLiteral("open-fixture")},
                {QStringLiteral("label"), QStringLiteral("Open Fixture")},
                {
                    QStringLiteral("contexts"),
                    QJsonArray{QStringLiteral("markdown")}
                },
                {
                    QStringLiteral("availability"),
                    QStringLiteral("markdown-table")
                }
            }
        });
    contributes.insert(
        QStringLiteral("menus"),
        QJsonArray{
            QJsonObject{
                {QStringLiteral("location"), QStringLiteral("more-options")},
                {QStringLiteral("command"), QStringLiteral("open-fixture")}
            }
        });
    root.insert(QStringLiteral("contributes"), contributes);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QByteArray bundle(
    const QString& id,
    const QString& version = QStringLiteral("1.0.0"),
    const QString& entryPath = QStringLiteral("index.html"))
{
    QJsonObject files;
    files.insert(
        QStringLiteral("manifest.json"),
        QString::fromLatin1(manifest(id, version).toBase64()));
    files.insert(
        entryPath,
        QString::fromLatin1(
            QByteArrayLiteral("<!doctype html><title>Plugin</title>")
                .toBase64()));
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("files"), files);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}
} // namespace

class ExtensionRuntimeTest final : public QObject
{
    Q_OBJECT

private slots:
    void installsUpdatesAndRemoves();
    void rejectsUnsafePaths();
    void respectsDisabledState();
};

void ExtensionRuntimeTest::installsUpdatesAndRemoves()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    Nebula::Extensions::Runtime runtime(
        directory.filePath(QStringLiteral("builtin")),
        directory.filePath(QStringLiteral("user")),
        directory.filePath(QStringLiteral("data")),
        directory.filePath(QStringLiteral("state.json")));

    QString error;
    QVERIFY2(
        runtime.installFromBundle(
            bundle(QStringLiteral("test-canvas")), QString(), &error),
        qPrintable(error));
    const Nebula::Extensions::Extension* installed =
        runtime.find(QStringLiteral("test-canvas"));
    QVERIFY(installed);
    QCOMPARE(installed->version, QStringLiteral("1.0.0"));
    QVERIFY(installed->removable);
    QCOMPARE(installed->fileTypes.size(), 1);
    QCOMPARE(
        installed->fileTypes.at(0).extension,
        QStringLiteral("fixture"));
    QCOMPARE(installed->commands.size(), 1);
    QCOMPARE(
        installed->commands.at(0).id,
        QStringLiteral("open-fixture"));
    QCOMPARE(
        installed->commands.at(0).contexts,
        QStringList{QStringLiteral("markdown")});
    QCOMPARE(
        installed->commands.at(0).availability,
        QStringLiteral("markdown-table"));
    QCOMPARE(installed->menus.size(), 1);
    QVERIFY(runtime.entryUrl(QStringLiteral("test-canvas")).isValid());

    QVERIFY2(
        runtime.updateFromBundle(
            bundle(
                QStringLiteral("test-canvas"),
                QStringLiteral("1.1.0")),
            QStringLiteral("test-canvas"), &error),
        qPrintable(error));
    installed = runtime.find(QStringLiteral("test-canvas"));
    QVERIFY(installed);
    QCOMPARE(installed->version, QStringLiteral("1.1.0"));

    QVERIFY2(
        runtime.setEnabled(
            QStringLiteral("test-canvas"), false, &error),
        qPrintable(error));
    installed = runtime.find(QStringLiteral("test-canvas"));
    QVERIFY(installed);
    QVERIFY(!installed->enabled);
    QVERIFY(runtime.enabledExtensions().isEmpty());

    QVERIFY2(
        runtime.removeExtension(
            QStringLiteral("test-canvas"), &error),
        qPrintable(error));
    QVERIFY(!runtime.find(QStringLiteral("test-canvas")));
}

void ExtensionRuntimeTest::rejectsUnsafePaths()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    Nebula::Extensions::Runtime runtime(
        directory.filePath(QStringLiteral("builtin")),
        directory.filePath(QStringLiteral("user")),
        directory.filePath(QStringLiteral("data")),
        directory.filePath(QStringLiteral("state.json")));
    QString error;
    QVERIFY(!runtime.installFromBundle(
        bundle(
            QStringLiteral("unsafe-test"),
            QStringLiteral("1.0.0"),
            QStringLiteral("../escape.html")),
        QString(), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!runtime.find(QStringLiteral("unsafe-test")));
    QVERIFY(!QFileInfo::exists(
        directory.filePath(QStringLiteral("escape.html"))));
}

void ExtensionRuntimeTest::respectsDisabledState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString userDirectory =
        directory.filePath(QStringLiteral("user"));
    const QString extensionDirectory =
        QDir(userDirectory).filePath(
            QStringLiteral("state-test"));
    writeFile(
        QDir(extensionDirectory).filePath(
            QStringLiteral("manifest.json")),
        manifest(QStringLiteral("state-test")));
    writeFile(
        QDir(extensionDirectory).filePath(
            QStringLiteral("index.html")),
        QByteArrayLiteral("<!doctype html><title>State</title>"));

    const QString stateFile =
        directory.filePath(QStringLiteral("state.json"));
    writeFile(
        stateFile,
        QByteArrayLiteral(
            "{\"schemaVersion\":1,\"disabled\":[\"state-test\"]}"));
    Nebula::Extensions::Runtime runtime(
        directory.filePath(QStringLiteral("builtin")),
        userDirectory,
        directory.filePath(QStringLiteral("data")),
        stateFile);
    QVERIFY(runtime.refresh());
    const Nebula::Extensions::Extension* extension =
        runtime.find(QStringLiteral("state-test"));
    QVERIFY(extension);
    QVERIFY(!extension->enabled);
}

QTEST_GUILESS_MAIN(ExtensionRuntimeTest)

#include "tst_extension_runtime.moc"
