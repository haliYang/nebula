#include "nebula/icons/IconCatalog.h"

#include <QCoreApplication>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QRegularExpression>
#include <QStringView>
#include <QtMath>

#include <algorithm>
#include <utility>

namespace {

void initializeIconResource()
{
    static const bool registered = [] {
        Q_INIT_RESOURCE(nebula_icons);
        return true;
    }();
    Q_UNUSED(registered)
}

bool ensureIconFont()
{
    initializeIconResource();
    static bool loaded = false;
    if (loaded) {
        return true;
    }
    if (!qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        return false;
    }

    const int fontId = QFontDatabase::addApplicationFont(
        QStringLiteral(":/nebula/icons/FluentQtIcons.ttf"));
    if (fontId < 0) {
        qWarning("Nebula::Icons: cannot register bundled icon font");
        return false;
    }
    const QStringList families =
        QFontDatabase::applicationFontFamilies(fontId);
    for (const QString& family : families) {
        if (family.compare(QStringLiteral("FluentQt Icons"),
                           Qt::CaseInsensitive) == 0) {
            loaded = true;
            return true;
        }
    }
    qWarning("Nebula::Icons: bundled font registered unexpected families: %s",
             qPrintable(families.join(QStringLiteral(", "))));
    return false;
}

QString codepointGlyph(quint32 codepoint)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const char32_t value = static_cast<char32_t>(codepoint);
#else
    const uint value = codepoint;
#endif
    return QString::fromUcs4(&value, 1);
}

void configureTextRendering(QFont& font)
{
#ifdef Q_OS_WIN
    font.setHintingPreference(QFont::PreferNoHinting);
#else
    font.setHintingPreference(QFont::PreferVerticalHinting);
#endif
    font.setStyleStrategy(QFont::StyleStrategy(
        QFont::PreferQuality | QFont::PreferAntialias
        | QFont::NoSubpixelAntialias));
}

QString humanizeName(QString value)
{
    value.replace(QLatin1Char('_'), QLatin1Char(' '));
    bool capitalize = true;
    for (int index = 0; index < value.size(); ++index) {
        if (value.at(index).isSpace()) {
            capitalize = true;
        } else if (capitalize) {
            value[index] = value.at(index).toUpper();
            capitalize = false;
        }
    }
    return value;
}

const QRegularExpression& iconNamePattern()
{
    static const QRegularExpression pattern(
        QStringLiteral("^(ic_fluent_.+)_([0-9]+)_regular$"));
    return pattern;
}

QVector<Nebula::Icons::IconInfo> loadCatalog()
{
    initializeIconResource();
    QFile file(QStringLiteral(":/nebula/icons/FluentQtIcons.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning("Nebula::Icons: cannot open icon catalog");
        return {};
    }

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        qWarning("Nebula::Icons: invalid icon catalog: %s",
                 qPrintable(parseError.errorString()));
        return {};
    }

    const QJsonObject object = document.object();
    QVector<Nebula::Icons::IconInfo> result;
    result.reserve(object.size());
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        Nebula::Icons::IconInfo info;
        info.name = it.key();
        info.codepoint = static_cast<quint32>(it.value().toDouble());
        const QRegularExpressionMatch match =
            iconNamePattern().match(info.name);
        if (match.hasMatch()) {
            QString family = match.captured(1);
            family.remove(QStringLiteral("ic_fluent_"));
            info.displayName = humanizeName(family);
            info.designSize = match.captured(2).toInt();
        } else {
            info.displayName = humanizeName(info.name);
        }
        result.append(std::move(info));
    }
    std::sort(
        result.begin(), result.end(),
        [](const Nebula::Icons::IconInfo& left,
           const Nebula::Icons::IconInfo& right) {
            const int nameOrder = QString::compare(
                left.displayName, right.displayName, Qt::CaseInsensitive);
            return nameOrder == 0
                ? left.designSize < right.designSize : nameOrder < 0;
        });
    return result;
}

struct Family {
    const char* name;
    int first;
    int count;
};

struct Variant {
    quint32 code;
    int size;
};

struct CodeFamily {
    quint32 code;
    int family;
};

#include "NebulaIconIndex.inc"

struct NamedMatch {
    const Family* family = nullptr;
    quint32 code = 0;
};

NamedMatch findName(QStringView name)
{
    const QLatin1String prefix("ic_fluent_");
    const QLatin1String suffix("_regular");
    if (!name.startsWith(prefix) || !name.endsWith(suffix)) {
        return {};
    }
    const auto stem = name.mid(
        prefix.size(), name.size() - prefix.size() - suffix.size());
    const qsizetype split = stem.lastIndexOf(QLatin1Char('_'));
    if (split <= 0) {
        return {};
    }
    const auto number = stem.mid(split + 1);
    if (number.isEmpty() || number.size() > 3
        || number.front() == QLatin1Char('0')) {
        return {};
    }
    int size = 0;
    for (QChar character : number) {
        if (character < QLatin1Char('0')
            || character > QLatin1Char('9')) {
            return {};
        }
        size = size * 10 + character.unicode() - '0';
    }

    const auto key = stem.left(split);
    const auto* family = std::lower_bound(
        std::begin(families), std::end(families), key,
        [](const Family& item, QStringView value) {
            return value.compare(QLatin1String(item.name)) > 0;
        });
    if (family == std::end(families)
        || key.compare(QLatin1String(family->name)) != 0) {
        return {};
    }
    for (int index = family->first;
         index < family->first + family->count; ++index) {
        if (variants[index].size == size) {
            return {family, variants[index].code};
        }
    }
    return {};
}

