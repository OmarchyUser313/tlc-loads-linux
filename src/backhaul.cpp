#include "backhaul.h"

#include <QMap>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {
const QRegularExpression &pickupExpression() {
    static const QRegularExpression expression(
        QStringLiteral("\\b([A-Za-z]{3})\\s+(\\d{1,2})\\b"));
    return expression;
}

int monthNumber(const QString &value) {
    static const QMap<QString, int> months{
        {QStringLiteral("jan"), 1}, {QStringLiteral("feb"), 2},
        {QStringLiteral("mar"), 3}, {QStringLiteral("apr"), 4},
        {QStringLiteral("may"), 5}, {QStringLiteral("jun"), 6},
        {QStringLiteral("jul"), 7}, {QStringLiteral("aug"), 8},
        {QStringLiteral("sep"), 9}, {QStringLiteral("oct"), 10},
        {QStringLiteral("nov"), 11}, {QStringLiteral("dec"), 12},
    };
    return months.value(value.toLower(), 0);
}

QString normalizePlace(QString value) {
    value = value.simplified();
    static const QRegularExpression comma(QStringLiteral("\\s*,\\s*"));
    value.replace(comma, QStringLiteral(", "));
    return value;
}

double coordinate(const QVariantMap &load, const QString &key) {
    const QVariant value = load.value(key);
    if (value.isNull() || !value.isValid()) return std::numeric_limits<double>::quiet_NaN();
    bool ok = false;
    const double number = value.toDouble(&ok);
    return ok ? number : std::numeric_limits<double>::quiet_NaN();
}
} // namespace

bool GeoMath::isValidPoint(const GeoPoint &point) {
    return std::isfinite(point.lat) && std::isfinite(point.lng)
        && point.lat >= -90.0 && point.lat <= 90.0
        && point.lng >= -180.0 && point.lng <= 180.0;
}

