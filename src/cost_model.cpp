#include "cost_model.h"

#include "load_filters.h"

#include <QRegularExpression>

#include <cmath>

bool CostModel::parseNumber(const QString &text, double &out) {
    static const QRegularExpression leading(
        QStringLiteral("^\\s*([+-]?(?:\\d+(?:\\.\\d*)?|\\.\\d+)(?:[eE][+-]?\\d+)?)"));
    const auto match = leading.match(text);
    if (!match.hasMatch()) return false;
    bool ok = false;
    const double value = match.captured(1).toDouble(&ok);
    if (!ok || !std::isfinite(value)) return false;
    out = value;
    return true;
}

double CostModel::costPerMile(const CostSettings &settings) {
    double explicitCost = 0.0;
    if (parseNumber(settings.costMi, explicitCost)) return explicitCost;

    double mpg = 0.0;
    double diesel = 0.0;
    if (parseNumber(settings.mpg, mpg) && parseNumber(settings.diesel, diesel)
        && mpg > 0.0) {
        double fixed = 0.0;
        if (!parseNumber(settings.fixedMi, fixed)) fixed = 0.0;
        const double calculated = diesel / mpg + fixed;
        if (std::isfinite(calculated)) return calculated;
    }
    return DefaultCostPerMile;
}

int CostModel::milesFor(const QVariantMap &load, const Geo::Data *geo) {
    const auto miles = LoadFilters::milesFor(load, geo);
    return miles && *miles > 0 ? *miles : 0;
}

QVariantMap CostModel::mathFor(const QVariantMap &load, const Geo::Data *geo,
                               const CostSettings &settings) {
    QVariantMap result;
    const double cost = costPerMile(settings);
    const int miles = milesFor(load, geo);
    bool rateOk = false;
    const double rate = load.value(QStringLiteral("rate")).toString().toDouble(&rateOk);
    if (!rateOk) {
        bool numeric = false;
        const double value = load.value(QStringLiteral("rate")).toDouble(&numeric);
        rateOk = numeric;
    }
    const bool hasRate = rateOk && rate > 0.0 && std::isfinite(rate);
    const bool hasMiles = miles > 0;
    result.insert(QStringLiteral("costPerMile"), cost);
    result.insert(QStringLiteral("miles"), miles);
    result.insert(QStringLiteral("hasMiles"), hasMiles);
    result.insert(QStringLiteral("hasRate"), hasRate);
    result.insert(QStringLiteral("rate"), hasRate ? rate : 0.0);
    if (hasRate && hasMiles) {
        result.insert(QStringLiteral("net"), rate - static_cast<double>(miles) * cost);
        result.insert(QStringLiteral("rpm"), rate / static_cast<double>(miles));
        result.insert(QStringLiteral("hasNet"), true);
    } else {
        result.insert(QStringLiteral("net"), QVariant());
        result.insert(QStringLiteral("rpm"), 0.0);
        result.insert(QStringLiteral("hasNet"), false);
    }
    return result;
}
