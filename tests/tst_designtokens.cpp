#include "nebula/design/Design.h"

#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QtTest>

class DesignTokenTest : public QObject
{
    Q_OBJECT

private slots:
    // Verify the semantic contract and mode resolution used by the UI.
    void loadsModesAndResolvesStyles();
    // Every placeholder in app.qss must be backed by a real design token.
    void qssTemplateUsesKnownTokens();
};

void DesignTokenTest::loadsModesAndResolvesStyles()
{
    const QString themePath = QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral("/modules/nebula_theme_widget/themes/nebula-themes.json");
    QFile themeFile(themePath);
    QVERIFY2(themeFile.open(QIODevice::ReadOnly), qPrintable(themeFile.errorString()));
    const QJsonDocument document = QJsonDocument::fromJson(themeFile.readAll());
    QVERIFY(document.isObject());

    DesignSystem system;
    QVERIFY(system.loadFromJson(
        document.object().value(QStringLiteral("design_system")).toObject()));
    QVERIFY(system.availableModes().contains(QStringLiteral("default")));
    QVERIFY(system.availableModes().contains(QStringLiteral("light")));
    QVERIFY(system.availableModes().contains(QStringLiteral("forest")));
    QVERIFY(system.availableModes().contains(QStringLiteral("ocean")));

    system.setCurrentMode(QStringLiteral("forest"));
    QCOMPARE(
        system.resolveColor(QStringLiteral("color.appBackground")).name(),
        QStringLiteral("#f0f5ed"));
    const QString resolved = system.resolveTemplate(
        QStringLiteral("background: {color.appBackground};"
                       "radius: {dimension.radiusCard};"
                       "font-size: {typography.sizeBody};"));
    QVERIFY(!resolved.contains(QStringLiteral("{color.")));
    QVERIFY2(
        resolved.contains(QStringLiteral("background: #F0F5ED;")),
        qPrintable(resolved));
}

void DesignTokenTest::qssTemplateUsesKnownTokens()
{
    const QString themePath = QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral("/modules/nebula_theme_widget/themes/nebula-themes.json");
    const QString stylePath = QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral("/modules/nebula_theme_widget/resources/app.qss");
    QFile themeFile(themePath);
    QFile styleFile(stylePath);
    QVERIFY(themeFile.open(QIODevice::ReadOnly));
    QVERIFY(styleFile.open(QIODevice::ReadOnly | QIODevice::Text));

    const QJsonDocument document = QJsonDocument::fromJson(themeFile.readAll());
    DesignSystem system;
    QVERIFY(system.loadFromJson(
        document.object().value(QStringLiteral("design_system")).toObject()));
    const QString style = QString::fromUtf8(styleFile.readAll());

    QRegularExpression expression(QStringLiteral("\\{([^{}\\s:;]+)\\}"));
    auto matches = expression.globalMatch(style);
    int referenceCount = 0;
    while (matches.hasNext()) {
        const QString path = matches.next().captured(1);
        ++referenceCount;
        QVERIFY2(system.findToken(path) != nullptr, qPrintable(path));
    }
    QVERIFY(referenceCount > 20);
}

QTEST_APPLESS_MAIN(DesignTokenTest)

#include "tst_designtokens.moc"



