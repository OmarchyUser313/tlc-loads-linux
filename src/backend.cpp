#include "backend.h"

#include "backhaul.h"
#include "approved_links.h"
#include "contact_intent.h"
#include "cost_model.h"
#include "load_share.h"
#include "local_storage.h"
#include "load_filters.h"
#include "route.h"
#include "server_settings.h"
#include "safer_lookup.h"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
constexpr int kMaxResponseBytes = Backend::MaxResponseBytes;
constexpr int kMaxLoads = 5000;
constexpr int kMaxRouteCache = Backend::RouteCacheMax;
constexpr qint64 kRouteCacheTtlMs = Backend::RouteCacheTtlMs;
constexpr const char *kOsmAttributionUrl = "https://www.openstreetmap.org/copyright";

QString clip(const QString &value, int limit = 2000) {
    return value.size() <= limit ? value : value.left(limit);
}

QString textValue(const QJsonObject &object, const char *key) {
    const QJsonValue value = object.value(QLatin1String(key));
    if (value.isString()) return clip(value.toString());
    if (value.isDouble()) return QString::number(value.toInt());
    if (value.isBool()) return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    return {};
}

int intValue(const QJsonObject &object, const char *key) {
    return object.value(QLatin1String(key)).toInt(0);
}

bool boolValue(const QJsonObject &object, const char *key) {
    return object.value(QLatin1String(key)).toBool(false);
}

QVariant coordinateValue(const QJsonObject &object, const char *key) {
    const QJsonValue value = object.value(QLatin1String(key));
    return value.isDouble() ? QVariant(value.toDouble()) : QVariant();
}

QString lower(const QString &value) {
    return value.trimmed().toLower();
}
} // namespace

Backend::Backend(QObject *parent)
    : QObject(parent)
    , m_cachePath(cachePath()) {
    m_geo = Geo::loadBundled();
    m_mapGeometry = Geo::loadMapGeometryBundled();
    buildMapVariants();
    m_savedStore.load(m_savedIds);
    m_serverUrl = ServerSettings::load();
    m_network.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    QSettings costSettings;
    m_costMiText = costSettings.value(QStringLiteral("v5.costMi"), QStringLiteral("1.85")).toString();
    m_mpgText = costSettings.value(QStringLiteral("v5.mpg"), QString()).toString();
    m_dieselText = costSettings.value(QStringLiteral("v5.diesel"), QString()).toString();
    m_fixedMiText = costSettings.value(QStringLiteral("v5.fixedMi"), QStringLiteral("0")).toString();
    loadCache();
    setStatus(m_all.isEmpty() ? QStringLiteral("No saved copy yet. Refreshing…")
                              : QStringLiteral("Saved copy loaded. Refreshing…"),
              true);
    applyFilters();
}

QUrl Backend::serverEndpoint(const QString &path) const
{
    const QString base = ServerSettings::normalize(m_serverUrl, false);
    if (base.isEmpty()) return {};
    return QUrl(base + path);
}

void Backend::clearServerData()
{
    m_network.clearAccessCache();
    m_all.clear();
    m_visible.clear();
    m_lastPosts = QJsonArray();
    m_cacheSavedAt = 0;
    m_configLoaded = false;
    m_factoringUrl.clear();
    m_expressPayoutEnabled = false;
    m_escrowIsLive = false;
    m_escrowReady = false;
    m_turnstileRequired = true;
    m_challengeUrl = QStringLiteral("/app/challenge");
    m_routeCache.clear();
    m_ratesCache.clear();
    m_routeResult.clear();
    m_ratesResult.clear();
    m_routeError.clear();
    m_ratesError.clear();
    if (!m_cachePath.isEmpty()) QFile::remove(m_cachePath);
    emit configLoadedChanged();
    emit configChanged();
    emit visibleChanged();
    emit countsChanged();
    emit routeResultChanged();
    emit routeErrorChanged();
    emit ratesResultChanged();
    emit ratesErrorChanged();
    applyFilters();
}

bool Backend::saveServerUrl(const QString &raw)
{
    m_serverTestState = QStringLiteral("idle");
    m_testingServer = false;
    const QString clean = ServerSettings::normalize(raw, false);
    if (clean.isEmpty()) {
        m_serverError = QStringLiteral("Enter a valid HTTPS server URL.");
        emit serverChanged();
        return false;
    }
    m_serverError.clear();
    if (clean == m_serverUrl) {
        emit serverChanged();
        return true;
    }
    if (!ServerSettings::save(clean)) {
        m_serverError = QStringLiteral("Enter a valid HTTPS server URL.");
        emit serverChanged();
        return false;
    }
    m_serverUrl = clean;
    clearServerData();
    emit serverChanged();
    refresh();
    return true;
}

void Backend::resetServerUrl()
{
    ServerSettings::reset();
    m_serverUrl = QString::fromLatin1(ServerSettings::kDefault);
    m_serverError.clear();
    m_serverTestState = QStringLiteral("idle");
    m_testingServer = false;
    clearServerData();
    emit serverChanged();
    refresh();
}

void Backend::resetServerTestState()
{
    m_testingServer = false;
    if (m_serverTestState == QStringLiteral("idle")) return;
    m_serverTestState = QStringLiteral("idle");
    emit serverChanged();
}

void Backend::testServer()
{
    if (m_testingServer) return;
    m_testingServer = true;
    m_serverTestState = QStringLiteral("loading");
    emit serverChanged();
    fetchConfig();
}

int Backend::powerOnlyCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::normalizeEquipment(item.toMap().value(QStringLiteral("equip")).toString())
            == QLatin1String("power only")) {
            ++count;
        }
    }
    return count;
}

int Backend::boxTruckCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::normalizeEquipment(item.toMap().value(QStringLiteral("equip")).toString())
            == QLatin1String("box truck")) {
            ++count;
        }
    }
    return count;
}

int Backend::dryVanCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::normalizeEquipment(item.toMap().value(QStringLiteral("equip")).toString())
            == QLatin1String("dry van")) {
            ++count;
        }
    }
    return count;
}

int Backend::reeferCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::normalizeEquipment(item.toMap().value(QStringLiteral("equip")).toString())
            == QLatin1String("reefer")) {
            ++count;
        }
    }
    return count;
}

int Backend::flatbedCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::normalizeEquipment(item.toMap().value(QStringLiteral("equip")).toString())
            == QLatin1String("flatbed")) {
            ++count;
        }
    }
    return count;
}

int Backend::hotshotCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::normalizeEquipment(item.toMap().value(QStringLiteral("equip")).toString())
            == QLatin1String("hotshot")) {
            ++count;
        }
    }
    return count;
}

