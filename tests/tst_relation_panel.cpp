#include <QtTest>

#include <QApplication>
#include <QContextMenuEvent>
#include <QPalette>
#include <QToolButton>
#include <QTreeWidget>
#include <QWheelEvent>

#include "links/LinkRelationsPanel.h"
#include "links/RelationGraphWidget.h"

class RelationPanelTest final : public QObject
{
    Q_OBJECT

private slots:
    void switchesListAndTopologyModes();
    void backlinkSingleClickDoesNothing();
    void topologyUsesConsistentClickSemantics();
    void topologyZoomAndMinimapPan();
    void topologyBackgroundContextControlsAllGroups();
};

void RelationPanelTest::switchesListAndTopologyModes()
{
    QPalette palette = QApplication::palette();
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#f4f5f7")));
    palette.setColor(QPalette::Base, Qt::white);
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#20242b")));
    palette.setColor(
        QPalette::WindowText, QColor(QStringLiteral("#20242b")));
    palette.setColor(
        QPalette::Highlight, QColor(QStringLiteral("#4197f8")));
    QApplication::setPalette(palette);

    MarkdownRelationsResult result;
    result.currentPath = QStringLiteral("/tmp/current.md");
    result.currentTitle = QStringLiteral("当前文档");
    for (int index = 1; index <= 3; ++index) {
        MarkdownRelationEntry entry;
        entry.sourcePath = result.currentPath;
        entry.targetPath =
            QStringLiteral("/tmp/target-%1.md").arg(index);
        entry.notePath = entry.targetPath;
        entry.title =
            QStringLiteral("目标笔记 %1").arg(index);
        entry.label = entry.title;
        entry.line = index + 2;
        MarkdownRelationReference reference;
        reference.sourcePath = entry.sourcePath;
        reference.targetPath = entry.targetPath;
        reference.label = entry.label;
        reference.line = entry.line;
        entry.references.append(reference);
        if (index == 1) {
            MarkdownRelationReference second = reference;
            second.line = 12;
            second.fragment = QStringLiteral("Details");
            entry.references.append(second);
            entry.occurrences = 2;
        }
        result.outlinks.append(entry);
    }
    MarkdownRelationEntry unresolved;
    unresolved.title = QStringLiteral("Missing Note");
    unresolved.label = unresolved.title;
    unresolved.resolved = false;
    unresolved.references.append(MarkdownRelationReference{
        QStringLiteral("/tmp/current.md"),
        QString(),
        unresolved.title,
        QString(),
        15,
        false,
        true
    });
    result.outlinks.append(unresolved);

    LinkRelationsPanel panel(
        LinkRelationsPanel::Direction::Outlinks);
    panel.resize(460, 520);
    panel.setRelations(result);
    panel.show();

    auto* tree = panel.findChild<QTreeWidget*>(
        QStringLiteral("RelationDrawerTree"));
    auto* graph = panel.findChild<RelationGraphWidget*>(
        QStringLiteral("RelationTopologyView"));
    auto* graphButton = panel.findChild<QToolButton*>(
        QStringLiteral("RelationGraphModeButton"));
    auto* listButton = panel.findChild<QToolButton*>(
        QStringLiteral("RelationListModeButton"));
    QVERIFY(tree);
    QVERIFY(graph);
    QVERIFY(graphButton);
    QVERIFY(listButton);
    QVERIFY(!panel.findChild<QToolButton*>(
        QStringLiteral("RelationCollapseButton")));
    QVERIFY(!panel.findChild<QToolButton*>(
        QStringLiteral("RelationExpandButton")));
    QVERIFY(listButton->text().isEmpty());
    QVERIFY(graphButton->text().isEmpty());
    QVERIFY(!tree->alternatingRowColors());
    QCOMPARE(tree->topLevelItemCount(), 4);
    QCOMPARE(tree->topLevelItem(0)->childCount(), 2);
    QCOMPARE(
        tree->topLevelItem(0)->text(0),
        QStringLiteral("目标笔记 1  ×2"));
    QVERIFY(!tree->topLevelItem(0)->icon(0).isNull());
    QVERIFY(!tree->topLevelItem(0)->isExpanded());

    graphButton->click();
    QTRY_VERIFY_WITH_TIMEOUT(graph->isVisible(), 1000);
    const QString screenshotPath =
        qEnvironmentVariable("NEBULA_RELATION_SCREENSHOT");
    if (!screenshotPath.isEmpty()) {
        QTest::qWait(120);
        panel.grab().save(screenshotPath);
    }
    QVERIFY(graphButton->isChecked());
    QVERIFY(!listButton->isChecked());

    listButton->click();
    QTRY_VERIFY_WITH_TIMEOUT(tree->isVisible(), 1000);
    QTreeWidgetItem* firstDrawer = tree->topLevelItem(0);
    firstDrawer->setExpanded(true);
    QTreeWidgetItem* firstOccurrence = firstDrawer->child(0);
    const QRect occurrenceRect =
        tree->visualItemRect(firstOccurrence);
    QVERIFY(occurrenceRect.isValid());
    QSignalSpy referenceSpy(
        &panel, &LinkRelationsPanel::referenceActivated);
    QTest::mouseClick(
        tree->viewport(), Qt::LeftButton, Qt::NoModifier,
        occurrenceRect.center());
    QTest::qWait(QApplication::doubleClickInterval() + 40);
    QCOMPARE(referenceSpy.count(), 1);
    QCOMPARE(
        referenceSpy.first().at(0).toString(),
        QStringLiteral("/tmp/target-1.md"));
    QTreeWidgetItem* unresolvedOccurrence =
        tree->topLevelItem(3)->child(0);
    tree->scrollToItem(unresolvedOccurrence);
    QTest::qWait(20);
    const QRect unresolvedRect =
        tree->visualItemRect(unresolvedOccurrence);
    QVERIFY(
        tree->viewport()->rect().intersects(unresolvedRect));
    QTest::mouseClick(
        tree->viewport(), Qt::LeftButton, Qt::NoModifier,
        unresolvedRect.center());
    QTest::qWait(QApplication::doubleClickInterval() + 40);
    QCOMPARE(referenceSpy.count(), 2);
    QVERIFY(
        referenceSpy.at(1).at(0).toString().isEmpty());
    QCOMPARE(referenceSpy.at(1).at(2).toInt(), 15);

    QSignalSpy fileSpy(
        &panel, &LinkRelationsPanel::fileOpenRequested);
    tree->setCurrentItem(firstOccurrence);
    QTest::mouseDClick(
        tree->viewport(), Qt::LeftButton, Qt::NoModifier,
        occurrenceRect.center());
    QTest::qWait(QApplication::doubleClickInterval() + 40);
    QCOMPARE(fileSpy.count(), 1);
    QCOMPARE(referenceSpy.count(), 2);

}

