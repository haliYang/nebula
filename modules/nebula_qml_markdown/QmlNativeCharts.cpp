#include "QmlNativeCharts.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>

namespace {
qreal numericValue(const QJsonValue& value, bool* ok = nullptr)
{
    QJsonValue candidate = value;
    if (candidate.isArray()) {
        const QJsonArray array = candidate.toArray();
        candidate = array.isEmpty() ? QJsonValue() : array.first();
    } else if (candidate.isObject()) {
        candidate = candidate.toObject().value(QStringLiteral("value"));
    }
    if (candidate.isDouble()) {
        if (ok) {
            *ok = true;
        }
        return candidate.toDouble();
    }
    if (candidate.isString()) {
        bool converted = false;
        const qreal number =
            candidate.toString().toDouble(&converted);
        if (ok) {
            *ok = converted;
        }
        return converted ? number : 0;
    }
    if (ok) {
        *ok = false;
    }
    return 0;
}

QJsonArray axisData(const QJsonValue& axis)
{
    if (axis.isArray()) {
        const QJsonArray axes = axis.toArray();
        return axes.isEmpty()
            ? QJsonArray()
            : axes.first().toObject().value(QStringLiteral("data")).toArray();
    }
    return axis.toObject().value(QStringLiteral("data")).toArray();
}

QString titleText(const QJsonValue& title)
{
    if (title.isString()) {
        return title.toString();
    }
    if (title.isArray()) {
        const QJsonArray titles = title.toArray();
        return titles.isEmpty()
            ? QString()
            : titles.first().toObject().value(
                  QStringLiteral("text")).toString();
    }
    return title.toObject().value(QStringLiteral("text")).toString();
}
}

QVariantMap QmlNativeCharts::parse(
    const QString& language,
    const QString& source)
{
    const QString normalized = language.trimmed().toLower();
    if (normalized != QStringLiteral("echarts")
        && normalized != QStringLiteral("echart")) {
        return {};
    }

    QString json = source.trimmed();
    while (json.endsWith(QLatin1Char(';'))) {
        json.chop(1);
        json = json.trimmed();
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(
        json.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError
        || !document.isObject()) {
        return {};
    }

    const QJsonObject option = document.object();
    const QJsonArray series = option.value(
        QStringLiteral("series")).toArray();
    if (series.isEmpty()) {
        return {};
    }

    QVariantMap block;
    block.insert(QStringLiteral("type"), QStringLiteral("chart"));
    block.insert(
        QStringLiteral("chartTitle"),
        titleText(option.value(QStringLiteral("title"))));
    const int requestedHeight =
        qRound(numericValue(option.value(QStringLiteral("height"))));
    block.insert(
        QStringLiteral("chartHeight"),
        qBound(220, requestedHeight > 0 ? requestedHeight : 320, 560));

    const bool pie = series.first().toObject().value(
        QStringLiteral("type")).toString() == QStringLiteral("pie");
    if (pie) {
        QVariantList points;
        const QJsonArray data = series.first().toObject().value(
            QStringLiteral("data")).toArray();
        for (const QJsonValue& value : data) {
            const QJsonObject point = value.toObject();
            bool ok = false;
            const qreal amount = numericValue(
                point.value(QStringLiteral("value")), &ok);
            if (!ok || amount < 0) {
                continue;
            }
            QVariantMap pointMap;
            pointMap.insert(
                QStringLiteral("name"),
                point.value(QStringLiteral("name")).toString());
            pointMap.insert(QStringLiteral("value"), amount);
            points.append(pointMap);
        }
        if (points.isEmpty()) {
            return {};
        }
        QVariantMap pieSeries;
        pieSeries.insert(
            QStringLiteral("name"),
            series.first().toObject().value(
                QStringLiteral("name")).toString());
        pieSeries.insert(QStringLiteral("data"), points);
        block.insert(
            QStringLiteral("chartType"), QStringLiteral("pie"));
        block.insert(
            QStringLiteral("series"), QVariantList{pieSeries});
        return block;
    }

    QVariantList nativeSeries;
    int maximumPoints = 0;
    for (const QJsonValue& value : series) {
        const QJsonObject item = value.toObject();
        const QString type =
            item.value(QStringLiteral("type")).toString().toLower();
        if (type != QStringLiteral("bar")
            && type != QStringLiteral("line")) {
            continue;
        }
        QVariantList values;
        const QJsonArray data =
            item.value(QStringLiteral("data")).toArray();
        for (const QJsonValue& entry : data) {
            if (entry.isObject() && entry.toObject().contains(
                    QStringLiteral("value"))) {
                bool ok = false;
                const qreal number = numericValue(entry, &ok);
                values.append(ok ? number : 0);
            } else {
                bool ok = false;
                const qreal number = numericValue(entry, &ok);
                values.append(ok ? number : 0);
            }
        }
        if (values.isEmpty()) {
            continue;
        }
        maximumPoints = qMax(maximumPoints, values.size());
        QVariantMap native;
        native.insert(
            QStringLiteral("name"),
            item.value(QStringLiteral("name")).toString());
        native.insert(QStringLiteral("type"), type);
        native.insert(QStringLiteral("data"), values);
        nativeSeries.append(native);
    }
    if (nativeSeries.isEmpty()) {
        return {};
    }

    const QJsonArray xAxis =
        axisData(option.value(QStringLiteral("xAxis")));
    QVariantList categories;
    for (int index = 0; index < maximumPoints; ++index) {
        categories.append(
            index < xAxis.size()
                ? xAxis.at(index).toVariant()
                : QVariant(QString::number(index + 1)));
    }
    block.insert(
        QStringLiteral("chartType"), QStringLiteral("cartesian"));
    block.insert(QStringLiteral("categories"), categories);
    block.insert(QStringLiteral("series"), nativeSeries);
    return block;
}
