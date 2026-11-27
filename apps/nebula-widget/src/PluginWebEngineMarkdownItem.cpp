#include "PluginWebEngineMarkdownItem.h"
#include "nebula/markdown/MarkdownGraphicsRuntime.h"
#include "nebula/theme/widget/DesignThemeManager.h"
#include <QApplication>
#include <QGraphicsView>
#include <QScrollBar>
#include <QtMath>
PluginWebEngineMarkdownItem::PluginWebEngineMarkdownItem(QGraphicsItem* parent)
    : MarkdownDisplayItem(parent)
{
    m_view = MarkdownGraphicsRuntime::instance()->createView(this, this);
    applyTheme();
}
PluginWebEngineMarkdownItem::~PluginWebEngineMarkdownItem()
{
    if (m_view) {
        if (QGraphicsItem* item = m_view->graphicsItem()) {
            item->setParentItem(nullptr);
        }
        MarkdownGraphicsRuntime::instance()->destroyView(m_view);
    }
}
QRectF PluginWebEngineMarkdownItem::boundingRect() const { return QRectF(0,0,m_width,m_height); }
void PluginWebEngineMarkdownItem::setMarkdown(const QString& markdown,qreal width,bool muted)
{
    m_width=qMax<qreal>(80,width);
    if(m_view) m_view->setMarkdown(markdown,m_width,muted);
}
void PluginWebEngineMarkdownItem::setSurfaceColor(const QColor& color)
{ if(m_view) m_view->setSurfaceColor(color); }
qreal PluginWebEngineMarkdownItem::contentHeight() const { return m_height; }
QString PluginWebEngineMarkdownItem::plainText() const { return m_view?m_view->plainText():QString(); }
void PluginWebEngineMarkdownItem::applyTheme()
{
    if(!m_view) return;
    DesignThemeManager* t=DesignThemeManager::instance();
    Nebula::Plugin::MarkdownWidgetTheme theme;
    theme.text=t->color("appText"); theme.title=t->color("appText");
    theme.muted=t->color("appTextMuted"); theme.accent=t->color("appAccent");
    theme.border=t->color("appBorderStrong"); theme.codeBackground=t->color("appCodeSurface");
    theme.codeText=t->color("appCodeText"); theme.success=t->color("appSuccess");
    theme.error=t->color("appError"); theme.familySans=t->stringValue("typography.familySans");
    theme.familyMono=t->stringValue("typography.familyMono"); theme.bodySize=t->stringValue("typography.sizeBody");
    theme.smallSize=t->stringValue("typography.sizeSmall"); theme.codeSize=t->stringValue("typography.sizeCode");
    theme.titleSize=t->stringValue("typography.sizeTitle"); theme.smallRadius=t->stringValue("dimension.radiusSmall");
    m_view->setTheme(theme);
}
void PluginWebEngineMarkdownItem::markdownViewHeightChanged(qreal height)
{
    if(qFuzzyCompare(m_height,height)) return;
    prepareGeometryChange(); m_height=height; emit contentHeightChanged();
}
bool PluginWebEngineMarkdownItem::markdownViewScrollRequested(int angleY,int pixelY)
{
    if(!scene()||scene()->views().isEmpty()) return false;
    QGraphicsView* view=scene()->views().first(); QScrollBar* bar=view->verticalScrollBar();
    if(!bar) return false;
    int distance=angleY ? qRound(angleY/120.0*qMax(3,QApplication::wheelScrollLines())*qMax(8,view->fontMetrics().lineSpacing())) : pixelY*2;
    if(!distance) return false;
    bar->setValue(bar->value()-distance); return true;
}