int Backend::stepDeckCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::normalizeEquipment(item.toMap().value(QStringLiteral("equip")).toString())
            == QLatin1String("step deck")) {
            ++count;
        }
    }
    return count;
}

int Backend::straightTruckCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::normalizeEquipment(item.toMap().value(QStringLiteral("equip")).toString())
            == QLatin1String("straight truck")) {
            ++count;
        }
    }
    return count;
}

int Backend::cargoVanCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::normalizeEquipment(item.toMap().value(QStringLiteral("equip")).toString())
            == QLatin1String("cargo van")) {
            ++count;
        }
    }
    return count;
}

int Backend::sprinterVanCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::normalizeEquipment(item.toMap().value(QStringLiteral("equip")).toString())
            == QLatin1String("sprinter van")) {
            ++count;
        }
    }
    return count;
}

int Backend::unpricedCount() const {
    return m_all.size() - ratedCount();
}

int Backend::ratedCount() const {
    int count = 0;
    for (const QVariant &item : m_all) {
        if (LoadFilters::rated(item.toMap())) ++count;
    }
    return count;
}

QString Backend::approvalDisclaimer() const {
    return QStringLiteral(
        "Trackwell Logistics is an independent US freight dispatch agency. "
        "Rates and loads are subject to confirmation.");
}

QString Backend::escrowDisclaimer() const {
    return QStringLiteral(
        "Escrow is not live on this board; Net-30 USD settles directly between poster and carrier.");
}

QVariantList Backend::savedIds() const {
    QVariantList result;
    result.reserve(m_savedIds.size());
    for (int id : m_savedIds) result.append(id);
    return result;
}

bool Backend::isSaved(int id) const {
    return m_savedIds.contains(id);
}

void Backend::setSavedOnly(bool savedOnly) {
    if (m_savedOnly == savedOnly) return;
    m_savedOnly = savedOnly;
    emit savedOnlyChanged();
    applyFilters();
}

void Backend::toggleSaved(int id) {
    if (id <= 0) return;
    QList<int> next = m_savedIds;
    const bool removed = next.removeAll(id) > 0;
    if (!removed) {
        if (next.contains(id)) return;
        next.append(id);
    }
    next = SavedStore::bounded(next);
    if (!m_savedStore.save(next)) return;
    m_savedIds = next;
    emit savedChanged();
    if (m_savedOnly) applyFilters();
}

QVariantMap Backend::loadById(int id) const {
    for (const QVariant &item : m_all) {
        const QVariantMap load = item.toMap();
        if (load.value(QStringLiteral("id")).toInt() == id) return load;
    }
    return {};
}

QVariantList Backend::backhauls(int id) const {
    const QVariantMap seed = loadById(id);
    if (seed.isEmpty()) return {};

    QList<QVariantMap> loads;
    loads.reserve(m_all.size());
    for (const QVariant &item : m_all) loads.append(item.toMap());

    const QList<BackhaulMatch> matches = Backhaul::find(seed, loads, QDate::currentDate(),
                                                        Backhaul::DefaultWindowDays,
                                                        Backhaul::DefaultRadiusMiles,
                                                        m_geo ? &*m_geo : nullptr);
    QVariantList result;
    result.reserve(matches.size());
    for (const BackhaulMatch &match : matches) {
        QVariantMap item;
        item.insert(QStringLiteral("load"), match.load);
        item.insert(QStringLiteral("exactCity"), match.exactCity);
        item.insert(QStringLiteral("sameState"), match.sameState);
        item.insert(QStringLiteral("pickupKnown"), match.pickupKnown);
        item.insert(QStringLiteral("fallback"), match.fallback);
        if (match.hasDistance) {
            item.insert(QStringLiteral("distanceMiles"), match.distanceMiles);
        } else {
            item.insert(QStringLiteral("distanceMiles"), QVariant());
        }
        result.append(item);
    }
    return result;
}

QVariantList Backend::backhaulsQuery(const QString &origin,
                                      const QString &returnToward,
                                      int radiusMiles,
                                      const QString &equipment,
                                      int sourceId) const {
    QList<QVariantMap> loads;
    loads.reserve(m_all.size());
    for (const QVariant &item : m_all) loads.append(item.toMap());
    const QList<BackhaulMatch> matches = Backhaul::findCustom(
        origin, returnToward, radiusMiles, equipment, sourceId, loads,
        m_geo ? &*m_geo : nullptr);
    QVariantList result;
    result.reserve(matches.size());
    for (const BackhaulMatch &match : matches) {
        QVariantMap item;
        item.insert(QStringLiteral("load"), match.load);
        item.insert(QStringLiteral("exactCity"), match.exactCity);
        item.insert(QStringLiteral("sameState"), match.sameState);
        item.insert(QStringLiteral("pickupKnown"), match.pickupKnown);
        item.insert(QStringLiteral("fallback"), match.fallback);
        item.insert(QStringLiteral("headsBack"), match.headsBack);
        if (match.hasDistance) item.insert(QStringLiteral("distanceMiles"), match.distanceMiles);
        else item.insert(QStringLiteral("distanceMiles"), QVariant());
        result.append(item);
    }
    return result;
}

void Backend::hideLoad(int id) {
    if (id <= 0 || m_hidden.contains(id)) return;
    m_hidden.insert(id);
    emit hiddenChanged();
    applyFilters();
}

bool Backend::isHidden(int id) const {
    return m_hidden.contains(id);
}

QVariantMap Backend::truckMath(int id) const {
    const QVariantMap load = loadById(id);
    if (load.isEmpty()) return {};
    CostSettings settings{m_costMiText, m_mpgText, m_dieselText, m_fixedMiText};
    return CostModel::mathFor(load, m_geo ? &*m_geo : nullptr, settings);
}

void Backend::setCostMiText(const QString &text) {
    if (m_costMiText == text) return;
    m_costMiText = text;
    QSettings().setValue(QStringLiteral("v5.costMi"), text);
    ++m_costRevision;
    emit costChanged();
}
void Backend::setMpgText(const QString &text) {
    if (m_mpgText == text) return;
    m_mpgText = text;
    QSettings().setValue(QStringLiteral("v5.mpg"), text);
    ++m_costRevision;
    emit costChanged();
}
void Backend::setDieselText(const QString &text) {
    if (m_dieselText == text) return;
    m_dieselText = text;
    QSettings().setValue(QStringLiteral("v5.diesel"), text);
    ++m_costRevision;
    emit costChanged();
}
void Backend::setFixedMiText(const QString &text) {
    if (m_fixedMiText == text) return;
    m_fixedMiText = text;
    QSettings().setValue(QStringLiteral("v5.fixedMi"), text);
    ++m_costRevision;
    emit costChanged();
}

