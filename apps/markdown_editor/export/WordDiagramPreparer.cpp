#include "WordDiagramPreparer.h"

#include "../preview/PreviewDocumentBuilder.h"
#include "../preview/SafeMarkdownWebPage.h"

#include <nebula/markdown/MarkdownRuntime.h>

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QTimer>
#include <QTemporaryFile>
#include <QUrl>
#include <QVariant>
#include <QWebEnginePage>
#include <QWebEngineView>

#include <cmath>
#include <memory>

namespace {

bool rasterizeMermaidSvg(
    const QString& svg, QByteArray* output)
{
    if (svg.trimmed().isEmpty() || !output) {
        return false;
    }
    QSvgRenderer renderer(svg.toUtf8());
    if (!renderer.isValid()) {
        return false;
    }
    QSizeF natural = renderer.defaultSize();
    if (natural.width() <= 0.0 || natural.height() <= 0.0) {
        natural = renderer.viewBoxF().size();
    }
    if (natural.width() <= 0.0 || natural.height() <= 0.0) {
        return false;
    }

    qreal scale = qBound(
        2.0,
        960.0 / qMax(natural.width(), natural.height()),
        6.0);
    constexpr qreal maxDimension = 3200.0;
    constexpr qreal maxPixels = 12000000.0;
    scale = qMin(
        scale,
        maxDimension / qMax(natural.width(), natural.height()));
    const qreal scaledPixels =
        natural.width() * natural.height() * scale * scale;
    if (scaledPixels > maxPixels) {
        scale *= std::sqrt(maxPixels / scaledPixels);
    }
    const QSize pixels(
        qMax(1, qRound(natural.width() * scale)),
        qMax(1, qRound(natural.height() * scale)));
    QImage image(pixels, QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        return false;
    }
    image.fill(Qt::transparent);
    const int dotsPerMeter = qRound(scale * 96.0 * 39.3701);
    image.setDotsPerMeterX(dotsPerMeter);
    image.setDotsPerMeterY(dotsPerMeter);
    QPainter painter(&image);
    painter.setRenderHints(
        QPainter::Antialiasing | QPainter::TextAntialiasing);
    renderer.render(&painter, QRectF(image.rect()));
    painter.end();

    QBuffer buffer(output);
    return buffer.open(QIODevice::WriteOnly)
        && image.save(&buffer, "PNG");
}

} // namespace

namespace WordDiagramPreparer {

void prepare(
    MarkdownRuntime* runtime,
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    QWidget* uiParent,
    std::function<void(
        const QList<PreparedMermaidDiagram>&,
        const QString&)> onReady)
{
    static const QRegularExpression diagramFence(
        QStringLiteral(
            R"((?im)^ {0,3}(`{3,}|~{3,})[ \t]*)"
            R"((?:mermaid|graphviz|dot|plantuml|mindmap|flowchart)\b)"));
    if (!runtime || !diagramFence.match(markdown).hasMatch()) {
        onReady({}, {});
        return;
    }

    const QString html = runtime->renderHtml(markdown, options);
    const QString document = PreviewDocumentBuilder::webDocument(
        PreviewDocumentBuilder::injectHeadingAnchors(html));
    auto* view = new QWebEngineView(uiParent);
    view->setAttribute(Qt::WA_DontShowOnScreen, true);
    view->resize(1240, 1800);
    auto* page = new SafeMarkdownWebPage(view);
    auto* htmlFile = new QTemporaryFile(
        QDir::temp().filePath(
            QStringLiteral("nebula-word-diagram-XXXXXX.html")),
        view);
    if (!htmlFile->open()
        || htmlFile->write(document.toUtf8()) < 0) {
        view->deleteLater();
        onReady({}, QStringLiteral("无法创建 Mermaid 渲染页面。"));
        return;
    }
    htmlFile->close();
    page->setNavigationMode(PreviewNavigationMode::HtmlDocument);
    page->setAllowedRoot(
        QUrl::fromLocalFile(QFileInfo(htmlFile->fileName()).absolutePath()));
    view->setPage(page);
    view->page()->setBackgroundColor(Qt::white);
    view->setContextMenuPolicy(Qt::NoContextMenu);
    auto* poll = new QTimer(view);
    poll->setInterval(120);
    QPointer<QWebEngineView> guard(view);
    auto attempts = std::make_shared<int>(0);

    QObject::connect(
        poll,
        &QTimer::timeout,
        view,
        [guard, poll, attempts, onReady] {
            if (!guard || !guard->page()) {
                poll->stop();
                return;
            }
            guard->page()->runJavaScript(
                QStringLiteral(
                    "Boolean(window.nebulaRenderComplete)"),
                [guard, poll, attempts, onReady](
                    const QVariant& ready) {
                    if (!guard || !guard->page()) {
                        poll->stop();
                        return;
                    }
                    ++(*attempts);
                    if (!ready.toBool() && *attempts < 75) {
                        return;
                    }
                    poll->stop();
                    QWebEnginePage* page = guard->page();
                    const QString script = QStringLiteral(R"JS(
(function () {
    var diagrams = Array.from(
        document.querySelectorAll(".mermaid-diagram:not(.mermaid-error)")
    ).map(function (diagram) {
        var svg = diagram.querySelector("svg");
        if (!svg) {
            return null;
        }
        var clone = svg.cloneNode(true);
        if (!clone.getAttribute("xmlns")) {
            clone.setAttribute(
                "xmlns", "http://www.w3.org/2000/svg");
        }
        return {
            source: diagram.dataset.exportSource || "",
            svg: '<?xml version="1.0" encoding="UTF-8"?>\n'
                + clone.outerHTML
        };
    }).filter(Boolean);
    return {
        diagrams: diagrams
    };
})()
)JS");
                    QPointer<QWebEngineView> viewGuard = guard;
                    page->runJavaScript(
                        script,
                        [viewGuard, onReady](
                            const QVariant& value) {
                            const QVariantMap result = value.toMap();
                            QList<PreparedMermaidDiagram> diagrams;
                            const QVariantList entries = result.value(
                                QStringLiteral("diagrams")).toList();
                            diagrams.reserve(entries.size());
                            for (const QVariant& entry : entries) {
                                const QVariantMap item = entry.toMap();
                                const QString source = item.value(
                                    QStringLiteral("source")).toString();
                                const QString svg = item.value(
                                    QStringLiteral("svg")).toString();
                                QByteArray png;
                                if (!source.trimmed().isEmpty()
                                    && rasterizeMermaidSvg(svg, &png)) {
                                    diagrams.append({
                                        source,
                                        QString::fromLatin1(
                                            png.toBase64()),
                                    });
                                }
                            }
                            onReady(diagrams, {});
                            if (viewGuard) {
                                viewGuard->deleteLater();
                            }
                        });
                });
        });
    poll->start();
    view->show();
    view->setUrl(QUrl::fromLocalFile(htmlFile->fileName()));
}

} // namespace WordDiagramPreparer