void RelationPanelTest::backlinkSingleClickDoesNothing()
{
    MarkdownRelationsResult result;
    result.currentPath = QStringLiteral("/tmp/current.md");
    result.currentTitle = QStringLiteral("当前文档");
    MarkdownRelationEntry entry;
    entry.sourcePath = QStringLiteral("/tmp/source.md");
    entry.targetPath = result.currentPath;
    entry.notePath = entry.sourcePath;
    entry.title = QStringLiteral("来源笔记");
    entry.label = QStringLiteral("当前文档");
    entry.line = 7;
    entry.references.append(MarkdownRelationReference{
        entry.sourcePath,
        entry.targetPath,
        entry.label,
        QString(),
        7,
        true,
        false
    });
    result.backlinks.append(entry);

    LinkRelationsPanel panel(
        LinkRelationsPanel::Direction::Backlinks);
    panel.resize(460, 360);
    panel.setRelations(result);
    panel.show();
    auto* tree = panel.findChild<QTreeWidget*>(
        QStringLiteral("RelationDrawerTree"));
    QVERIFY(tree);
    tree->expandAll();
    QTreeWidgetItem* occurrence =
        tree->topLevelItem(0)->child(0);
    const QPoint position =
        tree->visualItemRect(occurrence).center();

    QSignalSpy referenceSpy(
        &panel, &LinkRelationsPanel::referenceActivated);
    QSignalSpy fileSpy(
        &panel, &LinkRelationsPanel::fileOpenRequested);
    QTest::mouseClick(
        tree->viewport(), Qt::LeftButton, Qt::NoModifier,
        position);
    QTest::qWait(QApplication::doubleClickInterval() + 40);
    QCOMPARE(referenceSpy.count(), 0);
    QCOMPARE(fileSpy.count(), 0);

    QTest::mouseDClick(
        tree->viewport(), Qt::LeftButton, Qt::NoModifier,
        position);
    QTest::qWait(40);
    QCOMPARE(fileSpy.count(), 1);
    QCOMPARE(
        fileSpy.first().at(0).toString(),
        QStringLiteral("/tmp/source.md"));
}

