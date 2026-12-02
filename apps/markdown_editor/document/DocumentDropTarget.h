#pragma once

#include <QStringList>

class QMimeData;

namespace DocumentDropTarget {

QStringList supportedFilePaths(const QMimeData* mimeData);

} // namespace DocumentDropTarget