QString Backend::validatedTelUri(const QVariantMap &load) {
    return ContactIntent::telUri(load.value(QStringLiteral("brokerPhone")).toString());
}

QString Backend::validatedEmailUri(const QVariantMap &load) {
    return ContactIntent::mailtoUri(load.value(QStringLiteral("brokerEmail")).toString());
}

int Backend::hiddenCount() const {
    return m_hidden.size();
}

bool Backend::openCall(int id) {
    const QVariantMap load = loadById(id);
    if (load.isEmpty()) return false;
    const QString uri = validatedTelUri(load);
    if (uri.isEmpty()) return false;
    return QDesktopServices::openUrl(QUrl(uri, QUrl::StrictMode));
}

bool Backend::openEmail(int id) {
    const QVariantMap load = loadById(id);
    if (load.isEmpty()) return false;
    const QString uri = validatedEmailUri(load);
    if (uri.isEmpty()) return false;
    return QDesktopServices::openUrl(QUrl(uri, QUrl::StrictMode));
}

void Backend::copyLoadSummary(int id) {
    const QVariantMap load = loadById(id);
    if (load.isEmpty() || !QGuiApplication::clipboard()) return;
    QGuiApplication::clipboard()->setText(LoadShare::text(load));
}

QString Backend::routeKey(const QVariantMap &load) {
    return (load.value(QStringLiteral("origin")).toString().trimmed().toLower()
            + QLatin1Char('|')
            + load.value(QStringLiteral("dest")).toString().trimmed().toLower()
            + QLatin1Char('|')
            + load.value(QStringLiteral("equip")).toString().trimmed().toLower());
}

QVariantMap Backend::cachedRoute(const QString &key) const {
    const auto it = m_routeCache.constFind(key);
    if (it == m_routeCache.constEnd()) return {};
    if (!cacheFresh(it->at, QDateTime::currentMSecsSinceEpoch())) return {};
    return it->value;
}

QVariantMap Backend::cachedRates(const QString &key) const {
    const auto it = m_ratesCache.constFind(key);
    if (it == m_ratesCache.constEnd()) return {};
    if (!cacheFresh(it->at, QDateTime::currentMSecsSinceEpoch())) return {};
    return it->value;
}

void Backend::storeRoute(const QString &key, const QVariantMap &result) {
    if (key.isEmpty() || result.isEmpty()) return;
    if (m_routeCache.size() >= kMaxRouteCache) {
        qint64 oldest = std::numeric_limits<qint64>::max();
        QString oldestKey;
        for (auto it = m_routeCache.constBegin(); it != m_routeCache.constEnd(); ++it) {
            if (it->at < oldest) {
                oldest = it->at;
                oldestKey = it.key();
            }
        }
        if (!oldestKey.isEmpty()) m_routeCache.remove(oldestKey);
    }
    m_routeCache.insert(key, TimedMap{QDateTime::currentMSecsSinceEpoch(), result});
}

void Backend::storeRates(const QString &key, const QVariantMap &result) {
    if (key.isEmpty() || result.isEmpty()) return;
    if (m_ratesCache.size() >= kMaxRouteCache) {
        qint64 oldest = std::numeric_limits<qint64>::max();
        QString oldestKey;
        for (auto it = m_ratesCache.constBegin(); it != m_ratesCache.constEnd(); ++it) {
            if (it->at < oldest) {
                oldest = it->at;
                oldestKey = it.key();
            }
        }
        if (!oldestKey.isEmpty()) m_ratesCache.remove(oldestKey);
    }
    m_ratesCache.insert(key, TimedMap{QDateTime::currentMSecsSinceEpoch(), result});
}

void Backend::setRouteResult(const QVariantMap &result) {
    m_routeResult = result;
    emit routeResultChanged();
}

void Backend::buildMapVariants() {
    m_mapStates.clear();
    m_mapLakes.clear();
    if (!m_mapGeometry) return;
    for (auto state = m_mapGeometry->states.constBegin();
         state != m_mapGeometry->states.constEnd(); ++state) {
        QVariantList rings;
        for (const QVector<QPointF> &ring : state.value()) {
            QVariantList points;
            for (const QPointF &point : ring) {
                points.append(QVariant::fromValue(QVariantList{point.x(), point.y()}));
            }
            rings.append(QVariant::fromValue(points));
        }
        QVariantMap entry;
        entry.insert(QStringLiteral("abbr"), state.key());
        entry.insert(QStringLiteral("rings"), rings);
        m_mapStates.append(entry);
    }
    for (const QVector<QPointF> &lake : m_mapGeometry->lakes) {
        QVariantList points;
        for (const QPointF &point : lake) {
            points.append(QVariant::fromValue(QVariantList{point.x(), point.y()}));
        }
        m_mapLakes.append(QVariant::fromValue(points));
    }
}

QVariantMap Backend::projectMapPoint(double lat, double lon) const {
    const QPointF point = Geo::projectMapPoint(lat, lon);
    QVariantMap result;
    result.insert(QStringLiteral("x"), point.x());
    result.insert(QStringLiteral("y"), point.y());
    return result;
}

QVariantMap Backend::mapPointForPlace(const QString &place) const {
    const auto point = Geo::coords(m_geo ? &*m_geo : nullptr, place);
    if (!point) return {};
    QVariantMap result = projectMapPoint(point->lat, point->lng);
    result.insert(QStringLiteral("lat"), point->lat);
    result.insert(QStringLiteral("lng"), point->lng);
    return result;
}

QString Backend::stateAt(double x, double y) const {
    return Geo::stateAt(m_mapGeometry ? &*m_mapGeometry : nullptr, x, y);
}

double Backend::radiusPixels(double lat, double radiusMiles) const {
    return Geo::radiusPixels(lat, radiusMiles);
}

void Backend::setRatesResult(const QVariantMap &result) {
    m_ratesResult = result;
    emit ratesResultChanged();
}

bool Backend::routeEligible(int id) const {
    const QVariantMap load = loadById(id);
    if (load.isEmpty()) return false;
    return Route::routeEligibilityNote(load.value(QStringLiteral("origin")).toString(),
                                       load.value(QStringLiteral("dest")).toString(),
                                       load.value(QStringLiteral("equip")).toString()).isEmpty();
}

QString Backend::routeEligibilityNote(int id) const {
    const QVariantMap load = loadById(id);
    if (load.isEmpty()) return QStringLiteral("Select a load first.");
    return Route::routeEligibilityNote(load.value(QStringLiteral("origin")).toString(),
                                       load.value(QStringLiteral("dest")).toString(),
                                       load.value(QStringLiteral("equip")).toString());
}

