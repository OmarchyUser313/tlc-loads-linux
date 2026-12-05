#pragma once

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QPointF>
#include <QString>
#include <QVector>

#include <optional>

namespace Geo {

struct Point {
    double lat = 0.0;
    double lng = 0.0;
};

struct Data {
    QHash<QString, Point> cities;
    QHash<QString, Point> states;
    int statePolygonCount = 0;
    int lakeCount = 0;
};

struct MapGeometry {
    QMap<QString, QVector<QVector<QPointF>>> states;
    QVector<QVector<QPointF>> lakes;
};

constexpr double MapWidth = 960.0;
constexpr double MapHeight = 520.0;
constexpr double MapPad = 22.0;
constexpr double MapLonLo = -125.0;
constexpr double MapLonHi = -66.5;
constexpr double MapLatLo = 24.5;
constexpr double MapLatHi = 49.5;

constexpr double EarthRadiusMiles = 3958.7613;
constexpr double RoadFactor = 1.18;

std::optional<Data> fromJson(const QByteArray &citiesJson, const QByteArray &geometryJson);
std::optional<Data> load(const QString &directory);
std::optional<Data> loadBundled();
std::optional<MapGeometry> loadMapGeometry(const QString &directory);
std::optional<MapGeometry> mapGeometryFromJson(const QByteArray &json);
std::optional<MapGeometry> loadMapGeometryBundled();
QPointF projectMapPoint(double lat, double lon);
QString stateAt(const MapGeometry *geometry, double x, double y);
double radiusPixels(double lat, double radiusMiles);

std::optional<Point> coords(const Data *data, const QString &place);
std::optional<Point> exactCityCoords(const Data *data, const QString &place);
bool validPoint(const Point &point);
double haversineMiles(const Point &from, const Point &to);
std::optional<int> estRoadMiles(const std::optional<Point> &from, const std::optional<Point> &to);
std::optional<int> deadheadMiles(const Data *data, const QString &from, const QString &to);
std::optional<int> milesFor(int postedMiles, const QString &origin, const QString &dest,
                            const Data *data);
bool placeMatches(const QString &text, const QString &query);

} // namespace Geo
