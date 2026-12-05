#pragma once

#include "geo.h"

#include <QDate>
#include <QList>
#include <QString>
#include <QVariantMap>

struct GeoPoint {
    double lat = 0.0;
    double lng = 0.0;
};

struct BackhaulMatch {
    QVariantMap load;
    bool exactCity = false;
    bool sameState = false;
    bool pickupKnown = false;
    bool hasDistance = false;
    double distanceMiles = 0.0;
    bool fallback = false;
    bool headsBack = false;
};

class GeoMath final {
public:
    static constexpr double EarthRadiusMiles = 3958.7613;

    static bool isValidPoint(const GeoPoint &point);
    static double haversineMiles(const GeoPoint &from, const GeoPoint &to);
};

class Backhaul final {
public:
    static constexpr int DefaultWindowDays = 7;
    static constexpr double DefaultRadiusMiles = 100.0;

    static QList<BackhaulMatch> find(const QVariantMap &seed,
                                     const QList<QVariantMap> &loads,
                                     const QDate &today = QDate::currentDate(),
                                     int windowDays = DefaultWindowDays,
                                     double radiusMiles = DefaultRadiusMiles,
                                     const Geo::Data *geo = nullptr);

    static QList<BackhaulMatch> findCustom(const QString &origin,
                                           const QString &returnToward,
                                           double radiusMiles,
                                           const QString &equipment,
                                           int sourceId,
                                           const QList<QVariantMap> &loads,
                                           const Geo::Data *geo = nullptr);

    static QString cityOf(const QString &place);
    static QString stateOf(const QString &place);
    static QDate pickupDate(const QString &value, const QDate &today);
    static int pickupRank(const QString &value);

    static GeoPoint pointFrom(const QVariantMap &load, bool destination = false);
    static bool hasValidCoordinates(const QVariantMap &load, bool destination = false);
};