void Backend::requestRoute(int id) {
    const QVariantMap load = loadById(id);
    if (load.isEmpty()) {
        m_routeError = QStringLiteral("Select a load first.");
        emit routeErrorChanged();
        return;
    }
    const QString origin = load.value(QStringLiteral("origin")).toString().trimmed();
    const QString dest = load.value(QStringLiteral("dest")).toString().trimmed();
    const QString equipment = Route::canonicalEquipment(
        load.value(QStringLiteral("equip")).toString());
    const QString eligibility = Route::routeEligibilityNote(origin, dest, equipment);
    if (!eligibility.isEmpty()) {
        m_routeError = eligibility;
        emit routeErrorChanged();
        return;
    }
    if (m_routeLoading) return;

    const QString key = routeKey(load);
    const QVariantMap cached = cachedRoute(key);
    if (!cached.isEmpty()) {
        m_routeError.clear();
        emit routeErrorChanged();
        setRouteResult(cached);
        return;
    }

    m_routeLoading = true;
    m_routeError.clear();
    emit routeLoadingChanged();
    emit routeErrorChanged();

    QUrl url = serverEndpoint(QStringLiteral("/api/route"));
    if (url.isEmpty()) {
        m_routeLoading = false;
        m_routeError = QStringLiteral("Route estimate unavailable.");
        emit routeLoadingChanged();
        emit routeErrorChanged();
        return;
    }
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("origin"), origin);
    query.addQueryItem(QStringLiteral("dest"), dest);
    query.addQueryItem(QStringLiteral("equipment"), equipment);
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) TLC-Loads-Linux/0.4.1"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_network.get(request);
    m_routeReply = reply;
    reply->setProperty("tlcTooLarge", false);
    connect(reply, &QObject::destroyed, this, [this, reply]() {
        forgetReplyForTest(reply, m_replyBuffers, m_routeReply, m_ratesReply);
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (!appendReplyChunk(reply)) {
            reply->setProperty("tlcTooLarge", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, id]() {
        const QByteArray bytes = finishReply(reply);
        m_routeLoading = false;
        emit routeLoadingChanged();
        if (reply->property("tlcTooLarge").toBool()
            || contentLengthTooLarge(
                reply->header(QNetworkRequest::ContentLengthHeader).toLongLong())
            || bytes.size() > kMaxResponseBytes) {
            m_routeError = QStringLiteral("Route response exceeded the safe size limit.");
        } else if (reply->error() != QNetworkReply::NoError) {
            m_routeError = QStringLiteral("Route estimate unavailable. Check the network and retry.");
        } else {
            Route::Result result;
            QString error;
            if (Route::parseRoute(bytes, result, error)) {
                QVariantMap value = Route::routeVariant(result);
                value.insert(QStringLiteral("loadId"), id);
                storeRoute(key, value);
                m_routeError.clear();
                setRouteResult(value);
            } else {
                m_routeError = QStringLiteral("Route estimate unavailable.");
            }
        }
        emit routeErrorChanged();
        if (m_routeReply == reply) m_routeReply = nullptr;
        reply->deleteLater();
    });
}

QString Backend::ratesRequestEquipment(const QString &equipment) {
    const QString trimmed = equipment.trimmed();
    return trimmed.isEmpty() ? QStringLiteral("All") : trimmed;
}

bool Backend::ratesShouldFallbackToAll(const QString &equipment, int httpStatus, bool isFallback) {
    if (isFallback || httpStatus != 400) return false;
    const QString e = ratesRequestEquipment(equipment);
    return e != QLatin1String("All") && e != QLatin1String("Box Truck")
        && e != QLatin1String("Power Only");
}

void Backend::requestRates(int id) {
    const QVariantMap load = loadById(id);
    if (load.isEmpty()) {
        m_ratesError = QStringLiteral("Select a load first.");
        emit ratesErrorChanged();
        return;
    }
    const QString key = routeKey(load);
    const QVariantMap cached = cachedRates(key);
    if (!cached.isEmpty()) {
        m_ratesError.clear();
        emit ratesErrorChanged();
        setRatesResult(cached);
        return;
    }
    if (m_ratesLoading) return;

    m_ratesLoading = true;
    m_ratesError.clear();
    emit ratesLoadingChanged();
    emit ratesErrorChanged();

    const QString equipment = ratesRequestEquipment(load.value(QStringLiteral("equip")).toString());
    sendRatesRequest(id, load, key, equipment, false);
}

void Backend::sendRatesRequest(int id, const QVariantMap &load, const QString &key,
                               const QString &equipment, bool isFallback) {
    QUrl url = serverEndpoint(QStringLiteral("/api/rates"));
    if (url.isEmpty()) {
        m_ratesLoading = false;
        m_ratesError = QStringLiteral("Observed rates unavailable.");
        emit ratesLoadingChanged();
        emit ratesErrorChanged();
        return;
    }
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("origin"),
                       load.value(QStringLiteral("origin")).toString());
    query.addQueryItem(QStringLiteral("dest"),
                       load.value(QStringLiteral("dest")).toString());
    query.addQueryItem(QStringLiteral("equipment"), equipment);
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) TLC-Loads-Linux/0.4.1"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_network.get(request);
    m_ratesReply = reply;
    reply->setProperty("tlcTooLarge", false);
    reply->setProperty("tlcRatesFallback", isFallback);
    connect(reply, &QObject::destroyed, this, [this, reply]() {
        forgetReplyForTest(reply, m_replyBuffers, m_routeReply, m_ratesReply);
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (!appendReplyChunk(reply)) {
            reply->setProperty("tlcTooLarge", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, id, load, equipment, isFallback]() {
        const QByteArray bytes = finishReply(reply);
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        // Brief 333: older deployments accept only All/Box Truck/Power Only.
        // A non-legacy board equipment value gets one clean fallback to All so
        // Rate Check never shows the generic unavailable error.
        if (ratesShouldFallbackToAll(equipment, httpStatus, isFallback)) {
            if (m_ratesReply == reply) m_ratesReply = nullptr;
            reply->deleteLater();
            sendRatesRequest(id, load, key, QStringLiteral("All"), true);
            return;
        }
        m_ratesLoading = false;
        emit ratesLoadingChanged();
        if (reply->property("tlcTooLarge").toBool()
            || contentLengthTooLarge(
                reply->header(QNetworkRequest::ContentLengthHeader).toLongLong())
            || bytes.size() > kMaxResponseBytes) {
            m_ratesError = QStringLiteral("Rate response exceeded the safe size limit.");
        } else if (reply->error() != QNetworkReply::NoError) {
            m_ratesError = QStringLiteral("Observed rates unavailable. Check the network and retry.");
        } else {
            Route::Rates result;
            QString error;
            if (Route::parseRates(bytes, result, error)) {
                QVariantMap value = Route::ratesVariant(result);
                value.insert(QStringLiteral("loadId"), id);
                storeRates(key, value);
                m_ratesError.clear();
                setRatesResult(value);
            } else {
                m_ratesError = QStringLiteral("Observed rates unavailable.");
            }
        }
        emit ratesErrorChanged();
        if (m_ratesReply == reply) m_ratesReply = nullptr;
        reply->deleteLater();
    });
}

QString Backend::saferUrl(int id) const {
    const QVariantMap load = loadById(id);
    return load.isEmpty() ? QString::fromLatin1(SaferLookup::kGeneric)
                          : SaferLookup::url(load);
}

bool Backend::openAllowed(const QString &url, const QString &host,
                          bool allowQuery, bool allowFragment) {
    const QUrl parsed(url, QUrl::StrictMode);
    if (!parsed.isValid() || parsed.scheme() != QLatin1String("https")
        || parsed.host() != host || !parsed.userInfo().isEmpty()
        || parsed.port() != -1) {
        return false;
    }
    if (!allowQuery && parsed.hasQuery()) return false;
    if (!allowFragment && parsed.hasFragment()) return false;
    return QDesktopServices::openUrl(parsed);
}

void Backend::openSafer(int id) {
    const QString url = saferUrl(id);
    if (SaferLookup::allowed(QUrl(url))) {
        openAllowed(url, QString::fromLatin1(SaferLookup::kHost), true, false);
    }
}

void Backend::openFactoring() {
    const QString url = ApprovedLinks::factoring(m_factoringUrl);
    if (!url.isEmpty()) {
        openAllowed(url, QString::fromLatin1(ApprovedLinks::kFactoringHost), false, true);
    }
}

void Backend::openOsmAttribution() {
    openAllowed(QString::fromLatin1(kOsmAttributionUrl),
                QStringLiteral("www.openstreetmap.org"));
}

bool Backend::cacheFresh(qint64 savedAt, qint64 nowMs) {
    if (savedAt <= 0 || nowMs < savedAt) return false;
    return nowMs - savedAt <= RouteCacheTtlMs;
}

bool Backend::wouldExceedSizeLimit(qint64 currentBytes, qint64 incomingBytes) {
    if (currentBytes < 0 || incomingBytes < 0) return true;
    return incomingBytes > MaxResponseBytes - currentBytes;
}

bool Backend::contentLengthTooLarge(qint64 contentLength) {
    return contentLength > MaxResponseBytes;
}

QString Backend::cachePath() {
    const QString override = qEnvironmentVariable("TLC_CACHE_DIR");
    if (!override.isEmpty()) {
        return QDir(override).filePath(QStringLiteral("tlc-loads-linux/posts.json"));
    }
#ifdef Q_OS_WIN
    QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/AppData/Local/tlc-loads/cache");
#else
    QString base = qEnvironmentVariable("XDG_CACHE_HOME");
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    }
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/.cache");
#endif
#ifdef Q_OS_WIN
    return QDir(base).filePath(QStringLiteral("posts.json"));
#else
    return QDir(base).filePath(QStringLiteral("tlc-loads-linux/posts.json"));
#endif
}

