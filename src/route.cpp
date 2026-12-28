#include "route.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLocale>
#include <algorithm>
#include <cmath>

namespace {
constexpr const char *kAttribution = "Route data © OpenStreetMap contributors (ODbL)";
constexpr const char *kTollLabel = "Toll road on route — cost not included";
constexpr const char *kTollUnknown = "Distance on toll roads not reported";
constexpr const char *kFallback = "Fallback estimate — not a routed truck distance.";

bool finiteNumber(const QJsonValue &value, double &out) {
    if (!value.isDouble()) return false;
    const double number = value.toDouble();
    if (!std::isfinite(number)) return false;
    out = number;
    return true;
}

QString text(const QJsonObject &object, const char *key) {
    return object.value(QLatin1String(key)).toString();
}

bool boolValue(const QJsonObject &object, const char *key) {
    return object.value(QLatin1String(key)).toBool(false);
}

QVariantList boundedPoints(const QVariantList &finite) {
    if (finite.size() <= Route::kMaxMapPoints) return finite;
    QVariantList sampled;
    sampled.reserve(Route::kMaxMapPoints);
    const double step = static_cast<double>(finite.size() - 1)
        / static_cast<double>(Route::kMaxMapPoints - 1);
    const int last = static_cast<int>(finite.size() - 1);
    for (int index = 0; index < Route::kMaxMapPoints; ++index) {
        const int source = static_cast<int>(std::round(index * step));
        sampled.append(finite.at(std::clamp(source, 0, last)));
    }
    return sampled;
}
} // namespace

namespace Route {

QStringList supportedEquipment() {
    return {
        QStringLiteral("Box Truck"),
        QStringLiteral("Power Only"),
        QStringLiteral("Dry Van"),
        QStringLiteral("Reefer"),
        QStringLiteral("Flatbed"),
        QStringLiteral("Step Deck"),
        QStringLiteral("Hotshot"),
        QStringLiteral("Straight Truck"),
        QStringLiteral("Cargo Van"),
        QStringLiteral("Sprinter Van"),
    };
}

QString canonicalEquipment(const QString &equipment) {
    QString normalized = equipment.trimmed().toLower();
    normalized.replace(QLatin1Char('_'), QLatin1Char(' '));
    normalized.replace(QLatin1Char('-'), QLatin1Char(' '));
    normalized = normalized.simplified();
    if (normalized.isEmpty()) return {};
    for (const QString &name : supportedEquipment()) {
        if (name.toLower() == normalized) return name;
    }
    return {};
}

bool isSupportedEquipment(const QString &equipment) {
    return !canonicalEquipment(equipment).isEmpty();
}

QString routeEligibilityNote(const QString &origin, const QString &dest,
                             const QString &equipment) {
    if (!isSupportedEquipment(equipment)) {
        return QStringLiteral("Route estimate is not available for this load's equipment.");
    }
    if (origin.trimmed().isEmpty() || dest.trimmed().isEmpty()) {
        return QStringLiteral("Route estimate needs both origin and destination.");
    }
    return {};
}

bool parseRoute(const QByteArray &json, Result &out, QString &error) {
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        error = QStringLiteral("Invalid route document");
        return false;
    }
    const QJsonObject object = document.object();
    Result result;
    result.ok = object.value(QStringLiteral("ok")).toBool(false);
    if (!result.ok) {
        error = object.value(QStringLiteral("error")).toString(
            QStringLiteral("Route unavailable"));
        return false;
    }
    result.mode = text(object, "mode");
    // Accept the short "fallback" alias while keeping the API's canonical mode.
    if (result.mode == QLatin1String("fallback")) {
        result.mode = QStringLiteral("fallback_estimate");
    }
    result.origin = text(object, "origin");
    result.dest = text(object, "dest");
    result.equipment = text(object, "equipment");
    result.hasMiles = finiteNumber(object.value(QStringLiteral("miles")), result.miles);
    QJsonValue drive = object.value(QStringLiteral("driveMinutes"));
    if (!drive.isDouble()) drive = object.value(QStringLiteral("minutes"));
    if (drive.isDouble()) {
        const double minutes = drive.toDouble();
        if (std::isfinite(minutes) && minutes >= 0.0) {
            result.hasDriveMinutes = true;
            result.driveMinutes = static_cast<int>(minutes);
        }
    }
    result.hasTolls = boolValue(object, "hasTolls");
    result.hasTollMiles = finiteNumber(object.value(QStringLiteral("tollMiles")), result.tollMiles);
    if (!result.hasTollMiles) result.tollMiles = 0.0;

    const QJsonArray points = object.value(QStringLiteral("pointsXY")).toArray();
    QVariantList parsedPoints;
    for (const QJsonValue &pointValue : points) {
        const QJsonArray point = pointValue.toArray();
        if (point.size() < 2) continue;
        double x = 0.0;
        double y = 0.0;
        if (!finiteNumber(point.at(0), x) || !finiteNumber(point.at(1), y)) continue;
        QVariantList pointVariant;
        pointVariant << x << y;
        parsedPoints.append(QVariant::fromValue(pointVariant));
    }
    result.pointsXY = finitePoints(parsedPoints);

