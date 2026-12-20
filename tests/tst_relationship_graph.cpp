#include <nebula/relationship_graph/RelationshipGraph.h>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QLineF>
#include <QMouseEvent>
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
    void parsesAndRendersWikiLinks();
    void resolvesWikiLinkTargets();
    void parsesAndResolvesMarkdownLinks();
    void buildsTwoHopNeighborhood();
    void cancelsGraphConstruction();
    void activatesGraphNode();
    void dragsOnlyTheSelectedNode();
    void pansCanvasFromEmptyArea();
};

void RelationshipGraphTest::parsesAndRendersWikiLinks()
{
    const QString markdown = QStringLiteral(
        "[[Beta]]\n"
        "[[Beta#Details|详情]]\n"
        "`[[Inline Code]]`\n"
        "```markdown\n"
        "[[Fenced Code]]\n"
        "```\n"
        "\\[[Escaped]]\n"
        "[[sub/Gamma|目录 Gamma]]\n");

    const auto references =
        Nebula::RelationshipGraph::WikiLink::parse(markdown);
    QCOMPARE(references.size(), 3);
    QCOMPARE(references.at(0).target, QStringLiteral("Beta"));
    QCOMPARE(references.at(0).label, QStringLiteral("Beta"));
    QCOMPARE(
        references.at(1).target, QStringLiteral("Beta#Details"));
    QCOMPARE(references.at(1).label, QStringLiteral("详情"));
    QCOMPARE(references.at(1).fragment, QStringLiteral("Details"));
    QCOMPARE(
        references.at(2).target, QStringLiteral("sub/Gamma"));

    const QString rendered =
        Nebula::RelationshipGraph::WikiLink::renderAsMarkdownLinks(
            markdown);
    QVERIFY(rendered.contains(QStringLiteral("[详情](")));
    QVERIFY(!rendered.contains(QStringLiteral("[Inline Code](")));
    QVERIFY(!rendered.contains(QStringLiteral("[Fenced Code](")));

    const QString route =
        Nebula::RelationshipGraph::WikiLink::linkUrl(
            QStringLiteral("Beta#Details"));
    QString target;
    QString fragment;
    QVERIFY(Nebula::RelationshipGraph::WikiLink::decodeUrl(
        QUrl(route), &target, &fragment));
    QCOMPARE(target, QStringLiteral("Beta"));
    QCOMPARE(fragment, QStringLiteral("Details"));
}

void RelationshipGraphTest::resolvesWikiLinkTargets()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.filePath(QStringLiteral("notes"));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/sub")));

    const QString alpha = root + QStringLiteral("/alpha.md");
    const QString beta = root + QStringLiteral("/beta.md");
    const QString gamma =
        root + QStringLiteral("/sub/gamma.md");
    writeFile(alpha, "# Alpha\n\n[[Beta]]\n");
    writeFile(beta, "# Beta Note\n\n## Details\n");
    writeFile(gamma, "# Gamma\n");

    QCOMPARE(
        QFileInfo(Nebula::RelationshipGraph::WikiLink::resolve(
                      alpha, QStringLiteral("Beta"), {root}))
            .canonicalFilePath(),
        QFileInfo(beta).canonicalFilePath());
    QCOMPARE(
        QFileInfo(Nebula::RelationshipGraph::WikiLink::resolve(
                      alpha, QStringLiteral("Beta#Details"), {root}))
            .canonicalFilePath(),
        QFileInfo(beta).canonicalFilePath());
    QCOMPARE(
        QFileInfo(Nebula::RelationshipGraph::WikiLink::resolve(
                      alpha, QStringLiteral("sub/Gamma"), {root}))
            .canonicalFilePath(),
        QFileInfo(gamma).canonicalFilePath());
}

void RelationshipGraphTest::parsesAndResolvesMarkdownLinks()
{
    const QString markdown = QStringLiteral(
        "[Beta](beta.md)\n"
        "![Ignored](image.png)\n"
        "`[Inline](inline.md)`\n"
        "```markdown\n"
        "[Fenced](fenced.md)\n"
        "```\n"
        "[Sub](sub/gamma.md#Details \"标题\")\n");
    const auto references =
        Nebula::RelationshipGraph::MarkdownLink::parse(markdown);
    QCOMPARE(references.size(), 2);
    QCOMPARE(references.at(0).label, QStringLiteral("Beta"));
    QCOMPARE(references.at(0).target, QStringLiteral("beta.md"));
    QCOMPARE(
        references.at(1).target,
        QStringLiteral("sub/gamma.md#Details"));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.filePath(QStringLiteral("notes"));
    QVERIFY(QDir().mkpath(root + QStringLiteral("/sub")));
    const QString alpha = root + QStringLiteral("/alpha.md");
    const QString beta = root + QStringLiteral("/beta.md");
    const QString gamma =
        root + QStringLiteral("/sub/gamma.md");
    writeFile(alpha, markdown.toUtf8());
    writeFile(beta, QByteArrayLiteral("# Beta\n"));
    writeFile(gamma, QByteArrayLiteral("# Gamma\n## Details\n"));

    QString fragment;
    QCOMPARE(
        QFileInfo(Nebula::RelationshipGraph::MarkdownLink::
                      resolveLocalPath(
                          alpha, QStringLiteral("beta.md"),
                          &fragment))
            .canonicalFilePath(),
        QFileInfo(beta).canonicalFilePath());
    QVERIFY(fragment.isEmpty());
    QCOMPARE(
        QFileInfo(Nebula::RelationshipGraph::MarkdownLink::
                      resolveLocalPath(
                          alpha,
                          QStringLiteral("sub/gamma.md#Details"),
                          &fragment))
            .canonicalFilePath(),
        QFileInfo(gamma).canonicalFilePath());
    QCOMPARE(fragment, QStringLiteral("Details"));
}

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