QString Backend::normalizedEquipment(const QString &equipment) {
    return LoadFilters::normalizeEquipment(equipment);
}

QString Backend::normalizedEquipmentForTest(const QString &equipment) {
    return normalizedEquipment(equipment);
}

QVariantMap Backend::loadFromObject(const QJsonObject &object) {
    QVariantMap load;
    load.insert(QStringLiteral("id"), intValue(object, "id"));
    load.insert(QStringLiteral("origin"), textValue(object, "origin"));
    load.insert(QStringLiteral("dest"), textValue(object, "dest"));
    load.insert(QStringLiteral("miles"),
                object.value(QLatin1String("miles")).isNull()
                    ? QVariant()
                    : QVariant(intValue(object, "miles")));
    load.insert(QStringLiteral("equip"), textValue(object, "equip"));
    load.insert(QStringLiteral("weight"), textValue(object, "weight"));
    load.insert(QStringLiteral("rate"), intValue(object, "rate"));
    load.insert(QStringLiteral("rateNote"), textValue(object, "rateNote"));
    load.insert(QStringLiteral("pickup"), textValue(object, "pickup"));
    load.insert(QStringLiteral("company"), textValue(object, "company"));
    load.insert(QStringLiteral("truckLength"), textValue(object, "truckLength"));
    load.insert(QStringLiteral("notes"), textValue(object, "notes"));
    load.insert(QStringLiteral("commodity"), textValue(object, "commodity"));
    load.insert(QStringLiteral("boardPoster"), textValue(object, "boardPoster"));
    load.insert(QStringLiteral("sourceRef"), textValue(object, "sourceRef"));
    load.insert(QStringLiteral("terms"), textValue(object, "terms"));
    load.insert(QStringLiteral("net30"), boolValue(object, "net30"));
    load.insert(QStringLiteral("boosted"), boolValue(object, "boosted"));
    load.insert(QStringLiteral("dot"), textValue(object, "dot"));
    load.insert(QStringLiteral("mc"), textValue(object, "mc"));
    load.insert(QStringLiteral("brokerDot"), textValue(object, "brokerDot"));
    load.insert(QStringLiteral("brokerMc"), textValue(object, "brokerMc"));
    load.insert(QStringLiteral("originPoster"), textValue(object, "originPoster"));
    load.insert(QStringLiteral("originLat"), coordinateValue(object, "originLat"));
    load.insert(QStringLiteral("originLng"), coordinateValue(object, "originLng"));
    load.insert(QStringLiteral("destLat"), coordinateValue(object, "destLat"));
    load.insert(QStringLiteral("destLng"), coordinateValue(object, "destLng"));
    load.insert(QStringLiteral("brokerPhone"), textValue(object, "brokerPhone"));
    load.insert(QStringLiteral("brokerEmail"), textValue(object, "brokerEmail"));
    load.insert(QStringLiteral("status"), textValue(object, "status"));
    load.insert(QStringLiteral("isNew"), boolValue(object, "isNew"));
    load.insert(QStringLiteral("postedMinutesAgo"), intValue(object, "postedMinutesAgo"));
    load.insert(QStringLiteral("createdAt"), textValue(object, "created_at"));
    return load;
}

