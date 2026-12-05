#include "geo.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace {

QString lower(const QString &value) { return value.trimmed().toLower(); }

std::optional<Geo::Point> parsePoint(const QJsonValue &value)
{
    if (!value.isArray()) return std::nullopt;
    const QJsonArray array = value.toArray();
    if (array.size() != 2 || !array.at(0).isDouble() || !array.at(1).isDouble()) {
        return std::nullopt;
    }
    Geo::Point point{array.at(0).toDouble(), array.at(1).toDouble()};
    if (!Geo::validPoint(point)) return std::nullopt;
    return point;
}


std::optional<Geo::MapGeometry> parseMapGeometry(const QByteArray &json)
{
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return std::nullopt;
    const QJsonObject root = document.object();
    const QJsonObject states = root.value(QStringLiteral("states")).toObject();
    Geo::MapGeometry result;
    for (auto it = states.constBegin(); it != states.constEnd(); ++it) {
        QVector<QVector<QPointF>> rings;
        for (const QJsonValue &ringValue : it.value().toArray()) {
            const QJsonArray values = ringValue.toArray();
            if (values.size() < 6 || values.size() % 2 != 0) return std::nullopt;
            QVector<QPointF> ring;
            for (int i = 0; i < values.size(); i += 2) {
                if (!values.at(i).isDouble() || !values.at(i + 1).isDouble()) {
                    return std::nullopt;
                }
                const double x = values.at(i).toDouble();
                const double y = values.at(i + 1).toDouble();
                if (!std::isfinite(x) || !std::isfinite(y)
                    || x < 0.0 || x > Geo::MapWidth || y < 0.0 || y > Geo::MapHeight) {
                    return std::nullopt;
                }
                ring.append(QPointF(x, y));
            }
            rings.append(ring);
        }
        if (rings.isEmpty()) return std::nullopt;
        result.states.insert(it.key().toUpper(), rings);
    }
    for (const QJsonValue &lakeValue : root.value(QStringLiteral("lakes")).toObject()) {
        const QJsonArray values = lakeValue.toArray();
        if (values.size() < 6 || values.size() % 2 != 0) return std::nullopt;
        QVector<QPointF> lake;
        for (int i = 0; i < values.size(); i += 2) {
            if (!values.at(i).isDouble() || !values.at(i + 1).isDouble()) {
                return std::nullopt;
            }
            const double x = values.at(i).toDouble();
            const double y = values.at(i + 1).toDouble();
            if (!std::isfinite(x) || !std::isfinite(y)
                || x < 0.0 || x > Geo::MapWidth || y < 0.0 || y > Geo::MapHeight) {
                return std::nullopt;
            }
            lake.append(QPointF(x, y));
        }
        result.lakes.append(lake);
    }
    if (result.states.isEmpty() || result.lakes.isEmpty()) return std::nullopt;
    return result;
}

} // namespace

