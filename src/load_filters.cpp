#include "load_filters.h"

#include <QDateTime>
#include <QHash>
#include <QRegularExpression>
#include <QStringList>
#include <QTimeZone>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

using LoadFilters::Stats;

QString field(const QVariantMap &load, std::initializer_list<const char *> keys)
{
    for (const char *key : keys) {
        const auto it = load.constFind(QString::fromLatin1(key));
        if (it != load.constEnd() && !it->isNull()) return it->toString();
    }
    return {};
}

QString lower(const QString &value)
{
    return value.trimmed().toLower();
}

bool isRatedValue(const QVariant &value)
{
    bool ok = false;
    const double rate = value.toDouble(&ok);
    return ok && std::isfinite(rate) && rate > 0.0;
}

std::optional<double> numericField(const QVariantMap &load, const char *key)
{
    const auto it = load.constFind(QString::fromLatin1(key));
    if (it == load.constEnd() || it->isNull()) return std::nullopt;
    bool ok = false;
    const double value = it->toDouble(&ok);
    if (!ok || !std::isfinite(value)) return std::nullopt;
    return value;
}

QString searchHaystack(const QVariantMap &load)
{
    return (field(load, {"origin"}) + QLatin1Char(' ')
            + field(load, {"dest"}) + QLatin1Char(' ')
            + field(load, {"equip", "equipment"}) + QLatin1Char(' ')
            + field(load, {"company"}) + QLatin1Char(' ')
            + field(load, {"commodity"}) + QLatin1Char(' ')
            + field(load, {"truckLength"}) + QLatin1Char(' ')
            + field(load, {"status"}) + QLatin1Char(' ')
            + field(load, {"id"})).toLower();
}

QString loadSizeText(const QVariantMap &load)
{
    QStringList parts;
    parts << field(load, {"notes"})
          << field(load, {"commodity"})
          << field(load, {"equip", "equipment"})
          << field(load, {"truckLength"})
          << field(load, {"weight"});
    parts.removeAll(QString());
    return parts.join(QLatin1Char(' ')).toLower();
}

QString equipText(const QVariantMap &load)
{
    return LoadFilters::normalizeEquipment(field(load, {"equipment", "equip"}));
}

QString pickupText(const QVariantMap &load)
{
    return field(load, {"pickup", "pickupDate", "pickup_date"});
}

QString iso(const QDate &date)
{
    return date.isValid() ? date.toString(Qt::ISODate) : QString();
}

} // namespace

