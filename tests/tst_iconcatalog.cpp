#include <nebula/icons/IconCatalog.h>

#include <QGuiApplication>
#include <QImage>
#include <QtTest>

class IconCatalogTest : public QObject
{
    Q_OBJECT

private slots:
    void initializesBundledFont();
    void resolvesCatalogAndGlyphs();
    void selectsOpticalSizes();
    void rendersTintedPixmap();
};

void IconCatalogTest::initializesBundledFont()
{
    QVERIFY(Nebula::Icons::initialize());
    QVERIFY(Nebula::Icons::isAvailable());
}

void IconCatalogTest::resolvesCatalogAndGlyphs()
{
    QVERIFY(Nebula::Icons::catalog().size() > 9000);
    const QString add = Nebula::Icons::glyph(
        QStringLiteral("ic_fluent_add_20_regular"));
    QVERIFY(!add.isEmpty());
    QVERIFY(Nebula::Icons::glyph(
        QStringLiteral("ic_fluent_not_a_real_icon_20_regular")).isEmpty());
}

void IconCatalogTest::selectsOpticalSizes()
{
    const QString name =
        QStringLiteral("ic_fluent_add_20_regular");
    QCOMPARE(Nebula::Icons::snapPixelSize(13), 12);
    QCOMPARE(Nebula::Icons::snapPixelSize(14), 16);
    const QString compact = Nebula::Icons::glyphForSize(name, 16);
    const QString large = Nebula::Icons::glyphForSize(name, 24);
    QVERIFY(!compact.isEmpty());
    QVERIFY(!large.isEmpty());
    QVERIFY(compact != large);
}

void IconCatalogTest::rendersTintedPixmap()
{
    const QPixmap pixmap = Nebula::Icons::pixmap(
        QStringLiteral("ic_fluent_save_20_regular"),
        20,
        QColor(QStringLiteral("#E85D75")),
        2.0);
    QVERIFY(!pixmap.isNull());
    const QImage image = pixmap.toImage();
    bool visible = false;
    for (int y = 0; y < image.height() && !visible; ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) > 0) {
                visible = true;
                break;
            }
        }
    }
    QVERIFY(visible);
}

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    IconCatalogTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_iconcatalog.moc"