void RelationshipGraphTest::cancelsGraphConstruction()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.filePath(
        QStringLiteral("notes"));
    QVERIFY(QDir().mkpath(root));
    writeFile(
        QDir(root).filePath(QStringLiteral("alpha.md")),
        "# Alpha\n\n[[Beta]]\n");
    writeFile(
        QDir(root).filePath(QStringLiteral("beta.md")),
        "# Beta\n");

    int checks = 0;
    const auto snapshot =
        Nebula::RelationshipGraph::Builder::build(
            {root},
            QDir(root).filePath(QStringLiteral("alpha.md")),
            2,
            80,
            [&checks] { return ++checks >= 2; });
    QVERIFY(checks >= 2);
    QVERIFY(snapshot.nodes.isEmpty());
    QCOMPARE(snapshot.scannedNotes, 0);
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
    QCOMPARE(activated.count(), 0);
    QTest::mouseDClick(
        view->viewport(), Qt::LeftButton,
        Qt::NoModifier, position);
    QCOMPARE(activated.count(), 1);
    QCOMPARE(
        QFileInfo(activated.takeFirst().at(0).toString())
            .canonicalFilePath(),
        QFileInfo(beta).canonicalFilePath());
}

void RelationshipGraphTest::dragsOnlyTheSelectedNode()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString root = directory.filePath(QStringLiteral("notes"));
    QVERIFY(QDir().mkpath(root));
    const QString alpha = root + QStringLiteral("/alpha.md");
    const QString beta = root + QStringLiteral("/beta.md");
    writeFile(alpha, "# Alpha\n\n[[Beta]]\n");
    writeFile(beta, "# Beta\n\n[[Alpha]]\n");

    Nebula::RelationshipGraph::GraphWidget widget;
    widget.resize(800, 600);
    widget.setRootPaths({root});
    widget.refresh(alpha);
    widget.show();
    QTest::qWait(30);

    auto* view = widget.findChild<QGraphicsView*>(
        QStringLiteral("RelationshipGraphView"));
    QVERIFY(view);
    QGraphicsItem* alphaItem = nullptr;
    QGraphicsItem* betaItem = nullptr;
    for (QGraphicsItem* item : view->scene()->items()) {
        const QString fileName =
            QFileInfo(item->data(0).toString()).fileName();
        if (fileName == QStringLiteral("alpha.md")) {
            alphaItem = item;
        } else if (fileName == QStringLiteral("beta.md")) {
            betaItem = item;
        }
    }
    QVERIFY(alphaItem);
    QVERIFY(betaItem);
    const QPointF alphaBefore = alphaItem->scenePos();
    const QPointF betaBefore = betaItem->scenePos();
    const QPointF start =
        alphaItem->sceneBoundingRect().center();
    QGraphicsSceneMouseEvent press(
        QEvent::GraphicsSceneMousePress);
    press.setScenePos(start);
    press.setPos(alphaItem->mapFromScene(start));
    press.setButton(Qt::LeftButton);
    press.setButtons(Qt::LeftButton);
    view->scene()->sendEvent(alphaItem, &press);

    const QPointF sceneDelta(70, 36);
    QGraphicsSceneMouseEvent move(
        QEvent::GraphicsSceneMouseMove);
    move.setScenePos(start + sceneDelta);
    move.setPos(alphaItem->mapFromScene(start + sceneDelta));
    move.setButtons(Qt::LeftButton);
    view->scene()->sendEvent(alphaItem, &move);

    QGraphicsSceneMouseEvent release(
        QEvent::GraphicsSceneMouseRelease);
    release.setScenePos(start + sceneDelta);
    release.setPos(alphaItem->mapFromScene(start + sceneDelta));
    release.setButton(Qt::LeftButton);
    view->scene()->sendEvent(alphaItem, &release);

    const QPointF alphaDelta =
        alphaItem->scenePos() - alphaBefore;
    const QPointF betaDelta =
        betaItem->scenePos() - betaBefore;
    QVERIFY(alphaDelta.manhattanLength() > 1.0);
    QVERIFY2(
        betaDelta.manhattanLength() < 0.1,
        qPrintable(
            QStringLiteral("alpha=(%1,%2), beta=(%3,%4)")
                .arg(alphaDelta.x())
                .arg(alphaDelta.y())
                .arg(betaDelta.x())
                .arg(betaDelta.y())));
}

void RelationshipGraphTest::pansCanvasFromEmptyArea()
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
    const QPoint start(12, 12);
    const QPoint end = start + QPoint(80, 50);
    QVERIFY(!view->itemAt(start));
    const QPointF sceneBefore = view->mapToScene(start);
    QMouseEvent press(
        QEvent::MouseButtonPress, QPointF(start),
        Qt::LeftButton, Qt::LeftButton,
        Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &press);
    QMouseEvent move(
        QEvent::MouseMove, QPointF(end),
        Qt::NoButton, Qt::LeftButton,
        Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &move);
    QMouseEvent release(
        QEvent::MouseButtonRelease, QPointF(end),
        Qt::LeftButton, Qt::NoButton,
        Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &release);

    QVERIFY(
        QLineF(view->mapToScene(start), sceneBefore).length()
        > 1.0);
}

QTEST_MAIN(RelationshipGraphTest)

#include "tst_relationship_graph.moc"