double GeoMath::haversineMiles(const GeoPoint &from, const GeoPoint &to) {
    if (!isValidPoint(from) || !isValidPoint(to)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    constexpr double degreesToRadians = 3.14159265358979323846 / 180.0;
    const double dLat = (to.lat - from.lat) * degreesToRadians;
    const double dLng = (to.lng - from.lng) * degreesToRadians;
    const double h = std::sin(dLat / 2.0) * std::sin(dLat / 2.0)
        + std::cos(from.lat * degreesToRadians) * std::cos(to.lat * degreesToRadians)
            * std::sin(dLng / 2.0) * std::sin(dLng / 2.0);
    if (!std::isfinite(h)) return std::numeric_limits<double>::quiet_NaN();
    const double safeH = std::clamp(h, 0.0, 1.0);
    if (!std::isfinite(safeH)) return std::numeric_limits<double>::quiet_NaN();
    return 2.0 * EarthRadiusMiles * std::asin(std::sqrt(safeH));
}

QList<BackhaulMatch> Backhaul::findCustom(const QString &origin,
                                          const QString &returnToward,
                                          double radiusMiles,
                                          const QString &equipment,
                                          int sourceId,
                                          const QList<QVariantMap> &loads,
                                          const Geo::Data *geo) {
    QList<BackhaulMatch> matches;
    const QString originCity = cityOf(origin);
    QString originState = stateOf(origin);
    if (originState.isEmpty() && origin.trimmed().size() == 2) {
        originState = origin.trimmed().toUpper();
    }
    if (originCity.isEmpty() || originState.isEmpty()) return matches;

    const auto fromPoint = Geo::exactCityCoords(geo, normalizePlace(origin));
    const auto towardPoint = returnToward.trimmed().isEmpty()
        ? std::optional<Geo::Point>()
        : Geo::exactCityCoords(geo, normalizePlace(returnToward));
    const bool validRadius = std::isfinite(radiusMiles) && radiusMiles > 0.0;
    const QString equipFilter = equipment.trimmed();
    const bool allEquipment = equipFilter.compare(QStringLiteral("All"),
                                                  Qt::CaseInsensitive) == 0;

    for (const QVariantMap &load : loads) {
        if (load.value(QStringLiteral("id")).toInt() == sourceId) continue;
        if (!allEquipment && !equipFilter.isEmpty()
            && load.value(QStringLiteral("equip")).toString() != equipFilter) {
            continue;
        }

        const auto candidate = Geo::exactCityCoords(
            geo, normalizePlace(load.value(QStringLiteral("origin")).toString()));
        const bool exact = fromPoint.has_value() && candidate.has_value();
        bool fallback = false;
        bool hasDistance = false;
        bool heads = false;
        double distance = 0.0;

        if (exact) {
            distance = GeoMath::haversineMiles(
                GeoPoint{fromPoint->lat, fromPoint->lng},
                GeoPoint{candidate->lat, candidate->lng});
            if (!std::isfinite(distance) || !validRadius || distance > radiusMiles) continue;
            hasDistance = true;
            distance = std::round(distance);
            if (towardPoint) {
                const auto dest = Geo::exactCityCoords(
                    geo, normalizePlace(load.value(QStringLiteral("dest")).toString()));
                if (dest) {
                    const double d0 = GeoMath::haversineMiles(
                        GeoPoint{candidate->lat, candidate->lng},
                        GeoPoint{towardPoint->lat, towardPoint->lng});
                    const double d1 = GeoMath::haversineMiles(
                        GeoPoint{dest->lat, dest->lng},
                        GeoPoint{towardPoint->lat, towardPoint->lng});
                    heads = std::isfinite(d0) && std::isfinite(d1) && d1 + 10.0 < d0;
                }
            }
        } else {
            const QString loadState = stateOf(
                load.value(QStringLiteral("origin")).toString());
            if (loadState.compare(originState, Qt::CaseInsensitive) != 0) continue;
            fallback = true;
        }

        BackhaulMatch match;
        match.load = load;
        match.exactCity = exact;
        match.sameState = fallback;
        match.hasDistance = hasDistance;
        match.distanceMiles = distance;
        match.fallback = fallback;
        match.headsBack = heads;
        matches.append(match);
    }

    std::stable_sort(matches.begin(), matches.end(), [](const BackhaulMatch &a,
                                                        const BackhaulMatch &b) {
        if (a.headsBack != b.headsBack) return a.headsBack;
        const double da = a.hasDistance ? a.distanceMiles : 1e9;
        const double db = b.hasDistance ? b.distanceMiles : 1e9;
        if (da != db) return da < db;
        return a.load.value(QStringLiteral("rate")).toInt()
            > b.load.value(QStringLiteral("rate")).toInt();
    });
    return matches;
}

QString Backhaul::cityOf(const QString &place) {
    const int comma = place.indexOf(QLatin1Char(','));
    return (comma < 0 ? place : place.left(comma)).trimmed();
}

QString Backhaul::stateOf(const QString &place) {
    const int comma = place.lastIndexOf(QLatin1Char(','));
    if (comma < 0) return {};
    return place.mid(comma + 1).trimmed().toUpper();
}

QDate Backhaul::pickupDate(const QString &value, const QDate &today) {
    const auto match = pickupExpression().match(value);
    if (!match.hasMatch()) return {};
    const int month = monthNumber(match.captured(1));
    const int day = match.captured(2).toInt();
    if (month < 1 || day < 1) return {};
    const QDate date(today.year(), month, day);
    return date.isValid() ? date : QDate();
}

int Backhaul::pickupRank(const QString &value) {
    const auto match = pickupExpression().match(value);
    if (!match.hasMatch()) return std::numeric_limits<int>::max();
    const int month = monthNumber(match.captured(1));
    const int day = match.captured(2).toInt();
    if (month < 1 || day < 1 || day > 31) return std::numeric_limits<int>::max();
    return month * 100 + day;
}

GeoPoint Backhaul::pointFrom(const QVariantMap &load, bool destination) {
    return GeoPoint{
        coordinate(load, destination ? QStringLiteral("destLat") : QStringLiteral("originLat")),
        coordinate(load, destination ? QStringLiteral("destLng") : QStringLiteral("originLng")),
    };
}

bool Backhaul::hasValidCoordinates(const QVariantMap &load, bool destination) {
    return GeoMath::isValidPoint(pointFrom(load, destination));
}

QList<BackhaulMatch> Backhaul::find(const QVariantMap &seed,
                                    const QList<QVariantMap> &loads,
                                    const QDate &today,
                                    int windowDays,
                                    double radiusMiles,
                                    const Geo::Data *geo) {
    QList<BackhaulMatch> matches;
    const QString destinationCity = cityOf(seed.value(QStringLiteral("dest")).toString());
    const QString destinationState = stateOf(seed.value(QStringLiteral("dest")).toString());
    if (destinationCity.isEmpty() || destinationState.isEmpty()) return matches;

    const bool validRadius = std::isfinite(radiusMiles) && radiusMiles > 0.0;
    GeoPoint from = validRadius
        ? pointFrom(seed, true)
        : GeoPoint{std::numeric_limits<double>::quiet_NaN(),
                   std::numeric_limits<double>::quiet_NaN()};
    bool fromValid = validRadius && GeoMath::isValidPoint(from);
    if (validRadius && !fromValid && geo != nullptr) {
        const auto fallback = Geo::exactCityCoords(geo, seed.value(QStringLiteral("dest")).toString());
        if (fallback) {
            from = GeoPoint{fallback->lat, fallback->lng};
            fromValid = GeoMath::isValidPoint(from);
        }
    }
    const QDate windowEnd = today.addDays(windowDays);
    const int seedId = seed.value(QStringLiteral("id")).toInt();
    const QString seedEquipment = seed.value(QStringLiteral("equip")).toString().trimmed();

    for (const QVariantMap &load : loads) {
        if (load.value(QStringLiteral("id")).toInt() == seedId) continue;
        if (!seedEquipment.isEmpty()
            && load.value(QStringLiteral("equip")).toString().trimmed()
                   .compare(seedEquipment, Qt::CaseInsensitive) != 0) {
            continue;
        }

        const QString originCity = cityOf(load.value(QStringLiteral("origin")).toString());
        const QString originState = stateOf(load.value(QStringLiteral("origin")).toString());
        const bool exact = originCity.compare(destinationCity, Qt::CaseInsensitive) == 0
            && originState.compare(destinationState, Qt::CaseInsensitive) == 0;
        const bool sameState = originState.compare(destinationState, Qt::CaseInsensitive) == 0;

        bool hasDistance = false;
        double distance = 0.0;
        if (fromValid) {
            GeoPoint candidate = pointFrom(load, false);
            bool candidateValid = GeoMath::isValidPoint(candidate);
            if (!candidateValid && geo != nullptr) {
                const auto fallback = Geo::exactCityCoords(geo, load.value(QStringLiteral("origin")).toString());
                if (fallback) {
                    candidate = GeoPoint{fallback->lat, fallback->lng};
                    candidateValid = GeoMath::isValidPoint(candidate);
                }
            }
            if (candidateValid) {
                const double rawDistance = GeoMath::haversineMiles(from, candidate);
                if (std::isfinite(rawDistance)) {
                    if (rawDistance > radiusMiles) continue;
                    hasDistance = true;
                    distance = std::round(rawDistance * 10.0) / 10.0;
                }
            }
        }
        if (!hasDistance && !sameState) continue;

        const QDate pickup = pickupDate(load.value(QStringLiteral("pickup")).toString(), today);
        if (pickup.isValid() && pickup > windowEnd) continue;

        BackhaulMatch match;
        match.load = load;
        match.exactCity = exact;
        match.sameState = sameState;
        match.pickupKnown = pickup.isValid();
        match.hasDistance = hasDistance;
        match.distanceMiles = distance;
        match.fallback = !hasDistance;
        matches.append(match);
    }

    std::stable_sort(matches.begin(), matches.end(), [](const BackhaulMatch &a,
                                                        const BackhaulMatch &b) {
        if (a.fallback != b.fallback) return !a.fallback;
        if (a.hasDistance && b.hasDistance && a.distanceMiles != b.distanceMiles) {
            return a.distanceMiles < b.distanceMiles;
        }
        if (a.exactCity != b.exactCity) return a.exactCity;
        const int rankA = pickupRank(a.load.value(QStringLiteral("pickup")).toString());
        const int rankB = pickupRank(b.load.value(QStringLiteral("pickup")).toString());
        if (rankA != rankB) return rankA < rankB;
        return a.load.value(QStringLiteral("rate")).toInt()
            > b.load.value(QStringLiteral("rate")).toInt();
    });
    return matches;
}
