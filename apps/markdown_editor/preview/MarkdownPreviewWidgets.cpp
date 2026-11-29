#include "MarkdownPreviewWidgets.h"

#include <QDesktopServices>
#include <QImage>
#include <QTextDocument>
#include <QUrl>

QVariant MarkdownPreviewBrowser::loadResource(
    int type, const QUrl& name)
{
    if (type == QTextDocument::ImageResource && name.isLocalFile()) {
        QImage image(name.toLocalFile());
        if (!image.isNull()) {
            const int availableWidth =
                qMax(120, viewport()->width() - 72);
            if (image.width() > availableWidth) {
                image = image.scaledToWidth(
                    availableWidth, Qt::SmoothTransformation);
            }
            return image;
        }
    }
    return QTextBrowser::loadResource(type, name);
}

bool SafeMarkdownWebPage::acceptNavigationRequest(
    const QUrl& url,
    NavigationType type,
    bool isMainFrame)
{
    Q_UNUSED(isMainFrame)
    if (type == NavigationTypeLinkClicked) {
        if (url.scheme() == QStringLiteral("http")
            || url.scheme() == QStringLiteral("https")) {
            QDesktopServices::openUrl(url);
        }
        return false;
    }
    return url.scheme() == QStringLiteral("about")
        || url.scheme() == QStringLiteral("data");
}