bool Backend::parsePosts(const QByteArray &json, QVariantList &out, QString &error) {
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        error = QStringLiteral("Invalid posts document");
        return false;
    }
    const QJsonArray posts = document.object().value(QStringLiteral("posts")).toArray();
    if (!document.object().value(QStringLiteral("ok")).toBool(false) || posts.isEmpty()) {
        error = QStringLiteral("Posts document has no loads");
        return false;
    }
    if (posts.size() > kMaxLoads) {
        error = QStringLiteral("Posts document exceeds load limit");
        return false;
    }
    QVariantList parsed;
    parsed.reserve(posts.size());
    for (const QJsonValue &value : posts) {
        if (!value.isObject()) {
            error = QStringLiteral("Posts document contains a non-object load");
            return false;
        }
        parsed.append(loadFromObject(value.toObject()));
    }
    out = parsed;
    error.clear();
    return true;
}

bool Backend::parseConfig(const QByteArray &json) {
    QString factoring;
    bool express = false;
    return parseConfig(json, factoring, express);
}

bool Backend::parseConfig(const QByteArray &json, QString &factoringUrl,
                          bool &expressPayoutEnabled) {
    factoringUrl.clear();
    expressPayoutEnabled = false;
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        return false;
    }
    const QJsonObject object = document.object();
    factoringUrl = ApprovedLinks::factoring(
        object.value(QStringLiteral("factoringUrl")).toString());
    expressPayoutEnabled =
        object.value(QStringLiteral("expressPayoutEnabled")).toBool(false);
    return true;
}

QVariantList Backend::withoutHidden(const QVariantList &loads,
                                    const QSet<int> &hidden) {
    if (hidden.isEmpty()) return loads;
    QVariantList result;
    result.reserve(loads.size());
    for (const QVariant &item : loads) {
        if (!hidden.contains(item.toMap().value(QStringLiteral("id")).toInt())) {
            result.append(item);
        }
    }
    return result;
}

QVariantList Backend::filterAndSort(const QVariantList &loads,
                                    const QString &query,
                                    const QString &equipment,
                                    bool ratedOnly,
                                    const QString &sortMode,
                                    bool unpricedOnly) {
    LoadFilters::Options options;
    options.query = query;
    options.equipment = equipment;
    options.ratedOnly = ratedOnly;
    options.unpricedOnly = unpricedOnly;
    options.sort = sortMode;
    options.today = LoadFilters::todayNy();
    return LoadFilters::filterAndSort(loads, options).loads;
}

int Backend::pickupRank(const QString &pickup) {
    const QDate today = LoadFilters::todayNy();
    const auto date = LoadFilters::parsePickupDate(pickup, today);
    if (!date) return std::numeric_limits<int>::max();
    return date->year() * 10000 + date->month() * 100 + date->day();
}

void Backend::applyFilters() {
    QVariantList candidates;
    candidates.reserve(m_all.size());
    for (const QVariant &item : m_all) {
        const int id = item.toMap().value(QStringLiteral("id")).toInt();
        if (m_savedOnly && !m_savedIds.contains(id)) continue;
        candidates.append(item);
    }
    candidates = withoutHidden(candidates, m_hidden);

    LoadFilters::Options options;
    options.query = m_query;
    options.equipment = m_equipment;
    options.loadSize = m_loadSize;
    options.pickupWindow = m_pickupWindow;
    options.sort = m_sortMode;
    options.ratedOnly = m_ratedOnly;
    options.unpricedOnly = m_unpricedOnly;
    bool maxLengthOk = false;
    options.maxLengthFt = m_maxLengthText.toInt(&maxLengthOk);
    if (!maxLengthOk) options.maxLengthFt = LoadFilters::DefaultMaxLengthFt;
    bool maxWeightOk = false;
    options.maxWeightLbs = m_maxWeightText.toInt(&maxWeightOk);
    if (!maxWeightOk) options.maxWeightLbs = LoadFilters::DefaultMaxWeightLbs;
    bool minRpmOk = false;
    const double minRpm = m_minRpmText.toDouble(&minRpmOk);
    if (minRpmOk && std::isfinite(minRpm) && minRpm > 0.0) options.minRpm = minRpm;
    options.today = LoadFilters::todayNy();
    options.geo = m_geo ? &*m_geo : nullptr;
    options.origin = m_originText;
    options.originRadiusMiles = m_originRadiusText.toInt();
    options.dest = m_destText;
    options.destRadiusMiles = m_destRadiusText.toInt();

    const LoadFilters::Result result = LoadFilters::filterAndSort(candidates, options);
    m_visible = result.loads;
    m_blankLengthHidden = result.stats.blankLengthHidden;
    m_blankWeightHidden = result.stats.blankWeightHidden;
    emit visibleChanged();
    emit countsChanged();
    emit filterStatsChanged();
}

void Backend::setQuery(const QString &query) {
    if (m_query == query) return;
    m_query = query;
    emit queryChanged();
    applyFilters();
}

void Backend::setEquipment(const QString &equipment) {
    const QString value = equipment.isEmpty() ? QStringLiteral("All") : equipment;
    if (m_equipment == value) return;
    m_equipment = value;
    emit equipmentChanged();
    applyFilters();
}

void Backend::setLoadSize(const QString &loadSize) {
    const QString value = loadSize.isEmpty() ? QStringLiteral("All") : loadSize;
    if (m_loadSize == value) return;
    m_loadSize = value;
    emit loadSizeChanged();
    applyFilters();
}

void Backend::setPickupWindow(const QString &pickupWindow) {
    const QString value = pickupWindow.isEmpty() ? QStringLiteral("All") : pickupWindow;
    if (m_pickupWindow == value) return;
    m_pickupWindow = value;
    emit pickupWindowChanged();
    applyFilters();
}

void Backend::setMaxLengthText(const QString &maxLengthText) {
    if (m_maxLengthText == maxLengthText) return;
    m_maxLengthText = maxLengthText;
    emit maxLengthTextChanged();
    applyFilters();
}

void Backend::setMaxWeightText(const QString &maxWeightText) {
    if (m_maxWeightText == maxWeightText) return;
    m_maxWeightText = maxWeightText;
    emit maxWeightTextChanged();
    applyFilters();
}

void Backend::setMinRpmText(const QString &minRpmText) {
    if (m_minRpmText == minRpmText) return;
    m_minRpmText = minRpmText;
    emit minRpmTextChanged();
    applyFilters();
}

void Backend::setOriginText(const QString &originText) {
    if (m_originText == originText) return;
    m_originText = originText;
    emit originTextChanged();
    applyFilters();
}