void RelationPanelTest::topologyUsesConsistentClickSemantics()
{
    MarkdownRelationEntry entry;
    entry.sourcePath = QStringLiteral("/tmp/source.md");
    entry.targetPath = QStringLiteral("/tmp/target.md");
    entry.notePath = entry.targetPath;
    entry.title = QStringLiteral("关联笔记");
    entry.label = entry.title;
    entry.line = 4;
    MarkdownRelationReference secondReference;
    secondReference.sourcePath = entry.sourcePath;
    secondReference.targetPath = entry.targetPath;
    secondReference.label = QStringLiteral("第二次链接");
    secondReference.fragment = QStringLiteral("Details");
    secondReference.line = 18;
    entry.references.append(MarkdownRelationReference{
        entry.sourcePath,
        entry.targetPath,
        entry.label,
        QString(),
        entry.line,
        true,
        true
    });
    entry.references.append(secondReference);

    const QVector<RelationGraphWidget::Direction> directions{
        RelationGraphWidget::Direction::Backlinks,
        RelationGraphWidget::Direction::Outlinks
    };
    for (const RelationGraphWidget::Direction direction : directions) {
        RelationGraphWidget graph;
        graph.resize(600, 400);
        graph.setDirection(direction);
        graph.setData(
            QStringLiteral("当前文档"),
            QVector<MarkdownRelationEntry>{entry});
        graph.show();
        QTest::qWait(20);

        const int groupX =
            direction == RelationGraphWidget::Direction::Backlinks
            ? 150 : 450;
        const QPoint headerPosition(groupX, 143);
        const QPoint firstChildPosition(groupX, 204);
        const QPoint togglePosition(groupX + 120, 143);
        QSignalSpy activatedSpy(
            &graph, &RelationGraphWidget::noteActivated);
        QSignalSpy contextSpy(
            &graph, &RelationGraphWidget::noteContextRequested);
        QSignalSpy expansionSpy(
            &graph,
            &RelationGraphWidget::groupExpansionChanged);

        QTest::mouseClick(
            &graph, Qt::LeftButton, Qt::NoModifier,
            firstChildPosition);
        QTest::qWait(QApplication::doubleClickInterval() + 40);
        QCOMPARE(activatedSpy.count(), 0);

        QTest::mouseDClick(
            &graph, Qt::LeftButton, Qt::NoModifier,
            firstChildPosition);
        QTest::qWait(40);
        QCOMPARE(activatedSpy.count(), 1);
        QCOMPARE(
            activatedSpy.first().at(0).toString(),
            entry.notePath);

        QContextMenuEvent contextEvent(
            QContextMenuEvent::Mouse,
            headerPosition,
            graph.mapToGlobal(headerPosition));
        QApplication::sendEvent(&graph, &contextEvent);
        QCOMPARE(contextSpy.count(), 1);
        QCOMPARE(
            contextSpy.first().at(0).toString(),
            entry.notePath);

        QTest::mouseClick(
            &graph, Qt::LeftButton, Qt::NoModifier,
            togglePosition);
        QCOMPARE(expansionSpy.count(), 1);
        QVERIFY(
            !expansionSpy.first().at(1).toBool());
        QTest::qWait(20);

        QTest::mouseClick(
            &graph, Qt::LeftButton, Qt::NoModifier,
            QPoint(groupX + 120, 200));
        QCOMPARE(expansionSpy.count(), 2);
        QVERIFY(
            expansionSpy.at(1).at(1).toBool());
    }
}

