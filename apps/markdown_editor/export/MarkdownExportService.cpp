#include "MarkdownExportService.h"
#include "WordDiagramPreparer.h"

#include "../preview/SafeMarkdownWebPage.h"
#include "../preview/PreviewDocumentBuilder.h"

#include <nebula/markdown/MarkdownRuntime.h>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QPageLayout>
#include <QPageSize>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QWebEnginePage>
#include <QWebEngineView>

#include <functional>
#include <memory>
#include <utility>

namespace {
QString inlineKaTeXStylesheet(QString html)
{
    static const QRegularExpression stylesheetLink(
        QStringLiteral("<link[^>]+katex\\.min\\.css[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    QFile stylesheet(QStringLiteral(":/webvendor/katex/katex.min.css"));
    if (!stylesheet.open(QIODevice::ReadOnly)) {
        return html;
    }
    QString css = QString::fromUtf8(stylesheet.readAll());
    QDirIterator fonts(
        QStringLiteral(":/webvendor/katex/fonts"),
        QDir::Files);
    while (fonts.hasNext()) {
        const QString path = fonts.next();
        QFile font(path);
        if (!font.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QFileInfo information(path);
        const QString data = QStringLiteral(
            "url(data:font/woff2;base64,%1)")
            .arg(QString::fromLatin1(
                font.readAll().toBase64(
                    QByteArray::Base64Encoding)));
        css.replace(
            QStringLiteral("url(fonts/%1)")
                .arg(information.fileName()),
            data);
    }
    return html.replace(
        stylesheetLink,
        QStringLiteral("<style>%1</style>").arg(css));
}

QString inlineLocalImages(QString html)
{
    static const QRegularExpression imageTag(
        QStringLiteral("<img\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression sourceAttribute(
        QStringLiteral("\\bsrc\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QHash<QString, QString> mimeTypes = {
        {QStringLiteral("bmp"), QStringLiteral("image/bmp")},
        {QStringLiteral("gif"), QStringLiteral("image/gif")},
        {QStringLiteral("ico"), QStringLiteral("image/x-icon")},
        {QStringLiteral("jpeg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("jpg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("png"), QStringLiteral("image/png")},
        {QStringLiteral("svg"), QStringLiteral("image/svg+xml")},
        {QStringLiteral("webp"), QStringLiteral("image/webp")}
    };

    QString result;
    int cursor = 0;
    auto matches = imageTag.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        result += html.mid(
            cursor, match.capturedStart() - cursor);
        cursor = match.capturedEnd();
        const QRegularExpressionMatch source =
            sourceAttribute.match(match.captured());
        if (!source.hasMatch()) {
            result += match.captured();
            continue;
        }
        const QUrl url(QUrl::fromPercentEncoding(
            source.captured(2).toUtf8()));
        if (!url.isLocalFile()) {
            result += match.captured();
            continue;
        }
        const QFileInfo information(url.toLocalFile());
        QFile image(information.absoluteFilePath());
        const QString mime =
            mimeTypes.value(information.suffix().toLower());
        if (mime.isEmpty() || !image.open(QIODevice::ReadOnly)) {
            result += match.captured();
            continue;
        }
        const QByteArray bytes = image.readAll();
        if (bytes.isEmpty()
            || bytes.size() > 32 * 1024 * 1024) {
            result += match.captured();
            continue;
        }
        QString tag = match.captured();
        tag.replace(
            source.captured(),
            QStringLiteral("src=\"data:%1;base64,%2\"")
                .arg(mime, QString::fromLatin1(
                    bytes.toBase64(
                        QByteArray::Base64Encoding))));
        result += tag;
    }
    result += html.mid(cursor);
    return result;
}
} // namespace

MarkdownExportService::MarkdownExportService(
    MarkdownRuntime* runtime,
    QWidget* uiParent,
    QObject* parent)
    : QObject(parent)
    , m_runtime(runtime)
    , m_uiParent(uiParent)
{
}

bool MarkdownExportService::exportHtml(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    const QString& path,
    const QColor& pageBackground)
{
    if (path.isEmpty()) {
        return false;
    }
    const QString html =
        m_runtime->renderHtml(markdown, options);
    renderPage(
        PreviewDocumentBuilder::webDocument(
            PreviewDocumentBuilder::injectHeadingAnchors(html)),
        options.baseUrl, pageBackground,
        [this, path](QWebEnginePage* page) {
            if (!page) {
                return;
            }
            const QString script = QStringLiteral(R"JS(
(function () {
    var root = document.documentElement.cloneNode(true);
    root.querySelectorAll("script").forEach(function (node) {
        node.remove();
    });
    root.querySelectorAll(".markdown-image-overlay,.mermaid-toolbar")
        .forEach(function (node) {
            node.remove();
        });
    root.querySelectorAll(".code-toolbar button").forEach(function (node) {
        node.remove();
    });
    root.querySelectorAll("button.task-checkbox").forEach(function (button) {
        var status = document.createElement("span");
        status.className = button.className;
        status.textContent = button.classList.contains("is-checked")
            ? "☑" : "☐";
        button.replaceWith(status);
    });
    return "<!DOCTYPE html>\n" + root.outerHTML;
})()
)JS");
            page->runJavaScript(
                script,
                [this, page, path](const QVariant& result) {
                    QString html = inlineLocalImages(
                        inlineKaTeXStylesheet(result.toString()));
                    QSaveFile file(path);
                    if (!file.open(QIODevice::WriteOnly)
                        || file.write(html.toUtf8()) < 0
                        || !file.commit()) {
                        emit failed(
                            path, tr("无法写入 HTML 文件。"));
                    } else {
                        emit completed(path);
                    }
                    if (QObject* parent = page->parent()) {
                        parent->deleteLater();
                    }
                });
        });
    return true;
}

bool MarkdownExportService::exportPdf(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    const QString& path,
    const QColor& pageBackground)
{
    if (path.isEmpty()) {
        return false;
    }
    const QString html =
        m_runtime->renderHtml(markdown, options);
    renderPage(
        PreviewDocumentBuilder::webDocument(
            PreviewDocumentBuilder::injectHeadingAnchors(html)),
        options.baseUrl, pageBackground,
        [this, path](QWebEnginePage* page) {
            if (!page) {
                return;
            }
            auto finished = std::make_shared<bool>(false);
            connect(page, &QWebEnginePage::pdfPrintingFinished,
                    this, [this, page, path, finished](
                        const QString&, bool success) {
                        if (*finished) {
                            return;
                        }
                        *finished = true;
                        if (success) {
                            emit completed(path);
                        } else {
                            emit failed(
                                path, tr("无法写入 PDF 文件。"));
                        }
                        if (QObject* parent = page->parent()) {
                            parent->deleteLater();
                        }
                    });
            const QPageLayout layout(
                QPageSize(QPageSize::A4),
                QPageLayout::Portrait,
                QMarginsF(12, 12, 12, 12),
                QPageLayout::Millimeter);
            page->printToPdf(path, layout);
        });
    return true;
}

bool MarkdownExportService::exportMermaidSvg(
    const QString& svg, const QString& path)
{
    if (svg.trimmed().isEmpty() || path.isEmpty()) {
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(svg.toUtf8()) < 0
        || !file.commit()) {
        emit failed(path, tr("无法写入 SVG 文件。"));
        return false;
    }
    emit completed(path);
    return true;
}

void MarkdownExportService::prepareMermaidDiagrams(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    std::function<void(
        const QList<PreparedMermaidDiagram>&,
        const QString&)> onReady)
{
    WordDiagramPreparer::prepare(
        m_runtime,
        markdown,
        options,
        m_uiParent,
        std::move(onReady));
}

QString MarkdownExportService::exportFilePath(
    const QString& currentFile, const QString& suffix)
{
    const QFileInfo source(currentFile);
    QString directory = source.absolutePath();
    if (directory.isEmpty()) {
        directory = QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation);
    }
    if (directory.isEmpty()) {
        directory = QDir::homePath();
    }
    QString baseName = source.completeBaseName();
    if (baseName.isEmpty()) {
        baseName = QStringLiteral("markdown-export");
    }
    return QDir(directory).filePath(
        baseName + QLatin1Char('.') + suffix);
}

void MarkdownExportService::renderPage(
    const QString& document,
    const QUrl& baseUrl,
    const QColor& background,
    std::function<void(QWebEnginePage*)> onReady,
    std::function<void(const QString&)> onError)
{
    auto* view = new QWebEngineView(m_uiParent);
    view->setAttribute(Qt::WA_DontShowOnScreen, true);
    view->resize(1240, 1800);
    view->setPage(new SafeMarkdownWebPage(view));
    view->page()->setBackgroundColor(background);
    view->setContextMenuPolicy(Qt::NoContextMenu);
    auto* poll = new QTimer(view);
    poll->setInterval(120);
    QPointer<QWebEngineView> guard(view);
    auto attempts = std::make_shared<int>(0);
    auto started = std::make_shared<bool>(false);

    connect(view, &QWebEngineView::loadFinished, this,
            [this, guard, poll, attempts, started, onReady, onError](bool ok) {
                if (!guard) {
                    return;
                }
                if (!ok) {
                    poll->stop();
                    guard->deleteLater();
                    const QString message = tr("导出页面加载失败。");
                    if (onError) {
                        onError(message);
                    } else {
                        emit failed(QString(), message);
                    }
                    return;
                }
                if (*started) {
                    return;
                }
                *started = true;
                poll->start();
                connect(poll, &QTimer::timeout, this,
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
                                    if (ready.toBool()
                                        || *attempts >= 60) {
                                        poll->stop();
                                        onReady(guard->page());
                                    }
                                });
                        });
            });
    view->show();
    view->setHtml(document, baseUrl);
}
