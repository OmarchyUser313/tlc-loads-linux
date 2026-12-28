#pragma once

#include "geo.h"
#include "saved_store.h"

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QSet>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QString>
#include <QUrl>

class QNetworkReply;

class Backend final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList visible READ visible NOTIFY visibleChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QString equipment READ equipment WRITE setEquipment NOTIFY equipmentChanged)
    Q_PROPERTY(QString loadSize READ loadSize WRITE setLoadSize NOTIFY loadSizeChanged)
    Q_PROPERTY(QString pickupWindow READ pickupWindow WRITE setPickupWindow NOTIFY pickupWindowChanged)
    Q_PROPERTY(QString maxLengthText READ maxLengthText WRITE setMaxLengthText NOTIFY maxLengthTextChanged)
    Q_PROPERTY(QString maxWeightText READ maxWeightText WRITE setMaxWeightText NOTIFY maxWeightTextChanged)
    Q_PROPERTY(QString minRpmText READ minRpmText WRITE setMinRpmText NOTIFY minRpmTextChanged)
    Q_PROPERTY(QString originText READ originText WRITE setOriginText NOTIFY originTextChanged)
    Q_PROPERTY(QString originRadiusText READ originRadiusText WRITE setOriginRadiusText NOTIFY originRadiusTextChanged)
    Q_PROPERTY(QString destText READ destText WRITE setDestText NOTIFY destTextChanged)
    Q_PROPERTY(QString destRadiusText READ destRadiusText WRITE setDestRadiusText NOTIFY destRadiusTextChanged)
    Q_PROPERTY(int blankLengthHidden READ blankLengthHidden NOTIFY filterStatsChanged)
    Q_PROPERTY(int blankWeightHidden READ blankWeightHidden NOTIFY filterStatsChanged)
    Q_PROPERTY(bool ratedOnly READ ratedOnly WRITE setRatedOnly NOTIFY ratedOnlyChanged)
    Q_PROPERTY(bool unpricedOnly READ unpricedOnly WRITE setUnpricedOnly NOTIFY unpricedOnlyChanged)
    Q_PROPERTY(bool savedOnly READ savedOnly WRITE setSavedOnly NOTIFY savedOnlyChanged)
    Q_PROPERTY(QString sortMode READ sortMode WRITE setSortMode NOTIFY sortModeChanged)
    Q_PROPERTY(bool refreshing READ refreshing NOTIFY refreshingChanged)
    Q_PROPERTY(bool offline READ offline NOTIFY statusChanged)
    Q_PROPERTY(bool configLoaded READ configLoaded NOTIFY configLoadedChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(int allCount READ allCount NOTIFY countsChanged)
    Q_PROPERTY(int powerOnlyCount READ powerOnlyCount NOTIFY countsChanged)
    Q_PROPERTY(int boxTruckCount READ boxTruckCount NOTIFY countsChanged)
    Q_PROPERTY(int dryVanCount READ dryVanCount NOTIFY countsChanged)
    Q_PROPERTY(int reeferCount READ reeferCount NOTIFY countsChanged)
    Q_PROPERTY(int flatbedCount READ flatbedCount NOTIFY countsChanged)
    Q_PROPERTY(int hotshotCount READ hotshotCount NOTIFY countsChanged)
    Q_PROPERTY(int stepDeckCount READ stepDeckCount NOTIFY countsChanged)
    Q_PROPERTY(int straightTruckCount READ straightTruckCount NOTIFY countsChanged)
    Q_PROPERTY(int cargoVanCount READ cargoVanCount NOTIFY countsChanged)
    Q_PROPERTY(int sprinterVanCount READ sprinterVanCount NOTIFY countsChanged)
    Q_PROPERTY(int unpricedCount READ unpricedCount NOTIFY countsChanged)
    Q_PROPERTY(int ratedCount READ ratedCount NOTIFY countsChanged)
    Q_PROPERTY(int savedCount READ savedCount NOTIFY savedChanged)
    Q_PROPERTY(QVariantList savedIds READ savedIds NOTIFY savedChanged)
    Q_PROPERTY(QString approvalDisclaimer READ approvalDisclaimer CONSTANT)
    Q_PROPERTY(QString escrowDisclaimer READ escrowDisclaimer CONSTANT)
    Q_PROPERTY(bool routeLoading READ routeLoading NOTIFY routeLoadingChanged)
    Q_PROPERTY(QVariantMap routeResult READ routeResult NOTIFY routeResultChanged)
    Q_PROPERTY(QString routeError READ routeError NOTIFY routeErrorChanged)
    Q_PROPERTY(bool mapReady READ mapReady CONSTANT)
    Q_PROPERTY(QVariantList mapStates READ mapStates CONSTANT)
    Q_PROPERTY(QVariantList mapLakes READ mapLakes CONSTANT)
    Q_PROPERTY(bool ratesLoading READ ratesLoading NOTIFY ratesLoadingChanged)
    Q_PROPERTY(QVariantMap ratesResult READ ratesResult NOTIFY ratesResultChanged)
    Q_PROPERTY(QString ratesError READ ratesError NOTIFY ratesErrorChanged)
    Q_PROPERTY(QString factoringUrl READ factoringUrl NOTIFY configChanged)
    Q_PROPERTY(bool expressPayoutEnabled READ expressPayoutEnabled NOTIFY configChanged)
    Q_PROPERTY(bool escrowIsLive READ escrowIsLive NOTIFY configChanged)
    Q_PROPERTY(bool escrowReady READ escrowReady NOTIFY configChanged)
    Q_PROPERTY(bool turnstileRequired READ turnstileRequired NOTIFY configChanged)
    Q_PROPERTY(QString challengeUrl READ challengeUrl NOTIFY configChanged)
    Q_PROPERTY(QString serverUrl READ serverUrl NOTIFY serverChanged)
    Q_PROPERTY(QString serverError READ serverError NOTIFY serverChanged)
    Q_PROPERTY(QString serverTestState READ serverTestState NOTIFY serverChanged)
    Q_PROPERTY(QString costMiText READ costMiText WRITE setCostMiText NOTIFY costChanged)
    Q_PROPERTY(QString mpgText READ mpgText WRITE setMpgText NOTIFY costChanged)
    Q_PROPERTY(QString dieselText READ dieselText WRITE setDieselText NOTIFY costChanged)
    Q_PROPERTY(QString fixedMiText READ fixedMiText WRITE setFixedMiText NOTIFY costChanged)
    Q_PROPERTY(int costRevision READ costRevision NOTIFY costChanged)

public:
    static constexpr qint64 MaxResponseBytes = 8 * 1024 * 1024;
    static constexpr int RouteCacheMax = 64;
    static constexpr qint64 RouteCacheTtlMs = 30LL * 60LL * 1000LL;
    explicit Backend(QObject *parent = nullptr);

    QVariantList visible() const { return m_visible; }
    QString query() const { return m_query; }
    QString equipment() const { return m_equipment; }
    QString loadSize() const { return m_loadSize; }
    QString pickupWindow() const { return m_pickupWindow; }
    QString maxLengthText() const { return m_maxLengthText; }
    QString maxWeightText() const { return m_maxWeightText; }
    QString minRpmText() const { return m_minRpmText; }
    QString originText() const { return m_originText; }
    QString originRadiusText() const { return m_originRadiusText; }
    QString destText() const { return m_destText; }
    QString destRadiusText() const { return m_destRadiusText; }
    int blankLengthHidden() const { return m_blankLengthHidden; }
    int blankWeightHidden() const { return m_blankWeightHidden; }
    bool ratedOnly() const { return m_ratedOnly; }
    bool unpricedOnly() const { return m_unpricedOnly; }
    bool savedOnly() const { return m_savedOnly; }
    QString sortMode() const { return m_sortMode; }
    bool refreshing() const { return m_refreshing; }
    bool offline() const { return m_offline; }
    bool configLoaded() const { return m_configLoaded; }
    QString statusText() const { return m_statusText; }
    int allCount() const { return m_all.size(); }
    int powerOnlyCount() const;
    int boxTruckCount() const;
    int dryVanCount() const;
    int reeferCount() const;
    int flatbedCount() const;
    int hotshotCount() const;
    int stepDeckCount() const;
    int straightTruckCount() const;
    int cargoVanCount() const;
    int sprinterVanCount() const;
    int unpricedCount() const;
    int ratedCount() const;
    int savedCount() const { return m_savedIds.size(); }
    QVariantList savedIds() const;
    QString approvalDisclaimer() const;
    QString escrowDisclaimer() const;
    bool routeLoading() const { return m_routeLoading; }
    QVariantMap routeResult() const { return m_routeResult; }
    QString routeError() const { return m_routeError; }
    bool mapReady() const { return m_mapGeometry.has_value(); }
    QVariantList mapStates() const { return m_mapStates; }
    QVariantList mapLakes() const { return m_mapLakes; }
    bool ratesLoading() const { return m_ratesLoading; }
    QVariantMap ratesResult() const { return m_ratesResult; }
    QString ratesError() const { return m_ratesError; }
    QString factoringUrl() const { return m_factoringUrl; }
    bool expressPayoutEnabled() const { return m_expressPayoutEnabled; }
    bool escrowIsLive() const { return m_escrowIsLive; }
    bool escrowReady() const { return m_escrowReady; }
    bool turnstileRequired() const { return m_turnstileRequired; }
    QString challengeUrl() const { return m_challengeUrl; }
    QString serverUrl() const { return m_serverUrl; }
    QString serverError() const { return m_serverError; }
    QString serverTestState() const { return m_serverTestState; }
    QString costMiText() const { return m_costMiText; }
    QString mpgText() const { return m_mpgText; }
    QString dieselText() const { return m_dieselText; }
    QString fixedMiText() const { return m_fixedMiText; }
    int costRevision() const { return m_costRevision; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setQuery(const QString &query);
    Q_INVOKABLE void setEquipment(const QString &equipment);
    Q_INVOKABLE void setLoadSize(const QString &loadSize);
    Q_INVOKABLE void setPickupWindow(const QString &pickupWindow);
    Q_INVOKABLE void setMaxLengthText(const QString &maxLengthText);
    Q_INVOKABLE void setMaxWeightText(const QString &maxWeightText);
    Q_INVOKABLE void setMinRpmText(const QString &minRpmText);
    Q_INVOKABLE void setOriginText(const QString &originText);
    Q_INVOKABLE void setOriginRadiusText(const QString &originRadiusText);
    Q_INVOKABLE void setDestText(const QString &destText);
    Q_INVOKABLE void setDestRadiusText(const QString &destRadiusText);
    Q_INVOKABLE void resetFilters();
    Q_INVOKABLE void setRatedOnly(bool ratedOnly);
    Q_INVOKABLE void setUnpricedOnly(bool unpricedOnly);
    Q_INVOKABLE void setSavedOnly(bool savedOnly);
    Q_INVOKABLE void setSortMode(const QString &sortMode);
    Q_INVOKABLE bool isSaved(int id) const;
    Q_INVOKABLE void toggleSaved(int id);
    Q_INVOKABLE QVariantList backhauls(int id) const;
    Q_INVOKABLE QVariantList backhaulsQuery(const QString &origin,
                                            const QString &returnToward,
                                            int radiusMiles,
                                            const QString &equipment,
                                            int sourceId) const;
    Q_INVOKABLE void hideLoad(int id);
    Q_INVOKABLE bool isHidden(int id) const;
    Q_INVOKABLE QVariantMap truckMath(int id) const;
    Q_INVOKABLE void setCostMiText(const QString &text);
    Q_INVOKABLE void setMpgText(const QString &text);
    Q_INVOKABLE void setDieselText(const QString &text);
    Q_INVOKABLE void setFixedMiText(const QString &text);
    Q_INVOKABLE bool openCall(int id);
    Q_INVOKABLE bool openEmail(int id);
    Q_INVOKABLE int hiddenCount() const;
    static QString validatedTelUri(const QVariantMap &load);
    static QString validatedEmailUri(const QVariantMap &load);
    Q_INVOKABLE void copyLoadSummary(int id);
    Q_INVOKABLE void requestRoute(int id);
    Q_INVOKABLE bool routeEligible(int id) const;
    Q_INVOKABLE QString routeEligibilityNote(int id) const;
    Q_INVOKABLE QVariantMap projectMapPoint(double lat, double lon) const;
    Q_INVOKABLE QVariantMap mapPointForPlace(const QString &place) const;
    Q_INVOKABLE QString stateAt(double x, double y) const;
    Q_INVOKABLE double radiusPixels(double lat, double radiusMiles) const;
    Q_INVOKABLE void requestRates(int id);
    Q_INVOKABLE QString saferUrl(int id) const;
    Q_INVOKABLE void openSafer(int id);
    Q_INVOKABLE void openFactoring();
    Q_INVOKABLE void openOsmAttribution();
    Q_INVOKABLE bool saveServerUrl(const QString &raw);
    Q_INVOKABLE void resetServerUrl();
    Q_INVOKABLE void testServer();
    Q_INVOKABLE void resetServerTestState();
    static bool openAllowed(const QString &url, const QString &host,
                            bool allowQuery = false, bool allowFragment = false);

    static bool parsePosts(const QByteArray &json, QVariantList &out, QString &error);
    static bool parseConfig(const QByteArray &json);
    static bool parseConfig(const QByteArray &json, QString &factoringUrl,
                            bool &expressPayoutEnabled);
    static bool cacheFresh(qint64 savedAt, qint64 nowMs);
    static bool wouldExceedSizeLimit(qint64 currentBytes, qint64 incomingBytes);
    static bool contentLengthTooLarge(qint64 contentLength);
    static bool writePrivateFile(const QString &path, const QByteArray &bytes);
    static QVariantList withoutHidden(const QVariantList &loads,
                                      const QSet<int> &hidden);
    static QVariantList filterAndSort(const QVariantList &loads,
                                      const QString &query,
                                      const QString &equipment,
                                      bool ratedOnly,
                                      const QString &sortMode,
                                      bool unpricedOnly = false);
    static QString normalizedEquipmentForTest(const QString &equipment);
    static QString ratesRequestEquipment(const QString &equipment);
    static bool ratesShouldFallbackToAll(const QString &equipment, int httpStatus, bool isFallback);
    static QByteArray finishReplyForTest(QNetworkReply *reply,
                                         QHash<QNetworkReply *, QByteArray> &buffers,
                                         qint64 maxBytes = MaxResponseBytes);
    void sendRatesRequest(int id, const QVariantMap &load, const QString &key,
                          const QString &equipment, bool isFallback);
    static void forgetReplyForTest(QNetworkReply *reply,
                                   QHash<QNetworkReply *, QByteArray> &buffers,
                                   QNetworkReply *&routeReply,
                                   QNetworkReply *&ratesReply);

signals:
    void visibleChanged();
    void queryChanged();
    void equipmentChanged();
    void loadSizeChanged();
    void pickupWindowChanged();
    void maxLengthTextChanged();
    void maxWeightTextChanged();
    void minRpmTextChanged();
    void originTextChanged();
    void originRadiusTextChanged();
    void destTextChanged();
    void destRadiusTextChanged();
    void filterStatsChanged();
    void ratedOnlyChanged();
    void unpricedOnlyChanged();
    void savedOnlyChanged();
    void savedChanged();
    void sortModeChanged();
    void refreshingChanged();
    void statusChanged();
    void configLoadedChanged();
    void configChanged();
    void serverChanged();
    void costChanged();
    void hiddenChanged();
    void countsChanged();
    void routeLoadingChanged();
    void routeResultChanged();
    void routeErrorChanged();
    void ratesLoadingChanged();
    void ratesResultChanged();
    void ratesErrorChanged();

private:
    void applyFilters();
    void loadCache();
    bool saveCache();
    bool appendReplyChunk(QNetworkReply *reply);
    static bool appendReplyChunkToBuffer(QNetworkReply *reply,
                                         QHash<QNetworkReply *, QByteArray> &buffers,
                                         qint64 maxBytes);
    QByteArray finishReply(QNetworkReply *reply);
    static QByteArray finishReplyBuffer(QNetworkReply *reply,
                                        QHash<QNetworkReply *, QByteArray> &buffers,
                                        qint64 maxBytes);
    void handlePosts(QNetworkReply *reply, const QByteArray &bytes);
    void fetchConfig();
    void setRouteResult(const QVariantMap &result);
    void buildMapVariants();
    void setRatesResult(const QVariantMap &result);
    QUrl serverEndpoint(const QString &path) const;
    void clearServerData();
    void setStatus(const QString &text, bool offline);
    QVariantMap cachedRoute(const QString &key) const;
    QVariantMap cachedRates(const QString &key) const;
    void storeRoute(const QString &key, const QVariantMap &result);
    void storeRates(const QString &key, const QVariantMap &result);
    static QString routeKey(const QVariantMap &load);

    static QVariantMap loadFromObject(const QJsonObject &object);
    static QString cachePath();
    static int pickupRank(const QString &pickup);
    static QString normalizedEquipment(const QString &equipment);
    QVariantMap loadById(int id) const;

    QNetworkAccessManager m_network;
    SavedStore m_savedStore;
    QList<int> m_savedIds;
    QVariantList m_all;
    QVariantList m_visible;
    QSet<int> m_hidden;
    QString m_costMiText;
    QString m_mpgText;
    QString m_dieselText;
    QString m_fixedMiText;
    int m_costRevision = 0;
    QString m_query;
    QString m_equipment = QStringLiteral("All");
    QString m_loadSize = QStringLiteral("All");
    QString m_pickupWindow = QStringLiteral("All");
    QString m_maxLengthText = QStringLiteral("53");
    QString m_maxWeightText = QStringLiteral("48000");
    QString m_minRpmText;
    QString m_originText;
    QString m_originRadiusText;
    QString m_destText;
    QString m_destRadiusText;
    std::optional<Geo::Data> m_geo;
    std::optional<Geo::MapGeometry> m_mapGeometry;
    QVariantList m_mapStates;
    QVariantList m_mapLakes;
    int m_blankLengthHidden = 0;
    int m_blankWeightHidden = 0;
    QString m_sortMode = QStringLiteral("Newest");
    bool m_ratedOnly = false;
    bool m_unpricedOnly = false;
    bool m_savedOnly = false;
    bool m_refreshing = false;
    bool m_offline = false;
    bool m_configLoaded = false;
    QString m_statusText;
    QString m_cachePath;
    qint64 m_cacheSavedAt = 0;
    QJsonArray m_lastPosts;
    QHash<QNetworkReply *, QByteArray> m_replyBuffers;
    struct TimedMap {
        qint64 at = 0;
        QVariantMap value;
    };
    QHash<QString, TimedMap> m_routeCache;
    QHash<QString, TimedMap> m_ratesCache;
    QNetworkReply *m_routeReply = nullptr;
    QNetworkReply *m_ratesReply = nullptr;
    bool m_routeLoading = false;
    bool m_ratesLoading = false;
    QVariantMap m_routeResult;
    QVariantMap m_ratesResult;
    QString m_routeError;
    QString m_ratesError;
    QString m_factoringUrl;
    bool m_expressPayoutEnabled = false;
    bool m_escrowIsLive = false;
    bool m_escrowReady = false;
    bool m_turnstileRequired = true;
    QString m_challengeUrl = QStringLiteral("/app/challenge");
    QString m_serverUrl;
    QString m_serverError;
    QString m_serverTestState = QStringLiteral("idle");
    bool m_testingServer = false;
};
