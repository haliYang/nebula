#include "SafeMarkdownWebPage.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QUrl>

bool SafeMarkdownWebPage::acceptNavigationRequest(
    const QUrl& url,
    NavigationType type,
    bool isMainFrame)
{
    const QString scheme = url.scheme().toLower();
    const bool browserDocument =
        m_mode == PreviewNavigationMode::HtmlDocument
        || m_mode == PreviewNavigationMode::PdfDocument;
    if (browserDocument) {
        if (scheme == QStringLiteral("http")
            || scheme == QStringLiteral("https")) {
            return true;
        }
        if (scheme == QStringLiteral("about")
            || scheme == QStringLiteral("data")
            || scheme == QStringLiteral("blob")
            || scheme == QStringLiteral("qrc")) {
            return true;
        }
        if (m_mode == PreviewNavigationMode::PdfDocument
            && (scheme == QStringLiteral("chrome-extension")
                || scheme == QStringLiteral("chrome"))) {
            return true;
        }
        if (url.isLocalFile()) {
            const QFileInfo target(url.toLocalFile());
            const QFileInfo root(m_allowedRoot.toLocalFile());
            const QString targetPath =
                target.canonicalFilePath().isEmpty()
                ? QDir::cleanPath(target.absoluteFilePath())
                : target.canonicalFilePath();
            const QString rootPath =
                root.canonicalFilePath().isEmpty()
                ? QDir::cleanPath(root.absoluteFilePath())
                : root.canonicalFilePath();
            const QString prefix =
                rootPath.endsWith(QLatin1Char('/'))
                ? rootPath
                : rootPath + QLatin1Char('/');
#ifdef Q_OS_WIN
            const Qt::CaseSensitivity sensitivity =
                Qt::CaseInsensitive;
#else
            const Qt::CaseSensitivity sensitivity =
                Qt::CaseSensitive;
#endif
            return targetPath.compare(rootPath, sensitivity) == 0
                || targetPath.startsWith(prefix, sensitivity);
        }
        return !isMainFrame;
    }

    if (type == NavigationTypeLinkClicked) {
        if (scheme == QStringLiteral("http")
            || scheme == QStringLiteral("https")) {
            QDesktopServices::openUrl(url);
        } else {
            emit linkActivated(url);
        }
        return false;
    }
    return scheme == QStringLiteral("about")
        || scheme == QStringLiteral("data");
}

void SafeMarkdownWebPage::setNavigationMode(
    PreviewNavigationMode mode)
{
    m_mode = mode;
}

void SafeMarkdownWebPage::setAllowedRoot(const QUrl& root)
{
    m_allowedRoot = root;
}