    QJsonObject profile = object.value(QStringLiteral("truckProfile")).toObject();
    const QJsonObject profileUsed = object.value(QStringLiteral("profileUsed")).toObject();
    if (profile.isEmpty() && !profileUsed.isEmpty()) {
        profile = QJsonObject();
        profile.insert(QStringLiteral("label"), profileUsed.value(QStringLiteral("equipment")));
        for (const char *key : {"lengthFt", "heightFt", "widthFt", "weightLb"}) {
            if (profileUsed.contains(QLatin1String(key))) {
                profile.insert(QLatin1String(key), profileUsed.value(QLatin1String(key)));
            }
        }
    }
    if (!profile.isEmpty()) {
        QVariantMap truck;
        for (const char *key : {"label", "description"}) {
            const QString value = profile.value(QLatin1String(key)).toString();
            if (!value.isEmpty()) truck.insert(QString::fromLatin1(key), value);
        }
        if (!truck.contains(QStringLiteral("description"))
            && truck.contains(QStringLiteral("label"))) {
            truck.insert(QStringLiteral("description"),
                         truck.value(QStringLiteral("label")).toString());
        }
        for (const char *key : {"lengthFt", "heightFt", "widthFt", "weightLb"}) {
            double number = 0.0;
            if (finiteNumber(profile.value(QLatin1String(key)), number)) {
                truck.insert(QString::fromLatin1(key), number);
            }
        }
        result.truckProfile = truck;
    }

    result.originApprox = boolValue(object, "originApprox");
    result.destApprox = boolValue(object, "destApprox");
    result.centroidFallback = boolValue(object, "centroidFallback");
    result.attribution = object.value(QStringLiteral("attribution")).toString();
    result.disclaimer = object.value(QStringLiteral("disclaimer")).toString();
    result.osmExtractDate = object.value(QStringLiteral("osmExtractDate")).toString();
    for (const QJsonValue &warning : object.value(QStringLiteral("warnings")).toArray()) {
        const QString value = warning.toString();
        if (!value.isEmpty()) result.warnings.append(value.left(200));
    }
    out = result;
    error.clear();
    return true;
}

bool parseRates(const QByteArray &json, Rates &out, QString &error) {
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        error = QStringLiteral("Invalid rates document");
        return false;
    }
    const QJsonObject object = document.object();
    Rates result;
    result.ok = object.value(QStringLiteral("ok")).toBool(false);
    if (!result.ok) {
        error = object.value(QStringLiteral("message")).toString(
            QStringLiteral("Observed rates unavailable"));
        return false;
    }
    result.n = object.value(QStringLiteral("n")).toInt(0);
    result.sufficient = object.value(QStringLiteral("sufficient")).toBool(false);
    result.hasMin = finiteNumber(object.value(QStringLiteral("min")), result.min);
    result.hasMedian = finiteNumber(object.value(QStringLiteral("median")), result.median);
    result.hasMax = finiteNumber(object.value(QStringLiteral("max")), result.max);
    if (object.value(QStringLiteral("rpm")).isObject()) {
        result.rpm = object.value(QStringLiteral("rpm")).toObject().toVariantMap();
    }
    const QJsonValue trendValue = object.value(QStringLiteral("trend"));
    if (trendValue.isArray()) {
        for (const QJsonValue &entryValue : trendValue.toArray()) {
            const QJsonObject entry = entryValue.toObject();
            const QString week = entry.value(QStringLiteral("week")).toString();
            double medianRate = 0.0;
            if (week.isEmpty()
                || !finiteNumber(entry.value(QStringLiteral("medianRate")), medianRate)) {
                continue;
            }
            QVariantMap item;
            item.insert(QStringLiteral("week"), week);
            item.insert(QStringLiteral("medianRate"), medianRate);
            result.trend.append(item);
        }
    }
    result.trendNote = object.value(QStringLiteral("trendNote")).toString();
    result.disclaimer = object.value(QStringLiteral("disclaimer")).toString();
    result.message = object.value(QStringLiteral("message")).toString();
    result.origin = object.value(QStringLiteral("origin")).toString();
    result.dest = object.value(QStringLiteral("dest")).toString();
    result.equipment = object.value(QStringLiteral("equipment")).toString();
    result.scope = object.value(QStringLiteral("scope")).toString();
    out = result;
    error.clear();
    return true;
}