void RelationPanelTest::topologyZoomAndMinimapPan()
{
    QVector<MarkdownRelationEntry> entries;
    for (int index = 0; index < 7; ++index) {
        MarkdownRelationEntry entry;
        entry.sourcePath = QStringLiteral("/tmp/source.md");
        entry.targetPath =
            QStringLiteral("/tmp/target-%1.md").arg(index);
        entry.notePath = entry.targetPath;
        entry.title =
            QStringLiteral("关联笔记 %1").arg(index + 1);
        entry.label = entry.title;
        entry.line = index + 1;
        entry.references.append(MarkdownRelationReference{
            entry.sourcePath,
            entry.targetPath,
            entry.label,
            QString(),
            entry.line,
            true,
            true
        });
        entries.append(entry);
    }

    RelationGraphWidget graph;
    graph.resize(600, 400);
    graph.setData(QStringLiteral("当前文档"), entries);
    graph.show();
    QTest::qWait(30);

    QVERIFY(graph.isMinimapVisible());
    QSignalSpy zoomSpy(
        &graph, &RelationGraphWidget::zoomChanged);
    const qreal initialZoom = graph.zoomFactor();
    const QPoint zoomPosition(300, 200);
    QWheelEvent zoomEvent(
        QPointF(zoomPosition),
        QPointF(graph.mapToGlobal(zoomPosition)),
        QPoint(),
        QPoint(0, 120),
        Qt::NoButton,
        Qt::NoModifier,
        Qt::NoScrollPhase,
        false);
    QApplication::sendEvent(&graph, &zoomEvent);
    QCOMPARE(zoomSpy.count(), 1);
    QVERIFY(graph.zoomFactor() > initialZoom);

    const QRectF minimap = graph.minimapRect();
    QVERIFY(minimap.isValid());
    QCOMPARE(minimap.left(), 12.0);
    QCOMPARE(minimap.top(), 12.0);
    const QPoint target(
        qRound(minimap.center().x()),
        qRound(minimap.bottom() - 9));
    const QRectF before = graph.viewportWorldRect();
    QTest::mousePress(
        &graph, Qt::LeftButton, Qt::NoModifier, target);
    const QRectF afterClick = graph.viewportWorldRect();
    QVERIFY(
        afterClick.center().y() > before.center().y());

    const QPoint dragEnd(
        target.x(), target.y() - 24);
    QMouseEvent dragEvent(
        QEvent::MouseMove,
        QPointF(dragEnd),
        Qt::NoButton,
        Qt::LeftButton,
        Qt::NoModifier);
    QApplication::sendEvent(&graph, &dragEvent);
    QTest::mouseRelease(
        &graph, Qt::LeftButton, Qt::NoModifier, dragEnd);
    QVERIFY(
        graph.viewportWorldRect().center().y()
        < afterClick.center().y());
}

void RelationPanelTest::topologyBackgroundContextControlsAllGroups()
{
    QVector<MarkdownRelationEntry> entries;
    for (int index = 0; index < 2; ++index) {
        MarkdownRelationEntry entry;
        entry.sourcePath = QStringLiteral("/tmp/source.md");
        entry.targetPath =
            QStringLiteral("/tmp/context-%1.md").arg(index);
        entry.notePath = entry.targetPath;
        entry.title =
            QStringLiteral("上下文笔记 %1").arg(index + 1);
        entry.label = entry.title;
        entry.line = index + 1;
        entry.references.append(MarkdownRelationReference{
            entry.sourcePath,
            entry.targetPath,
            entry.label,
            QString(),
            entry.line,
            true,
            true
        });
        entries.append(entry);
    }

    RelationGraphWidget graph;
    graph.resize(600, 400);
    graph.setData(QStringLiteral("当前文档"), entries);
    graph.show();
    QTest::qWait(20);

    QSignalSpy contextSpy(
        &graph,
        &RelationGraphWidget::backgroundContextRequested);
    const QPoint blankPosition(30, 350);
    QContextMenuEvent contextEvent(
        QContextMenuEvent::Mouse,
        blankPosition,
        graph.mapToGlobal(blankPosition));
    QApplication::sendEvent(&graph, &contextEvent);
    QCOMPARE(contextSpy.count(), 1);

    QSignalSpy expansionSpy(
        &graph,
        &RelationGraphWidget::groupExpansionChanged);
    graph.setAllGroupsExpanded(false);
    QCOMPARE(expansionSpy.count(), 2);
    for (int index = 0; index < expansionSpy.count(); ++index) {
        QVERIFY(!expansionSpy.at(index).at(1).toBool());
    }

    graph.setAllGroupsExpanded(true);
    QCOMPARE(expansionSpy.count(), 4);
    for (int index = 2; index < expansionSpy.count(); ++index) {
        QVERIFY(expansionSpy.at(index).at(1).toBool());
    }
}

QTEST_MAIN(RelationPanelTest)

#include "tst_relation_panel.moc"
