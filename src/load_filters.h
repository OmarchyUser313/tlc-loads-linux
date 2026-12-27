#pragma once

#include "geo.h"

#include <QDate>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <optional>

namespace LoadFilters {

struct Stats {
    int blankLengthHidden = 0;
    int blankWeightHidden = 0;
};

struct Options {
    QString query;
    QString equipment = QStringLiteral("All");
    QString loadSize = QStringLiteral("All");
    QString pickupWindow = QStringLiteral("All");
    QString sort = QStringLiteral("Newest");
    bool ratedOnly = false;
    bool unpricedOnly = false;
    int maxLengthFt = 53;
    int maxWeightLbs = 48000;
    std::optional<double> minRpm;
    QDate today;
    const Geo::Data *geo = nullptr;
    QString origin;
    int originRadiusMiles = 0;
    QString dest;
    int destRadiusMiles = 0;
};

struct Result {
    QVariantList loads;
    Stats stats;
};

constexpr int DefaultMaxLengthFt = 53;
constexpr int DefaultMaxWeightLbs = 48000;
constexpr double MaxLengthFt = 80.0;

std::optional<double> parseLengthFt(const QString &value);
std::optional<int> parseWeightLbs(const QString &value);
QString classifyLoadSize(const QVariantMap &load);
QString normalizeEquipment(const QString &value);

std::optional<QDate> parsePickupDate(const QString &value, const QDate &today);
QDate todayNy();
bool pickupVisible(const QVariantMap &load, const QString &window, const QDate &today);

std::optional<double> rpm(const QVariantMap &load);
std::optional<double> rpm(const QVariantMap &load, const Geo::Data *geo);
std::optional<int> milesFor(const QVariantMap &load, const Geo::Data *geo);
bool rated(const QVariantMap &load);

Result filterAndSort(const QVariantList &loads, const Options &options);

} // namespace LoadFilters