void Backend::setOriginRadiusText(const QString &originRadiusText) {
    if (m_originRadiusText == originRadiusText) return;
    m_originRadiusText = originRadiusText;
    emit originRadiusTextChanged();
    applyFilters();
}

void Backend::setDestText(const QString &destText) {
    if (m_destText == destText) return;
    m_destText = destText;
    emit destTextChanged();
    applyFilters();
}

void Backend::setDestRadiusText(const QString &destRadiusText) {
    if (m_destRadiusText == destRadiusText) return;
    m_destRadiusText = destRadiusText;
    emit destRadiusTextChanged();
    applyFilters();
}

void Backend::resetFilters() {
    m_query.clear();
    m_equipment = QStringLiteral("All");
    m_loadSize = QStringLiteral("All");
    m_pickupWindow = QStringLiteral("All");
    m_maxLengthText = QStringLiteral("53");
    m_maxWeightText = QStringLiteral("48000");
    m_minRpmText.clear();
    m_originText.clear();
    m_originRadiusText.clear();
    m_destText.clear();
    m_destRadiusText.clear();
    m_ratedOnly = false;
    m_unpricedOnly = false;
    m_savedOnly = false;
    m_sortMode = QStringLiteral("Newest");
    emit queryChanged();
    emit equipmentChanged();
    emit loadSizeChanged();
    emit pickupWindowChanged();
    emit maxLengthTextChanged();
    emit maxWeightTextChanged();
    emit minRpmTextChanged();
    emit originTextChanged();
    emit originRadiusTextChanged();
    emit destTextChanged();
    emit destRadiusTextChanged();
    emit ratedOnlyChanged();
    emit unpricedOnlyChanged();
    emit savedOnlyChanged();
    emit sortModeChanged();
    applyFilters();
}

void Backend::setRatedOnly(bool ratedOnly) {
    if (m_ratedOnly == ratedOnly) return;
    m_ratedOnly = ratedOnly;
    if (m_ratedOnly && m_unpricedOnly) {
        m_unpricedOnly = false;
        emit unpricedOnlyChanged();
    }
    emit ratedOnlyChanged();
    applyFilters();
}

void Backend::setUnpricedOnly(bool unpricedOnly) {
    if (m_unpricedOnly == unpricedOnly) return;
    m_unpricedOnly = unpricedOnly;
    if (m_unpricedOnly && m_ratedOnly) {
        m_ratedOnly = false;
        emit ratedOnlyChanged();
    }
    emit unpricedOnlyChanged();
    applyFilters();
}

void Backend::setSortMode(const QString &sortMode) {
    if (m_sortMode == sortMode) return;
    m_sortMode = sortMode;
    emit sortModeChanged();
    applyFilters();
}

void Backend::setStatus(const QString &text, bool offline) {
    const bool changed = m_statusText != text || m_offline != offline;
    m_statusText = text;
    m_offline = offline;
    if (changed) emit statusChanged();
}

void Backend::loadCache() {
    QByteArray bytes;
    bool exists = false;
    QString error;
    if (!LocalStorage::readFile(m_cachePath, MaxResponseBytes, bytes, &exists, &error)) {
        return;
    }
    if (!exists || bytes.isEmpty()) return;
    if (bytes.size() > kMaxResponseBytes) return;

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) return;

    const QJsonObject root = document.object();
    const QJsonArray posts = root.value(QStringLiteral("posts")).toArray();
    if (posts.isEmpty() || posts.size() > kMaxLoads) return;

    QVariantList cached;
    for (const QJsonValue &value : posts) {
        if (!value.isObject()) return;
        cached.append(loadFromObject(value.toObject()));
    }
    m_all = cached;
    m_lastPosts = posts;
    m_cacheSavedAt = static_cast<qint64>(root.value(QStringLiteral("savedAt")).toDouble(0));
    if (m_cacheSavedAt <= 0) {
        m_cacheSavedAt = QFileInfo(m_cachePath).lastModified().toMSecsSinceEpoch();
    }
    applyFilters();
    setStatus(QStringLiteral("Saved copy from %1. Refreshing…")
                  .arg(QDateTime::fromMSecsSinceEpoch(m_cacheSavedAt).toString(QStringLiteral("HH:mm"))),
              true);
}

bool Backend::writePrivateFile(const QString &path, const QByteArray &bytes) {
    if (path.isEmpty()) return false;
    return LocalStorage::writeFileAtomic(path, bytes);
}