namespace Geo {

std::optional<Data> fromJson(const QByteArray &citiesJson, const QByteArray &geometryJson)
{
    QJsonParseError cityError{};
    const QJsonDocument cityDocument = QJsonDocument::fromJson(citiesJson, &cityError);
    if (cityError.error != QJsonParseError::NoError || !cityDocument.isObject()) {
        return std::nullopt;
    }
    const QJsonObject cityRoot = cityDocument.object();
    if (!cityRoot.value(QStringLiteral("cities")).isObject()
        || !cityRoot.value(QStringLiteral("states")).isObject()) {
        return std::nullopt;
    }

    Data data;
    const QJsonObject citiesObject = cityRoot.value(QStringLiteral("cities")).toObject();
    const QJsonObject statesObject = cityRoot.value(QStringLiteral("states")).toObject();
    for (auto it = citiesObject.constBegin(); it != citiesObject.constEnd(); ++it) {
        const auto point = parsePoint(it.value());
        if (!point) return std::nullopt;
        data.cities.insert(lower(it.key()), *point);
    }
    for (auto it = statesObject.constBegin(); it != statesObject.constEnd(); ++it) {
        const auto point = parsePoint(it.value());
        if (!point) return std::nullopt;
        data.states.insert(it.key().trimmed().toUpper(), *point);
    }

    QJsonParseError geometryError{};
    const QJsonDocument geometryDocument = QJsonDocument::fromJson(geometryJson, &geometryError);
    if (geometryError.error != QJsonParseError::NoError || !geometryDocument.isObject()) {
        return std::nullopt;
    }
    const QJsonObject geometryRoot = geometryDocument.object();
    data.statePolygonCount = geometryRoot.value(QStringLiteral("states")).toObject().size();
    data.lakeCount = geometryRoot.value(QStringLiteral("lakes")).toObject().size();
    return data;
}

std::optional<Data> load(const QString &directory)
{
    QFile cities(directory + QStringLiteral("/cities.json"));
    QFile geometry(directory + QStringLiteral("/state-geom.json"));
    if (!cities.open(QIODevice::ReadOnly) || !geometry.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    return fromJson(cities.readAll(), geometry.readAll());
}

std::optional<Data> loadBundled()
{
    QFile cities(QStringLiteral(":/geo/cities.json"));
    QFile geometry(QStringLiteral(":/geo/state-geom.json"));
    if (!cities.open(QIODevice::ReadOnly) || !geometry.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    return fromJson(cities.readAll(), geometry.readAll());
}

std::optional<MapGeometry> mapGeometryFromJson(const QByteArray &json)
{
    return parseMapGeometry(json);
}

std::optional<MapGeometry> loadMapGeometry(const QString &directory)
{
    QFile geometry(directory + QStringLiteral("/state-geom.json"));
    if (!geometry.open(QIODevice::ReadOnly)) return std::nullopt;
    return parseMapGeometry(geometry.readAll());
}

std::optional<MapGeometry> loadMapGeometryBundled()
{
    QFile geometry(QStringLiteral(":/geo/state-geom.json"));
    if (!geometry.open(QIODevice::ReadOnly)) return std::nullopt;
    return parseMapGeometry(geometry.readAll());
}

QPointF projectMapPoint(double lat, double lon)
{
    const double safeLat = std::clamp(lat, MapLatLo, MapLatHi);
    const double safeLon = std::clamp(lon, MapLonLo, MapLonHi);
    return QPointF(std::round(MapPad + (safeLon - MapLonLo) / (MapLonHi - MapLonLo)
                                      * (MapWidth - 2 * MapPad)),
                   std::round(MapPad + (MapLatHi - safeLat) / (MapLatHi - MapLatLo)
                                      * (MapHeight - 2 * MapPad)));
}

QString stateAt(const MapGeometry *geometry, double x, double y)
{
    if (geometry == nullptr) return {};
    for (auto it = geometry->states.constBegin(); it != geometry->states.constEnd(); ++it) {
        for (const QVector<QPointF> &ring : it.value()) {
            bool inside = false;
            for (int i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
                const QPointF a = ring.at(i);
                const QPointF b = ring.at(j);
                const double denominator = b.y() - a.y();
                if ((a.y() > y) != (b.y() > y)
                    && x < (b.x() - a.x()) * (y - a.y())
                               / (std::abs(denominator) < 1e-9 ? 1e-9 : denominator)
                           + a.x()) {
                    inside = !inside;
                }
            }
            if (inside) return it.key();
        }
    }
    return {};
}

double radiusPixels(double lat, double radiusMiles)
{
    if (!std::isfinite(radiusMiles) || radiusMiles <= 0.0) return 0.0;
    const double safeLat = std::clamp(lat, -80.0, 80.0);
    const double milesPerDegree = 69.172 * std::cos(safeLat * std::numbers::pi / 180.0);
    const double pixelsPerDegree = (MapWidth - 2 * MapPad) / (MapLonHi - MapLonLo);
    return std::clamp(radiusMiles * pixelsPerDegree / std::max(0.05, milesPerDegree),
                      1.0, MapWidth * 1.5);
}

std::optional<Point> exactCityCoords(const Data *data, const QString &place)
{
    if (data == nullptr) return std::nullopt;
    const QString raw = lower(place);
    if (raw.isEmpty()) return std::nullopt;
    const auto it = data->cities.constFind(raw);
    return it == data->cities.constEnd() ? std::nullopt : std::optional<Point>(*it);
}

std::optional<Point> coords(const Data *data, const QString &place)
{
    if (data == nullptr) return std::nullopt;
    const QString raw = lower(place);
    if (raw.isEmpty()) return std::nullopt;
    const auto exact = data->cities.constFind(raw);
    if (exact != data->cities.constEnd()) return *exact;

    static const QRegularExpression pattern(QStringLiteral("^(.*),\\s*([a-z]{2})$"));
    const auto match = pattern.match(raw);
    if (match.hasMatch()) {
        const QString state = match.captured(2).toUpper();
        const auto city = data->cities.constFind(match.captured(1).trimmed()
                                                 + QStringLiteral(", ")
                                                 + state.toLower());
        if (city != data->cities.constEnd()) return *city;
        const auto stateCenter = data->states.constFind(state);
        if (stateCenter != data->states.constEnd()) return *stateCenter;
    }
    if (raw.size() == 2) {
        const auto stateCenter = data->states.constFind(raw.toUpper());
        if (stateCenter != data->states.constEnd()) return *stateCenter;
    }
    return std::nullopt;
}

bool validPoint(const Point &point)
{
    return std::isfinite(point.lat) && std::isfinite(point.lng)
        && point.lat >= -90.0 && point.lat <= 90.0
        && point.lng >= -180.0 && point.lng <= 180.0;
}

double haversineMiles(const Point &from, const Point &to)
{
    if (!validPoint(from) || !validPoint(to)) return std::nan("");
    const double rad = std::numbers::pi / 180.0;
    const double dLat = (to.lat - from.lat) * rad;
    const double dLng = (to.lng - from.lng) * rad;
    double h = std::sin(dLat / 2.0) * std::sin(dLat / 2.0)
        + std::cos(from.lat * rad) * std::cos(to.lat * rad)
            * std::sin(dLng / 2.0) * std::sin(dLng / 2.0);
    h = std::max(0.0, std::min(1.0, h));
    if (!std::isfinite(h)) return std::nan("");
    return 2.0 * EarthRadiusMiles * std::asin(std::sqrt(h));
}

std::optional<int> estRoadMiles(const std::optional<Point> &from, const std::optional<Point> &to)
{
    if (!from || !to) return std::nullopt;
    const double straight = haversineMiles(*from, *to);
    if (!std::isfinite(straight) || straight < 0.0) return std::nullopt;
    const double rounded = std::floor(straight * RoadFactor + 0.5);
    if (!std::isfinite(rounded) || rounded < 0.0
        || rounded > static_cast<double>(std::numeric_limits<int>::max())) {
        return std::nullopt;
    }
    return static_cast<int>(rounded);
}

std::optional<int> deadheadMiles(const Data *data, const QString &from, const QString &to)
{
    return estRoadMiles(coords(data, from), coords(data, to));
}

std::optional<int> milesFor(int postedMiles, const QString &origin, const QString &dest,
                            const Data *data)
{
    if (postedMiles > 0) return postedMiles;
    return estRoadMiles(coords(data, origin), coords(data, dest));
}

bool placeMatches(const QString &text, const QString &query)
{
    const QString value = lower(text);
    const QString wanted = lower(query);
    if (wanted.isEmpty()) return true;
    if (value.contains(wanted)) return true;
    const QStringList parts = value.split(QLatin1Char(','));
    return parts.first().trimmed() == wanted
        || (parts.size() > 1 && parts.at(1).trimmed() == wanted);
}

} // namespace Geo