QVariantMap routeVariant(const Result &result) {
    QVariantMap map;
    map.insert(QStringLiteral("ok"), result.ok);
    map.insert(QStringLiteral("mode"), result.mode);
    map.insert(QStringLiteral("origin"), result.origin);
    map.insert(QStringLiteral("dest"), result.dest);
    map.insert(QStringLiteral("equipment"), result.equipment);
    map.insert(QStringLiteral("hasMiles"), result.hasMiles);
    map.insert(QStringLiteral("miles"), result.hasMiles ? QVariant(result.miles) : QVariant());
    map.insert(QStringLiteral("hasDriveMinutes"), result.hasDriveMinutes);
    map.insert(QStringLiteral("driveMinutes"),
               result.hasDriveMinutes ? QVariant(result.driveMinutes) : QVariant());
    map.insert(QStringLiteral("hasTolls"), result.hasTolls);
    map.insert(QStringLiteral("tollMiles"),
               result.hasTollMiles ? QVariant(result.tollMiles) : QVariant());
    map.insert(QStringLiteral("pointsXY"), result.pointsXY);
    map.insert(QStringLiteral("truckProfile"), result.truckProfile);
    map.insert(QStringLiteral("originApprox"), result.originApprox);
    map.insert(QStringLiteral("destApprox"), result.destApprox);
    map.insert(QStringLiteral("centroidFallback"), result.centroidFallback);
    map.insert(QStringLiteral("attribution"), attribution(result));
    map.insert(QStringLiteral("disclaimer"), result.disclaimer);
    map.insert(QStringLiteral("osmExtractDate"), result.osmExtractDate);
    map.insert(QStringLiteral("warnings"), result.warnings);
    map.insert(QStringLiteral("tollLabel"), tollLines(result).value(0));
    map.insert(QStringLiteral("tollDetail"), tollLines(result).value(1));
    return map;
}

QVariantMap ratesVariant(const Rates &result) {
    QVariantMap map;
    map.insert(QStringLiteral("ok"), result.ok);
    map.insert(QStringLiteral("n"), result.n);
    map.insert(QStringLiteral("sufficient"), result.sufficient);
    map.insert(QStringLiteral("min"), result.hasMin ? QVariant(result.min) : QVariant());
    map.insert(QStringLiteral("median"), result.hasMedian ? QVariant(result.median) : QVariant());
    map.insert(QStringLiteral("max"), result.hasMax ? QVariant(result.max) : QVariant());
    map.insert(QStringLiteral("rpm"), result.rpm);
    map.insert(QStringLiteral("trend"), result.trend);
    map.insert(QStringLiteral("trendNote"), result.trendNote);
    map.insert(QStringLiteral("disclaimer"), result.disclaimer);
    map.insert(QStringLiteral("message"), result.message);
    map.insert(QStringLiteral("origin"), result.origin);
    map.insert(QStringLiteral("dest"), result.dest);
    map.insert(QStringLiteral("equipment"), result.equipment);
    map.insert(QStringLiteral("scope"), result.scope);
    return map;
}

QVariantList finitePoints(const QVariantList &points) {
    QVariantList out;
    out.reserve(qMin(points.size(), kMaxMapPoints));
    for (const QVariant &value : points) {
        const QVariantList point = value.toList();
        if (point.size() < 2) continue;
        bool xOk = false;
        bool yOk = false;
        const double x = point.at(0).toDouble(&xOk);
        const double y = point.at(1).toDouble(&yOk);
        if (!xOk || !yOk || !std::isfinite(x) || !std::isfinite(y)) continue;
        QVariantList pointOut;
        pointOut << x << y;
        out.append(QVariant::fromValue(pointOut));
    }
    return boundedPoints(out);
}

QStringList tollLines(const Result &result) {
    if (!result.hasTolls) return {};
    QString detail = QLatin1String(kTollUnknown);
    if (result.hasTollMiles && std::isfinite(result.tollMiles) && result.tollMiles > 0.0) {
        detail = QStringLiteral("≈ %1 mi on toll roads").arg(fmtRate(result.tollMiles));
    }
    return {QString::fromUtf8(kTollLabel), detail};
}

QString modeText(const Result &result) {
    if (result.mode == QLatin1String("fallback_estimate")) return QString::fromUtf8(kFallback);
    if (result.mode == QLatin1String("cache")) return QStringLiteral("Cached route");
    if (result.mode == QLatin1String("valhalla")) return QStringLiteral("Valhalla route");
    return QStringLiteral("Route estimate");
}

QString profileText(const Result &result) {
    return result.truckProfile.value(QStringLiteral("description")).toString();
}

QString attribution(const Result &result) {
    return result.attribution.isEmpty() ? QString::fromUtf8(kAttribution) : result.attribution;
}

QString fmtRate(double value) {
    if (!std::isfinite(value)) return QStringLiteral("0");
    const double rounded = std::round(value * 10.0) / 10.0;
    if (std::abs(rounded - std::round(rounded)) < 0.000001) {
        return QString::number(static_cast<qint64>(rounded));
    }
    return QString::number(rounded, 'f', 1);
}

} // namespace Route
