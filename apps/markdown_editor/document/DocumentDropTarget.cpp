#include "DocumentDropTarget.h"

#include "DocumentTypes.h"

#include <QFileInfo>
#include <QMimeData>
#include <QUrl>

QStringList DocumentDropTarget::supportedFilePaths(
    const QMimeData* mimeData)
{
    QStringList filePaths;
    if (!mimeData || !mimeData->hasUrls()) {
        return filePaths;
    }

    for (const QUrl& url : mimeData->urls()) {
        if (!url.isLocalFile()) {
            continue;
        }
        const QFileInfo fileInfo(url.toLocalFile());
        if (DocumentTypes::isSupportedPath(
                fileInfo.absoluteFilePath())) {
            filePaths.append(fileInfo.absoluteFilePath());
        }
    }
    return filePaths;
}
