#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

/**
 * Read-only route/rates parsing and display helpers.
 *
 * No network code here. The backend performs GETs; these helpers only turn a
 * known public API document into safe QML values. Toll copy never contains a
 * dollar amount.
 */
namespace Route {

inline constexpr int kMaxMapPoints = 512;

struct Result {
    bool ok = false;
    QString mode;
    QString origin;
    QString dest;
    QString equipment;
    bool hasMiles = false;
    double miles = 0.0;
    bool hasDriveMinutes = false;
    int driveMinutes = 0;
    bool hasTolls = false;
    bool hasTollMiles = false;
    double tollMiles = 0.0;
    QVariantList pointsXY;
    QVariantMap truckProfile;
    bool originApprox = false;
    bool destApprox = false;
    bool centroidFallback = false;
    QString attribution;
    QString disclaimer;
    QString osmExtractDate;
    QStringList warnings;
};

struct Rates {
    bool ok = false;
    int n = 0;
    bool sufficient = false;
    bool hasMin = false;
    double min = 0.0;
    bool hasMedian = false;
    double median = 0.0;
    bool hasMax = false;
    double max = 0.0;
    QVariantMap rpm;
    QVariantList trend;
    QString trendNote;
    QString disclaimer;
    QString message;
    QString origin;
    QString dest;
    QString equipment;
    QString scope;
};

/** The 10 canonical equipment planning profiles supported by /api/route. */
QStringList supportedEquipment();
/** Canonical route equipment name for a load's equipment, or empty if unknown/blank. */
QString canonicalEquipment(const QString &equipment);
bool isSupportedEquipment(const QString &equipment);
/** Empty when a route estimate can be requested; otherwise honest, plain-text reason. */
QString routeEligibilityNote(const QString &origin, const QString &dest,
                             const QString &equipment);

bool parseRoute(const QByteArray &json, Result &out, QString &error);
bool parseRates(const QByteArray &json, Rates &out, QString &error);
QVariantMap routeVariant(const Result &result);
QVariantMap ratesVariant(const Rates &result);
/** Finite points only, bounded to kMaxMapPoints with first/last preserved. */
QVariantList finitePoints(const QVariantList &points);
QStringList tollLines(const Result &result);
QString modeText(const Result &result);
QString profileText(const Result &result);
QString attribution(const Result &result);
QString fmtRate(double value);

} // namespace Route
