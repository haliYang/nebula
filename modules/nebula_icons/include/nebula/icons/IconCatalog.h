#pragma once

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QPixmap>
#include <QRectF>
#include <QString>
#include <QVector>

class QPainter;

namespace Nebula::Icons {

struct IconInfo {
    QString name;
    QString displayName;
    quint32 codepoint = 0;
    int designSize = 0;

    QString glyph() const;
};

/// Registers the bundled icon font. Call after QGuiApplication is created.
bool initialize();
bool isAvailable();

const QVector<IconInfo>& catalog();

/// Resolves an upstream catalog name, such as ic_fluent_add_20_regular.
QString glyph(const QString& name);

/// Snaps a requested size to the nearest supported optical icon size.
int snapPixelSize(int requestedPixelSize);

/// Resolves a glyph or catalog name to the closest optical size variant.
QString glyphForSize(const QString& glyphOrName, int pixelSize);

QFont font(int pixelSize);

QPixmap pixmap(const QString& glyphOrName,
               int pixelSize,
               const QColor& color,
               qreal devicePixelRatio = 1.0);

QIcon icon(const QString& glyphOrName,
           int pixelSize,
           const QColor& color);

void paintGlyph(QPainter& painter,
                const QRectF& targetRect,
                const QString& glyphOrName,
                int pixelSize,
                Qt::Alignment alignment = Qt::AlignCenter);

} // namespace Nebula::Icons