namespace LoadFilters {

std::optional<double> parseLengthFt(const QString &value)
{
    QString s = value.toLower();
    s.replace(QLatin1Char(','), QLatin1Char(' '));
    s.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    s = s.trimmed();
    if (s.isEmpty()) return std::nullopt;
    if (QRegularExpression(QStringLiteral("(^|[\\s,(])[+-]\\s*\\d")).match(s).hasMatch()) {
        return std::nullopt;
    }

    static const QRegularExpression number(QStringLiteral("\\d+(?:\\.\\d+)?"));
    auto matches = number.globalMatch(s);
    double best = 0.0;
    bool found = false;
    while (matches.hasNext()) {
        bool ok = false;
        const double candidate = matches.next().captured(0).toDouble(&ok);
        if (ok && std::isfinite(candidate) && candidate > best) {
            best = candidate;
            found = true;
        }
    }
    if (!found || !std::isfinite(best) || best <= 0.0) return std::nullopt;

    static const QRegularExpression inches(QStringLiteral("\\bin(?:ch(?:es)?)?\\b"));
    static const QRegularExpression feet(QStringLiteral("\\bft\\b|'"));
    if (inches.match(s).hasMatch() && !feet.match(s).hasMatch()) best /= 12.0;
    if (best > MaxLengthFt) return std::nullopt;
    return std::round(best * 10.0) / 10.0;
}

std::optional<int> parseWeightLbs(const QString &value)
{
    QString s = value.toLower();
    s.remove(QLatin1Char(','));
    s.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    s = s.trimmed();
    if (s.isEmpty()) return std::nullopt;
    if (QRegularExpression(QStringLiteral("(^|[\\s,(])[+-]\\s*\\d")).match(s).hasMatch()) {
        return std::nullopt;
    }

    static const QRegularExpression kilos(QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*k\\b"));
    static const QRegularExpression number(QStringLiteral("(\\d+(?:\\.\\d+)?)"));
    static const QRegularExpression tons(QStringLiteral("\\btons?\\b"));
    const auto kMatch = kilos.match(s);
    if (kMatch.hasMatch()) {
        bool ok = false;
        const double valueK = kMatch.captured(1).toDouble(&ok) * 1000.0;
        if (!ok || !std::isfinite(valueK) || valueK <= 0.0) return std::nullopt;
        const double roundedK = std::floor(valueK + 0.5);
        if (!std::isfinite(roundedK) || roundedK > static_cast<double>(std::numeric_limits<int>::max())) {
            return std::nullopt;
        }
        return static_cast<int>(roundedK);
    }
    const auto match = number.match(s);
    if (!match.hasMatch()) return std::nullopt;
    bool ok = false;
    double pounds = match.captured(1).toDouble(&ok);
    if (!ok || !std::isfinite(pounds) || pounds <= 0.0) return std::nullopt;
    if (tons.match(s).hasMatch()) pounds *= 2000.0;
    if (!std::isfinite(pounds) || pounds > static_cast<double>(std::numeric_limits<int>::max())) {
        return std::nullopt;
    }
    return static_cast<int>(std::llround(pounds));
}

QString normalizeEquipment(const QString &value)
{
    QString result = value.toLower();
    result.replace(QLatin1Char('_'), QLatin1Char(' '));
    result.replace(QLatin1Char('-'), QLatin1Char(' '));
    result.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    return result.trimmed();
}

QString classifyLoadSize(const QVariantMap &load)
{
    static const QRegularExpression ltlWords(
        QStringLiteral("\\b(ltl|partial|less\\s+than\\s+(?:a\\s+)?truckload)\\b"));
    static const QRegularExpression tlWords(
        QStringLiteral("\\b(ftl|full\\s+truckload|full\\s+load|truckload|tl)\\b"));
    static const QRegularExpression ltlEquip(QStringLiteral("\\b(box truck|hotshot|cargo van|sprinter van|straight truck)\\b"));
    static const QRegularExpression tlEquip(
        QStringLiteral("\\b(dry van|reefer|flatbed|power only|step deck)\\b"));

    const QString text = loadSizeText(load);
    if (ltlWords.match(text).hasMatch()) return QStringLiteral("LTL");
    if (tlWords.match(text).hasMatch()) return QStringLiteral("TL");

    const auto weight = parseWeightLbs(field(load, {"weight_lbs", "weight"}));
    const auto length = parseLengthFt(field(load, {"length_ft", "truckLength"}));
    if (weight && *weight >= 30000) return QStringLiteral("TL");
    if (length && *length >= 48.0) return QStringLiteral("TL");
    if (weight && *weight <= 15000) return QStringLiteral("LTL");
    if (length && *length <= 26.0) return QStringLiteral("LTL");

    const QString equipment = equipText(load);
    if (ltlEquip.match(equipment).hasMatch()) return QStringLiteral("LTL");
    if (tlEquip.match(equipment).hasMatch()) return QStringLiteral("TL");
    return {};
}

std::optional<QDate> parsePickupDate(const QString &value, const QDate &today)
{
    if (!today.isValid()) return std::nullopt;
    QString raw = value.trimmed();
    if (raw.isEmpty()) return std::nullopt;

    int explicitYear = 0;
    static const QRegularExpression explicitPattern(
        QStringLiteral(",?\\s*\\b((?:19|20)\\d{2})\\b\\s*$"));
    const auto explicitMatch = explicitPattern.match(raw);
    if (explicitMatch.hasMatch()) {
        explicitYear = explicitMatch.captured(1).toInt();
        raw.remove(explicitMatch.capturedStart(), explicitMatch.capturedLength());
    }

    raw = raw.toLower();
    raw.replace(QRegularExpression(QStringLiteral("[^a-z0-9\\s,]")), QStringLiteral(" "));
    const QStringList tokens = raw.split(QRegularExpression(QStringLiteral("[\\s,]+")),
                                        Qt::SkipEmptyParts);
    static const QHash<QString, int> weekdays{
        {QStringLiteral("sun"), 0}, {QStringLiteral("sunday"), 0},
        {QStringLiteral("mon"), 1}, {QStringLiteral("monday"), 1},
        {QStringLiteral("tue"), 2}, {QStringLiteral("tues"), 2},
        {QStringLiteral("tuesday"), 2}, {QStringLiteral("wed"), 3},
        {QStringLiteral("weds"), 3}, {QStringLiteral("wednesday"), 3},
        {QStringLiteral("thu"), 4}, {QStringLiteral("thur"), 4},
        {QStringLiteral("thurs"), 4}, {QStringLiteral("thursday"), 4},
        {QStringLiteral("fri"), 5}, {QStringLiteral("friday"), 5},
        {QStringLiteral("sat"), 6}, {QStringLiteral("saturday"), 6},
    };
    static const QHash<QString, int> months{
        {QStringLiteral("jan"), 0}, {QStringLiteral("january"), 0},
        {QStringLiteral("feb"), 1}, {QStringLiteral("february"), 1},
        {QStringLiteral("mar"), 2}, {QStringLiteral("march"), 2},
        {QStringLiteral("apr"), 3}, {QStringLiteral("april"), 3},
        {QStringLiteral("may"), 4}, {QStringLiteral("jun"), 5},
        {QStringLiteral("june"), 5}, {QStringLiteral("jul"), 6},
        {QStringLiteral("july"), 6}, {QStringLiteral("aug"), 7},
        {QStringLiteral("august"), 7}, {QStringLiteral("sep"), 8},
        {QStringLiteral("sept"), 8}, {QStringLiteral("september"), 8},
        {QStringLiteral("oct"), 9}, {QStringLiteral("october"), 9},
        {QStringLiteral("nov"), 10}, {QStringLiteral("november"), 10},
        {QStringLiteral("dec"), 11}, {QStringLiteral("december"), 11},
    };

    int weekday = -1;
    int month = -1;
    int day = -1;
    for (const QString &token : tokens) {
        if (weekday < 0 && weekdays.contains(token)) {
            weekday = weekdays.value(token);
            continue;
        }
        if (month < 0 && months.contains(token)) {
            month = months.value(token);
            continue;
        }
        if (day < 0 && token.size() <= 2) {
            bool ok = false;
            const int candidate = token.toInt(&ok);
            if (ok && candidate >= 1 && candidate <= 31) day = candidate;
        }
    }
    if (month < 0 || day < 0) return std::nullopt;
    if (!QDate(2000, month + 1, day).isValid()) return std::nullopt;

    QList<int> years;
    if (explicitYear > 0) {
        years << explicitYear;
    } else {
        const int currentYear = today.year();
        years << currentYear - 1 << currentYear << currentYear + 1 << currentYear + 2;
    }

    QList<QDate> candidates;
    for (int year : years) {
        const QDate candidate(year, month + 1, day);
        if (!candidate.isValid()) continue;
        if (weekday >= 0 && candidate.dayOfWeek() % 7 != weekday) continue;
        candidates << candidate;
    }
    if (candidates.isEmpty()) return std::nullopt;
    if (explicitYear > 0) return candidates.first();

    const QDate low = today.addDays(-180);
    const QDate high = today.addDays(180);
    QList<QDate> bounded;
    for (const QDate &candidate : candidates) {
        if (candidate >= low && candidate <= high) bounded << candidate;
    }
    if (bounded.isEmpty()) return std::nullopt;
    const QList<QDate> pool = bounded;
    for (const QDate &candidate : pool) {
        if (candidate >= today) return candidate;
    }
    return pool.last();
}

QDate todayNy()
{
    return QDateTime::currentDateTime()
        .toTimeZone(QTimeZone("America/New_York"))
        .date();
}

bool pickupVisible(const QVariantMap &load, const QString &window, const QDate &today)
{
    const QString key = lower(window);
    if (key.isEmpty() || key == QLatin1String("all")) return true;
    const auto pickup = parsePickupDate(pickupText(load), today);
    if (!pickup) return true;

    QDate first;
    QDate last;
    if (key == QLatin1String("today")) {
        first = today;
        last = today;
    } else if (key == QLatin1String("tomorrow")) {
        first = today.addDays(1);
        last = first;
    } else if (key == QLatin1String("next 3 days")) {
        first = today;
        last = today.addDays(2);
    } else {
        return lower(pickupText(load)).contains(key);
    }
    return *pickup >= first && *pickup <= last;
}

std::optional<int> milesFor(const QVariantMap &load, const Geo::Data *geo)
{
    const auto posted = numericField(load, "miles");
    const int postedMiles = posted && *posted > 0.0 ? static_cast<int>(*posted) : 0;
    return Geo::milesFor(postedMiles, field(load, {"origin"}),
                         field(load, {"dest"}), geo);
}

std::optional<double> rpm(const QVariantMap &load)
{
    return rpm(load, nullptr);
}

std::optional<double> rpm(const QVariantMap &load, const Geo::Data *geo)
{
    if (!rated(load)) return std::nullopt;
    const auto miles = milesFor(load, geo);
    if (!miles || *miles <= 0) return std::nullopt;
    const auto rate = numericField(load, "rate");
    if (!rate) return std::nullopt;
    const double value = *rate / static_cast<double>(*miles);
    if (!std::isfinite(value) || value <= 0.0) return std::nullopt;
    return value;
}

bool rated(const QVariantMap &load)
{
    const auto it = load.constFind(QStringLiteral("rate"));
    return it != load.constEnd() && isRatedValue(*it);
}

Result filterAndSort(const QVariantList &loads, const Options &options)
{
    const QStringList tokens = lower(options.query)
        .split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    const QString wantedEquipment = normalizeEquipment(options.equipment);
    const QString wantedSize = lower(options.loadSize);
    const QDate today = options.today.isValid() ? options.today : todayNy();
    const bool lengthActive = options.maxLengthFt < DefaultMaxLengthFt;
    const bool weightActive = options.maxWeightLbs < DefaultMaxWeightLbs;
    const auto minRpm = options.minRpm && *options.minRpm > 0.0
        && std::isfinite(*options.minRpm) ? options.minRpm : std::nullopt;

    Stats stats;
    QVariantList result;
    result.reserve(loads.size());
    for (const QVariant &item : loads) {
        const QVariantMap load = item.toMap();
        const QString haystack = searchHaystack(load);
        bool matches = true;
        for (const QString &token : tokens) {
            if (!haystack.contains(token)) {
                matches = false;
                break;
            }
        }
        if (!matches) continue;
        if (!wantedEquipment.isEmpty() && wantedEquipment != QLatin1String("all")
            && equipText(load) != wantedEquipment) {
            continue;
        }
        if (options.ratedOnly && !rated(load)) continue;
        if (options.unpricedOnly && rated(load)) continue;
        if (wantedSize != QLatin1String("all") && !wantedSize.isEmpty()
            && lower(classifyLoadSize(load)) != wantedSize) {
            continue;
        }
        if (!options.origin.isEmpty()) {
            const QString loadOrigin = field(load, {"origin"});
            const bool exact = Geo::placeMatches(loadOrigin, options.origin);
            if (!exact) {
                if (options.originRadiusMiles <= 0) continue;
                const auto deadhead = Geo::deadheadMiles(
                    options.geo, options.origin, loadOrigin);
                if (!deadhead || *deadhead > options.originRadiusMiles) continue;
            }
        }
        if (!options.dest.isEmpty()) {
            const QString loadDest = field(load, {"dest"});
            const bool exact = Geo::placeMatches(loadDest, options.dest);
            if (options.destRadiusMiles > 0) {
                const auto anchor = Geo::coords(options.geo, options.dest);
                const auto point = Geo::coords(options.geo, loadDest);
                if (anchor && point) {
                    const double distance = Geo::haversineMiles(*anchor, *point);
                    if (std::isfinite(distance) && distance > options.destRadiusMiles) continue;
                } else if (!exact) {
                    continue;
                }
            } else if (!exact) {
                continue;
            }
        }

        if (lengthActive) {
            const auto length = parseLengthFt(field(load, {"truckLength"}));
            if (!length) {
                ++stats.blankLengthHidden;
                continue;
            }
            if (*length > options.maxLengthFt) continue;
        }
        if (weightActive) {
            const auto weight = parseWeightLbs(field(load, {"weight"}));
            if (!weight) {
                ++stats.blankWeightHidden;
                continue;
            }
            if (*weight > options.maxWeightLbs) continue;
        }
        if (minRpm) {
            const auto value = rpm(load, options.geo);
            if (!value || *value < *minRpm) continue;
        }
        if (!pickupVisible(load, options.pickupWindow, today)) continue;
        result.append(load);
    }

    const QString mode = lower(options.sort);
    std::stable_sort(result.begin(), result.end(), [&](const QVariant &a, const QVariant &b) {
        const QVariantMap left = a.toMap();
        const QVariantMap right = b.toMap();
        if (mode == QLatin1String("highest rate")) {
            return left.value(QStringLiteral("rate")).toDouble()
                 > right.value(QStringLiteral("rate")).toDouble();
        }
        if (mode == QLatin1String("best $/mi")) {
            const auto leftRpm = rpm(left, options.geo);
            const auto rightRpm = rpm(right, options.geo);
            if (leftRpm && rightRpm) return *leftRpm > *rightRpm;
            return leftRpm.has_value() && !rightRpm.has_value();
        }
        if (mode == QLatin1String("pickup soonest")) {
            const auto leftDate = parsePickupDate(pickupText(left), today);
            const auto rightDate = parsePickupDate(pickupText(right), today);
            if (leftDate && rightDate) return *leftDate < *rightDate;
            return leftDate.has_value() && !rightDate.has_value();
        }
        if (mode == QLatin1String("shortest haul")) {
            return milesFor(left, options.geo).value_or(0)
                 < milesFor(right, options.geo).value_or(0);
        }
        if (mode == QLatin1String("shortest deadhead")) {
            return Geo::deadheadMiles(options.geo, options.origin, field(left, {"origin"}))
                       .value_or(0)
                 < Geo::deadheadMiles(options.geo, options.origin, field(right, {"origin"}))
                       .value_or(0);
        }
        const auto leftAge = numericField(left, "postedMinutesAgo");
        const auto rightAge = numericField(right, "postedMinutesAgo");
        const bool leftValid = leftAge && *leftAge >= 0.0;
        const bool rightValid = rightAge && *rightAge >= 0.0;
        if (leftValid && rightValid) return *leftAge < *rightAge;
        return leftValid && !rightValid;
    });
    return Result{result, stats};
}

} // namespace LoadFilters