bool Backend::saveCache() {
    if (m_lastPosts.isEmpty()) return false;

    QJsonObject root;
    root.insert(QStringLiteral("savedAt"),
                static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
    root.insert(QStringLiteral("posts"), m_lastPosts);

    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (!writePrivateFile(m_cachePath, bytes)) return false;
    m_cacheSavedAt = QDateTime::currentMSecsSinceEpoch();
    return true;
}

bool Backend::appendReplyChunkToBuffer(QNetworkReply *reply,
                                       QHash<QNetworkReply *, QByteArray> &buffers,
                                       qint64 maxBytes) {
    if (!reply || maxBytes <= 0) return false;
    const qint64 declaredLength =
        reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
    if (declaredLength > maxBytes) return false;

    QByteArray &buffer = buffers[reply];
    if (buffer.size() > maxBytes) return false;
    const qint64 available = reply->bytesAvailable();
    if (available < 0 || available > maxBytes - buffer.size()) return false;

    const QByteArray chunk = reply->readAll();
    if (chunk.size() > maxBytes - buffer.size()) return false;
    buffer.append(chunk);
    return true;
}

bool Backend::appendReplyChunk(QNetworkReply *reply) {
    return appendReplyChunkToBuffer(reply, m_replyBuffers, kMaxResponseBytes);
}

QByteArray Backend::finishReplyBuffer(QNetworkReply *reply,
                                      QHash<QNetworkReply *, QByteArray> &buffers,
                                      qint64 maxBytes) {
    if (!reply) return {};
    if (!reply->property("tlcTooLarge").toBool()
        && reply->error() == QNetworkReply::NoError) {
        if (!appendReplyChunkToBuffer(reply, buffers, maxBytes)) {
            reply->setProperty("tlcTooLarge", true);
            reply->abort();
        }
    }
    return buffers.take(reply);
}

QByteArray Backend::finishReply(QNetworkReply *reply) {
    return finishReplyBuffer(reply, m_replyBuffers, kMaxResponseBytes);
}

QByteArray Backend::finishReplyForTest(QNetworkReply *reply,
                                       QHash<QNetworkReply *, QByteArray> &buffers,
                                       qint64 maxBytes) {
    return finishReplyBuffer(reply, buffers, maxBytes);
}

void Backend::forgetReplyForTest(QNetworkReply *reply,
                                 QHash<QNetworkReply *, QByteArray> &buffers,
                                 QNetworkReply *&routeReply,
                                 QNetworkReply *&ratesReply) {
    buffers.remove(reply);
    if (routeReply == reply) routeReply = nullptr;
    if (ratesReply == reply) ratesReply = nullptr;
}

void Backend::handlePosts(QNetworkReply *reply, const QByteArray &bytes) {
    m_refreshing = false;
    emit refreshingChanged();

    if (reply->property("tlcTooLarge").toBool()
        || contentLengthTooLarge(
            reply->header(QNetworkRequest::ContentLengthHeader).toLongLong())) {
        setStatus(QStringLiteral("Board response exceeded the safe size limit."), true);
        return;
    }

    if (reply->error() != QNetworkReply::NoError) {
        setStatus(m_all.isEmpty()
                      ? QStringLiteral("No connection and no saved copy. Check the network and retry.")
                      : QStringLiteral("Offline — showing saved copy."),
                  true);
        return;
    }

    if (bytes.size() > kMaxResponseBytes) {
        setStatus(QStringLiteral("Board response exceeded the safe size limit."), true);
        return;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setStatus(QStringLiteral("Board response was unreadable. Showing saved copy."), true);
        return;
    }

    QVariantList parsed;
    QString error;
    if (!parsePosts(bytes, parsed, error)) {
        setStatus(QStringLiteral("Board response was unreadable. Showing saved copy."), true);
        return;
    }

    m_all = parsed;
    m_lastPosts = document.object().value(QStringLiteral("posts")).toArray();
    saveCache();
    setStatus(QStringLiteral("Live board · %1 loads").arg(m_all.size()), false);
    applyFilters();
    fetchConfig();
}

void Backend::refresh() {
    if (m_refreshing) return;
    m_refreshing = true;
    emit refreshingChanged();

    const QUrl postsUrl = serverEndpoint(QStringLiteral("/api/posts?limit=5000"));
    if (postsUrl.isEmpty()) {
        m_refreshing = false;
        emit refreshingChanged();
        setStatus(QStringLiteral("Server URL is invalid."), true);
        return;
    }
    QNetworkRequest request(postsUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) TLC-Loads-Linux/0.4.1"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_network.get(request);
    reply->setProperty("tlcTooLarge", false);
    connect(reply, &QObject::destroyed, this, [this, reply]() {
        forgetReplyForTest(reply, m_replyBuffers, m_routeReply, m_ratesReply);
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (!appendReplyChunk(reply)) {
            reply->setProperty("tlcTooLarge", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray bytes = finishReply(reply);
        handlePosts(reply, bytes);
        reply->deleteLater();
    });
}

void Backend::fetchConfig() {
    const QUrl configUrl = serverEndpoint(QStringLiteral("/api/config"));
    if (configUrl.isEmpty()) {
        m_configLoaded = false;
        m_factoringUrl.clear();
        m_expressPayoutEnabled = false;
        m_escrowIsLive = false;
        m_escrowReady = false;
        m_turnstileRequired = true;
        m_challengeUrl = QStringLiteral("/app/challenge");
        m_serverTestState = m_testingServer ? QStringLiteral("failed") : m_serverTestState;
        m_testingServer = false;
        emit configLoadedChanged();
        emit configChanged();
        emit serverChanged();
        return;
    }
    QNetworkRequest request(configUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) TLC-Loads-Linux/0.4.1"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(10000);
    QNetworkReply *reply = m_network.get(request);
    reply->setProperty("tlcTooLarge", false);
    connect(reply, &QObject::destroyed, this, [this, reply]() {
        forgetReplyForTest(reply, m_replyBuffers, m_routeReply, m_ratesReply);
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (!appendReplyChunk(reply)) {
            reply->setProperty("tlcTooLarge", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray bytes = finishReply(reply);
        bool ok = false;
        QString factoring;
        bool express = false;
        bool escrowLive = false;
        bool escrowReady = false;
        bool turnstileRequired = true;
        QString challengeUrl = QStringLiteral("/app/challenge");
        if (reply->error() == QNetworkReply::NoError
            && !reply->property("tlcTooLarge").toBool()
            && !contentLengthTooLarge(
                reply->header(QNetworkRequest::ContentLengthHeader).toLongLong())
            && bytes.size() <= kMaxResponseBytes) {
            ok = parseConfig(bytes, factoring, express);
            if (ok) {
                QJsonParseError parseError{};
                const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
                if (parseError.error == QJsonParseError::NoError
                    && document.isObject()) {
                    const QJsonObject object = document.object();
                    escrowLive =
                        object.value(QStringLiteral("escrowCopyState")).isString()
                        && object.value(QStringLiteral("escrowCopyState")).toString()
                               == QLatin1String("btc_live")
                        && object.value(QStringLiteral("escrowLive")).isBool()
                        && object.value(QStringLiteral("escrowLive")).toBool()
                        && object.value(QStringLiteral("escrowMock")).isBool()
                        && !object.value(QStringLiteral("escrowMock")).toBool();
                    escrowReady = object.value(QStringLiteral("escrowReady")).isBool()
                        && object.value(QStringLiteral("escrowReady")).toBool();
                    turnstileRequired = object.value(QStringLiteral("turnstileRequired")).isBool()
                        ? object.value(QStringLiteral("turnstileRequired")).toBool() : true;
                    const QString configuredChallenge = object.value(QStringLiteral("challengeUrl")).toString();
                    if (configuredChallenge.startsWith(QLatin1Char('/'))
                        && !configuredChallenge.startsWith(QLatin1String("//"))
                        && !configuredChallenge.contains(QLatin1String(".."))
                        && !configuredChallenge.contains(QLatin1Char('?'))
                        && !configuredChallenge.contains(QLatin1Char('#'))
                        && configuredChallenge.size() <= 256) {
                        challengeUrl = configuredChallenge;
                    }
                }
            }
        }
        m_configLoaded = ok;
        m_factoringUrl = ok ? factoring : QString();
        m_expressPayoutEnabled = ok && express;
        m_escrowIsLive = ok && escrowLive;
        m_escrowReady = ok && escrowReady;
        m_turnstileRequired = ok ? turnstileRequired : true;
        m_challengeUrl = ok ? challengeUrl : QStringLiteral("/app/challenge");
        if (m_testingServer) {
            m_serverTestState = ok ? QStringLiteral("ok") : QStringLiteral("failed");
            m_testingServer = false;
        }
        emit configLoadedChanged();
        emit configChanged();
        emit serverChanged();
        reply->deleteLater();
    });
}
