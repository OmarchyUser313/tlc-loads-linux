#pragma once

#include "geo.h"

#include <QString>
#include <QVariantMap>

struct CostSettings {
    QString costMi;
    QString mpg;
    QString diesel;
    QString fixedMi;
};

/**
 * A6 local truck math. This deliberately mirrors the site's parseFloat-based
 * formulas, including the site quirk that an explicit zero or negative cost/mi
 * is used rather than rejected. No network, no persistence here.
 */
class CostModel final {
public:
    static constexpr double DefaultCostPerMile = 1.85;

    static bool parseNumber(const QString &text, double &out);
    static double costPerMile(const CostSettings &settings);
    static int milesFor(const QVariantMap &load, const Geo::Data *geo);
    static QVariantMap mathFor(const QVariantMap &load, const Geo::Data *geo,
                               const CostSettings &settings);
};
