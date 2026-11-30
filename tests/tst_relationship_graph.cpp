#include <nebula/relationship_graph/RelationshipGraph.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

namespace {
void writeFile(const QString& path, const QByteArray& content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(content), content.size());
}
}

class RelationshipGraphTest final : public QObject
{
    Q_OBJECT

private slots:
    void buildsTwoHopNeighborhood();
    void activatesGraphNode();
};

void RelationshipGraphTest::buildsTwoHopNeighborhood()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.filePath(QStringLiteral("notes"));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/sub")));

    const QString alpha = root + QStringLiteral("/alpha.md");
    const QString beta = root + QStringLiteral("/beta.md");
    const QString gamma =
        root + QStringLiteral("/sub/gamma.md");
    const QString delta = root + QStringLiteral("/delta.md");
    const QString epsilon =
        root + QStringLiteral("/epsilon.md");
    writeFile(alpha, "# Alpha\n\n[[Beta]]\n[Gamma](sub/gamma.md)\n");
    writeFile(beta, "# Beta\n\n[Delta](delta.md)\n");
    writeFile(gamma, "# Gamma\n");
    writeFile(delta, "# Delta\n\n[Epsilon](epsilon.md)\n");
    writeFile(epsilon, "# Epsilon\n");

    const auto all = Nebula::RelationshipGraph::Builder::scan({root});
    QCOMPARE(all.scannedNotes, 5);
    QCOMPARE(all.nodes.size(), 5);
    QCOMPARE(all.edges.size(), 4);

    const auto local = Nebula::RelationshipGraph::Builder::build(
        {root}, alpha, 2, 20);
    QCOMPARE(local.scannedNotes, 5);
    QCOMPARE(local.nodes.size(), 4);
    QCOMPARE(local.edges.size(), 3);
    QVERIFY(!local.centerId.isEmpty());
    QVERIFY(std::any_of(
        local.nodes.cbegin(), local.nodes.cend(),
        [](const Nebula::RelationshipGraph::Node& node) {
            return node.current && node.depth == 0;
        }));
    QVERIFY(std::none_of(
        local.nodes.cbegin(), local.nodes.cend(),
        [](const Nebula::RelationshipGraph::Node& node) {
            return node.title == QStringLiteral("Epsilon");
        }));
}

void RelationshipGraphTest::activatesGraphNode()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.filePath(QStringLiteral("notes"));
    QVERIFY(QDir().mkpath(root));
    const QString alpha = root + QStringLiteral("/alpha.md");
    const QString beta = root + QStringLiteral("/beta.md");
    writeFile(alpha, "# Alpha\n\n[[Beta]]\n");
    writeFile(beta, "# Beta\n");

    Nebula::RelationshipGraph::GraphWidget widget;
    widget.resize(800, 600);
    widget.setRootPaths({root});
    widget.refresh(alpha);
    widget.show();
    QTest::qWait(30);

    auto* view = widget.findChild<QGraphicsView*>(
        QStringLiteral("RelationshipGraphView"));
    QVERIFY(view);
    QGraphicsItem* betaItem = nullptr;
    for (QGraphicsItem* item : view->scene()->items()) {
        if (QFileInfo(item->data(0).toString()).fileName()
            == QStringLiteral("beta.md")) {
            betaItem = item;
            break;
        }
    }
    QVERIFY(betaItem);
    QSignalSpy activated(
        &widget,
        &Nebula::RelationshipGraph::GraphWidget::noteActivated);
    const QPoint position = view->mapFromScene(
        betaItem->sceneBoundingRect().center());
    QTest::mouseClick(
        view->viewport(), Qt::LeftButton,
        Qt::NoModifier, position);
    QCOMPARE(activated.count(), 1);
    QCOMPARE(
        QFileInfo(activated.takeFirst().at(0).toString())
            .canonicalFilePath(),
        QFileInfo(beta).canonicalFilePath());
}

QTEST_MAIN(RelationshipGraphTest)

#include "tst_relationship_graph.moc"