const Family* familyForGlyph(const QString& glyph)
{
    quint32 codepoint = 0;
    if (glyph.size() == 1) {
        codepoint = glyph.front().unicode();
    } else if (glyph.size() == 2 && glyph.front().isHighSurrogate()
               && glyph.back().isLowSurrogate()) {
        codepoint = QChar::surrogateToUcs4(
            glyph.front(), glyph.back());
    } else {
        return nullptr;
    }

    const auto* match = std::lower_bound(
        std::begin(codeFamilies), std::end(codeFamilies), codepoint,
        [](const CodeFamily& item, quint32 value) {
            return item.code < value;
        });
    return match != std::end(codeFamilies)
            && match->code == codepoint
        ? &families[match->family] : nullptr;
}

} // namespace

namespace Nebula::Icons {

QString IconInfo::glyph() const
{
    return codepointGlyph(codepoint);
}

bool initialize()
{
    return ensureIconFont();
}

bool isAvailable()
{
    return ensureIconFont();
}

const QVector<IconInfo>& catalog()
{
    static const QVector<IconInfo> icons = loadCatalog();
    return icons;
}

QString glyph(const QString& name)
{
    const NamedMatch match = findName(name);
    return match.family ? codepointGlyph(match.code) : QString();
}

int snapPixelSize(int requestedPixelSize)
{
    static constexpr int kOpticalSizes[] = {
        12, 16, 20, 24, 28, 32, 40, 48, 64
    };
    if (requestedPixelSize <= 0) {
        return 16;
    }
    if (requestedPixelSize < 12) {
        return requestedPixelSize;
    }

    int best = kOpticalSizes[0];
    int bestDelta = qAbs(requestedPixelSize - best);
    for (int size : kOpticalSizes) {
        const int delta = qAbs(requestedPixelSize - size);
        if (delta < bestDelta || (delta == bestDelta && size > best)) {
            best = size;
            bestDelta = delta;
        }
    }
    return best;
}

QString glyphForSize(const QString& glyphOrName, int pixelSize)
{
    const NamedMatch named = findName(glyphOrName);
    const Family* family = named.family
        ? named.family : familyForGlyph(glyphOrName);
    if (!family || pixelSize <= 0) {
        return named.family ? codepointGlyph(named.code) : glyphOrName;
    }

    const int size = snapPixelSize(pixelSize);
    const Variant* best = &variants[family->first];
    for (int index = family->first + 1;
         index < family->first + family->count; ++index) {
        const Variant& candidate = variants[index];
        const int delta = qAbs(candidate.size - size);
        const int bestDelta = qAbs(best->size - size);
        if (delta < bestDelta
            || (delta == bestDelta && candidate.size > best->size)) {
            best = &candidate;
        }
    }
    return codepointGlyph(best->code);
}

QFont font(int pixelSize)
{
    QFont result(QStringLiteral("FluentQt Icons"));
    result.setPixelSize(snapPixelSize(pixelSize));
    configureTextRendering(result);
    ensureIconFont();
    return result;
}

QPixmap pixmap(
    const QString& glyphOrName,
    int pixelSize,
    const QColor& color,
    qreal devicePixelRatio)
{
    if (glyphOrName.isEmpty() || pixelSize <= 0 || !color.isValid()) {
        return {};
    }
    ensureIconFont();
    const qreal ratio = devicePixelRatio > 0.0
        ? devicePixelRatio : 1.0;
    QPixmap result(
        qCeil(pixelSize * ratio), qCeil(pixelSize * ratio));
    result.setDevicePixelRatio(ratio);
    result.fill(Qt::transparent);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(color);
    paintGlyph(
        painter, QRectF(0, 0, pixelSize, pixelSize),
        glyphOrName, pixelSize);
    painter.end();
    return result;
}

QIcon icon(
    const QString& glyphOrName,
    int pixelSize,
    const QColor& color)
{
    static QMutex cacheMutex;
    static QHash<QString, QIcon> cache;
    const QString cacheKey =
        QStringLiteral("%1|%2|%3")
            .arg(glyphOrName)
            .arg(pixelSize)
            .arg(
                color.rgba(), 8, 16,
                QLatin1Char('0'));
    {
        const QMutexLocker locker(&cacheMutex);
        const auto cached = cache.constFind(cacheKey);
        if (cached != cache.cend()) {
            return cached.value();
        }
    }

    QIcon result;
    const int size = qMax(1, pixelSize);
    for (qreal ratio : {1.0, 1.25, 1.5, 2.0}) {
        result.addPixmap(
            pixmap(glyphOrName, size, color, ratio),
            QIcon::Normal);
    }

    QColor disabled = color;
    disabled.setAlphaF(color.alphaF() * 0.42);
    result.addPixmap(
        pixmap(glyphOrName, size, disabled, 1.0),
        QIcon::Disabled);
    const QMutexLocker locker(&cacheMutex);
    cache.insert(cacheKey, result);
    return result;
}

void paintGlyph(
    QPainter& painter,
    const QRectF& targetRect,
    const QString& glyphOrName,
    int pixelSize,
    Qt::Alignment alignment)
{
    if (glyphOrName.isEmpty() || targetRect.isEmpty() || pixelSize <= 0) {
        return;
    }
    const QString painted = glyphForSize(glyphOrName, pixelSize);
    const QFont previousFont = painter.font();
    painter.setFont(font(pixelSize));
    painter.drawText(targetRect, alignment, painted);
    painter.setFont(previousFont);
}

} // namespace Nebula::Icons
