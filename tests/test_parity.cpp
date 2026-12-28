#include "backend.h"
#include "backhaul.h"
#include "approved_links.h"
#include "geo.h"
#include "load_share.h"
#include "load_filters.h"
#include "local_storage.h"
#include "route.h"
#include "safer_lookup.h"
#include "saved_store.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantMap>
#include <QtTest>

#include <cmath>
#include <cstring>
#include <limits>

namespace {
QVariantMap loadMap(int id,
                    const QString &origin,
                    const QString &dest,
                    int rate = 0,
                    const QString &pickup = QString(),
                    const QString &equip = QStringLiteral("Box Truck")) {
    QVariantMap load;
    load.insert(QStringLiteral("id"), id);
    load.insert(QStringLiteral("origin"), origin);
    load.insert(QStringLiteral("dest"), dest);
    load.insert(QStringLiteral("equip"), equip);
    load.insert(QStringLiteral("rate"), rate);
    load.insert(QStringLiteral("pickup"), pickup);
    load.insert(QStringLiteral("company"), QStringLiteral("Example"));
    load.insert(QStringLiteral("notes"), QString());
    load.insert(QStringLiteral("rateNote"), rate > 0 ? QString() : QStringLiteral("Rate not shown"));
    return load;
}

QVariantMap loadMapWithEquip(int id,
                             const QString &origin,
                             const QString &dest,
                             const QString &equip,
                             int rate = 0,
                             const QString &pickup = QString()) {
    return loadMap(id, origin, dest, rate, pickup, equip);
}

bool hasNoGroupOrOtherPermissions(const QFileInfo &info) {
    const auto forbidden = QFileDevice::ReadGroup | QFileDevice::WriteGroup
        | QFileDevice::ExeGroup | QFileDevice::ReadOther
        | QFileDevice::WriteOther | QFileDevice::ExeOther;
    return (info.permissions() & forbidden) == 0;
}

QDate day(int year, int month, int dayOfMonth) {
    return QDate(year, month, dayOfMonth);
}

class ChunkReply final : public QNetworkReply {
public:
    explicit ChunkReply(QObject *parent = nullptr)
        : QNetworkReply(parent) {
        open(QIODevice::ReadOnly);
    }

    void addChunk(const QByteArray &chunk) { m_chunks.append(chunk); }
    void fail(QNetworkReply::NetworkError error) {
        setError(error, QStringLiteral("test error"));
    }
    bool aborted() const { return m_aborted; }

    void abort() override { m_aborted = true; }

    qint64 bytesAvailable() const override {
        qint64 total = 0;
        for (const QByteArray &chunk : m_chunks) total += chunk.size();
        return total;
    }

protected:
    qint64 readData(char *data, qint64 maxSize) override {
        while (!m_chunks.isEmpty()) {
            QByteArray &chunk = m_chunks.first();
            if (chunk.isEmpty()) {
                m_chunks.removeFirst();
                continue;
            }
            const qint64 count = qMin(maxSize, static_cast<qint64>(chunk.size()));
            std::memcpy(data, chunk.constData(), static_cast<size_t>(count));
            if (count == chunk.size()) {
                m_chunks.removeFirst();
            } else {
                chunk.remove(0, static_cast<int>(count));
            }
            return count;
        }
        return 0;
    }

private:
    QList<QByteArray> m_chunks;
    bool m_aborted = false;
};
} // namespace

class TestParity final : public QObject {
    Q_OBJECT

private slots:
    void loadShareMatchesAndroidCleanOutput() {
        const QVariantMap load = loadMap(1, QStringLiteral("Detroit, MI"),
                                         QStringLiteral("Nashville, TN"), 1450,
                                         QStringLiteral("Wed Dec 2"));
        QCOMPARE(LoadShare::text(load),
                 QStringLiteral("Detroit, MI → Nashville, TN\n"
                                "Box Truck · Pickup Wed Dec 2 · $1450 posted"));
    }

    void loadShareSanitizesHostileAndCapsRateNote() {
        QVariantMap load = loadMap(2, QStringLiteral("Detroit, MI"),
                                   QStringLiteral("Nashville, TN"), 0);
        load.insert(QStringLiteral("rateNote"),
                    QStringLiteral("Call now\n\u0007 LLC broker guarantee promise ")
                        + QString(400, QLatin1Char('x')));
        const QString text = LoadShare::text(load);
        QCOMPARE(text.count(QLatin1Char('\n')), 1);
        QVERIFY(text.contains(QStringLiteral("Rate not shown")));
        QVERIFY(!text.contains(QStringLiteral("LLC"), Qt::CaseInsensitive));
        QVERIFY(!text.contains(QStringLiteral("broker"), Qt::CaseInsensitive));

        load.insert(QStringLiteral("rateNote"), QStringLiteral("line one\nline two")
                                                 + QString(300, QLatin1Char('x')));
        const QString clean = LoadShare::text(load);
        QVERIFY(clean.contains(QStringLiteral("line one line two")));
        const QString ratePart = clean.section(QStringLiteral(" · "), -1);
        QVERIFY(ratePart.size() <= 80);
    }

    void loadShareBlocksEveryVariantInEveryField() {
        const QStringList variants{
            QStringLiteral("live-escrow"), QStringLiteral("live escrow"),
            QStringLiteral("escrow live"), QStringLiteral("funds-held"),
            QStringLiteral("first-load"), QStringLiteral("first-load free"),
            QStringLiteral("guaranteed"), QStringLiteral("guarantees"),
            QStringLiteral("promises"), QStringLiteral("promised"),
            QStringLiteral("brokers"), QStringLiteral("brokerage"),
            QStringLiteral("L.L.C."),
        };
        for (const QString &variant : variants) {
            QVariantMap note = loadMap(3, QStringLiteral("Detroit, MI"),
                                       QStringLiteral("Nashville, TN"), 0);
            note.insert(QStringLiteral("rateNote"), QStringLiteral("prefix ") + variant);
            const QString noteText = LoadShare::text(note);
            QVERIFY2(!noteText.contains(variant, Qt::CaseInsensitive), qPrintable(variant));
            QVERIFY(noteText.contains(QStringLiteral("Rate not shown")));

            QVariantMap origin = loadMap(3, QStringLiteral("prefix ") + variant,
                                         QStringLiteral("Nashville, TN"), 100);
            const QString originText = LoadShare::text(origin);
            QVERIFY2(!originText.contains(variant, Qt::CaseInsensitive), qPrintable(variant));
            QVERIFY(originText.contains(QStringLiteral("Lane not shown")));

            QVariantMap dest = loadMap(3, QStringLiteral("Detroit, MI"),
                                       QStringLiteral("prefix ") + variant, 100);
            QVERIFY(!LoadShare::text(dest).contains(variant, Qt::CaseInsensitive));

            QVariantMap equip = loadMapWithEquip(3, QStringLiteral("Detroit, MI"),
                                                 QStringLiteral("Nashville, TN"),
                                                 QStringLiteral("prefix ") + variant, 100);
            const QString equipText = LoadShare::text(equip);
            QVERIFY2(!equipText.contains(variant, Qt::CaseInsensitive), qPrintable(variant));
            QVERIFY(equipText.contains(QStringLiteral("Equipment not shown")));

            QVariantMap pickup = loadMap(3, QStringLiteral("Detroit, MI"),
                                         QStringLiteral("Nashville, TN"), 100,
                                         QStringLiteral("prefix ") + variant);
            QVERIFY(!LoadShare::text(pickup).contains(variant, Qt::CaseInsensitive));
        }
    }

    void loadShareMissingRateNoteIsNeutral() {
        const QVariantMap load = loadMap(5, QStringLiteral("Detroit, MI"),
                                         QStringLiteral("Nashville, TN"), 0);
        const QString text = LoadShare::text(load);
        QCOMPARE(text.count(QLatin1Char('\n')), 1);
        QVERIFY(text.endsWith(QStringLiteral("Rate not shown")));
    }

    void loadShareOmitsContactAndCompany() {
        QVariantMap load = loadMap(4, QStringLiteral("Detroit, MI"),
                                   QStringLiteral("Nashville, TN"), 100);
        load.insert(QStringLiteral("company"), QStringLiteral("Example Company"));
        load.insert(QStringLiteral("brokerPhone"), QStringLiteral("555-0100"));
        load.insert(QStringLiteral("brokerEmail"), QStringLiteral("ops@example.com"));
        const QString text = LoadShare::text(load);
        QVERIFY(!text.contains(QStringLiteral("555-0100")));
        QVERIFY(!text.contains(QStringLiteral("ops@example.com")));
        QVERIFY(!text.contains(QStringLiteral("Example Company")));
    }

    void savedStoreFirstRunIsEmpty() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        SavedStore store(temp.path() + QStringLiteral("/missing/saved.json"));
        QList<int> ids{42};
        QVERIFY(store.load(ids));
        QVERIFY(ids.isEmpty());
    }

    void savedStoreCapsDeduplicatesAndReloads() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        SavedStore store(temp.path() + QStringLiteral("/tlc-loads/saved.json"));
        QList<int> ids;
        for (int i = 1; i <= 105; ++i) ids.append(i);
        QVERIFY(store.save(ids));
        QVERIFY(store.load(ids));
        QList<int> expected;
        for (int i = 6; i <= 105; ++i) expected.append(i);
        QCOMPARE(ids, expected);

        QVERIFY(store.add(7, ids));
        QCOMPARE(ids, expected);
        QVERIFY(store.add(106, ids));
        QCOMPARE(ids.first(), 7);
        QCOMPARE(ids.last(), 106);

        QList<int> reloaded;
        QVERIFY(store.load(reloaded));
        QCOMPARE(reloaded, ids);
#ifndef Q_OS_WIN
        QVERIFY(hasNoGroupOrOtherPermissions(QFileInfo(store.path())));
        QVERIFY(hasNoGroupOrOtherPermissions(QFileInfo(QFileInfo(store.path()).absolutePath())));
#endif
    }

    void savedStoreRejectsInvalidJsonValuesAndSymlink() {
#ifdef Q_OS_WIN
        QSKIP("Windows uses the reparse-point/ACL adapter; POSIX symlink and mode assertions do not apply");
#endif
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString path = temp.path() + QStringLiteral("/tlc-loads/saved.json");
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"version":1,"ids":[7,"8",1.5,-2,7,9]})");
        file.close();

        SavedStore store(path);
        QList<int> ids;
        QVERIFY(store.load(ids));
        QCOMPARE(ids, QList<int>({7, 9}));

        const QString target = temp.path() + QStringLiteral("/target.json");
        QFile targetFile(target);
        QVERIFY(targetFile.open(QIODevice::WriteOnly));
        targetFile.write(R"({"version":1,"ids":[1]})");
        targetFile.close();
        const QString link = temp.path() + QStringLiteral("/link.json");
        QVERIFY(QFile::link(target, link));
        SavedStore linkStore(link);
        QVERIFY(!linkStore.load(ids));
        QVERIFY(!linkStore.save(QList<int>{2}));
    }

    void backhaulMatchesExactSameStateWindowAndEquipment() {
        const QVariantMap seed = loadMap(10, QStringLiteral("Detroit, MI"),
                                         QStringLiteral("Nashville, TN"), 1450,
                                         QStringLiteral("Wed Dec 2"));
        const QVariantList candidates{
            loadMap(1, QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"),
                    900, QStringLiteral("Thu Dec 3")),
            loadMap(2, QStringLiteral("Memphis, TN"), QStringLiteral("Chicago, IL"),
                    1200, QStringLiteral("Fri Dec 4")),
            loadMap(3, QStringLiteral("Knoxville, TN"), QStringLiteral("Atlanta, GA"),
                    2000, QStringLiteral("Fri Dec 11")),
            loadMap(4, QStringLiteral("Louisville, KY"), QStringLiteral("Detroit, MI"),
                    1800, QStringLiteral("Thu Dec 3")),
            loadMapWithEquip(5, QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"),
                             QStringLiteral("Power Only"), 500, QStringLiteral("Thu Dec 3")),
        };
        QList<QVariantMap> maps;
        for (const QVariant &candidate : candidates) maps.append(candidate.toMap());

        const auto result = Backhaul::find(seed, maps, day(2026, 12, 2));
        QCOMPARE(result.size(), 2);
        QCOMPARE(result.at(0).load.value(QStringLiteral("id")).toInt(), 1);
        QVERIFY(result.at(0).exactCity);
        QCOMPARE(result.at(1).load.value(QStringLiteral("id")).toInt(), 2);
        QVERIFY(result.at(1).sameState);
        QVERIFY(!result.at(1).exactCity);
    }

    void backhaulUnknownPickupSortsLast() {
        const QVariantMap seed = loadMap(10, QStringLiteral("Detroit, MI"),
                                         QStringLiteral("Nashville, TN"), 1450);
        QList<QVariantMap> maps{
            loadMap(6, QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"), 500),
            loadMap(7, QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"),
                    500, QStringLiteral("Thu Dec 3")),
        };
        const auto result = Backhaul::find(seed, maps, day(2026, 12, 2));
        QCOMPARE(result.size(), 2);
        QCOMPARE(result.at(0).load.value(QStringLiteral("id")).toInt(), 7);
        QCOMPARE(result.at(1).load.value(QStringLiteral("id")).toInt(), 6);
        QVERIFY(result.at(1).fallback);
    }

    void backhaulCoordinatesAndInvalidInputsAreSafe() {
        QVariantMap seed = loadMap(10, QStringLiteral("Detroit, MI"),
                                   QStringLiteral("Nashville, TN"), 1450);
        seed.insert(QStringLiteral("destLat"), 36.1718);
        seed.insert(QStringLiteral("destLng"), -86.785);

        QVariantMap near = loadMap(8, QStringLiteral("Nashville, TN"),
                                   QStringLiteral("Detroit, MI"), 500,
                                   QStringLiteral("Thu Dec 3"));
        near.insert(QStringLiteral("originLat"), 36.1718);
        near.insert(QStringLiteral("originLng"), -86.785);
        QVariantMap far = loadMap(9, QStringLiteral("Memphis, TN"),
                                  QStringLiteral("Detroit, MI"), 500,
                                  QStringLiteral("Thu Dec 3"));
        far.insert(QStringLiteral("originLat"), 35.1090);
        far.insert(QStringLiteral("originLng"), -89.9675);
        QVariantMap fallback = loadMap(11, QStringLiteral("Knoxville, TN"),
                                       QStringLiteral("Detroit, MI"), 500,
                                       QStringLiteral("Thu Dec 3"));

        const auto result = Backhaul::find(seed, {near, far, fallback}, day(2026, 12, 2));
        QCOMPARE(result.size(), 2);
        QCOMPARE(result.at(0).load.value(QStringLiteral("id")).toInt(), 8);
        QVERIFY(result.at(0).hasDistance);
        QCOMPARE(result.at(0).distanceMiles, 0.0);
        QCOMPARE(result.at(1).load.value(QStringLiteral("id")).toInt(), 11);
        QVERIFY(result.at(1).fallback);
        QVERIFY(!result.at(1).hasDistance);

        QVERIFY(std::isnan(GeoMath::haversineMiles({95.0, 0.0}, {36.0, -86.0})));
        QVERIFY(std::isnan(GeoMath::haversineMiles({36.0, 200.0}, {36.0, -86.0})));
        QVERIFY(std::isnan(GeoMath::haversineMiles(
            {std::numeric_limits<double>::quiet_NaN(), 0.0}, {36.0, -86.0})));
        QVERIFY(std::isfinite(GeoMath::haversineMiles({36.0, -86.0}, {42.0, -83.0})));

        QVariantMap invalid = loadMap(12, QStringLiteral("Nashville, TN"),
                                      QStringLiteral("Detroit, MI"), 500,
                                      QStringLiteral("Thu Dec 3"));
        invalid.insert(QStringLiteral("originLat"), 95.0);
        invalid.insert(QStringLiteral("originLng"), 200.0);
        const auto invalidResult = Backhaul::find(seed, {invalid}, day(2026, 12, 2));
        QCOMPARE(invalidResult.size(), 1);
        QVERIFY(invalidResult.first().fallback);

        for (double radius : {0.0, -10.0,
                              std::numeric_limits<double>::quiet_NaN(),
                              std::numeric_limits<double>::infinity()}) {
            const auto radiusResult = Backhaul::find(seed, {invalid}, day(2026, 12, 2),
                                                     7, radius);
            QCOMPARE(radiusResult.size(), 1);
            QVERIFY(radiusResult.first().fallback);
        }
    }

    void backhaulPickupParserRejectsInvalidDates() {
        QVERIFY(Backhaul::pickupDate(QStringLiteral("Thu Dec 3 8:00 AM"),
                                     day(2026, 12, 2)).isValid());
        QVERIFY(!Backhaul::pickupDate(QStringLiteral("soon"), day(2026, 12, 2)).isValid());
        QVERIFY(!Backhaul::pickupDate(QStringLiteral("Feb 30"), day(2026, 12, 2)).isValid());
    }

    void backendSearchUsesCommodityAndAndTokensWithoutNotes() {
        QVariantMap matching = loadMapWithEquip(20, QStringLiteral("Columbus, OH"),
                                                QStringLiteral("Nashville, TN"),
                                                QStringLiteral("Power_Only"));
        matching.insert(QStringLiteral("commodity"), QStringLiteral("General freight"));
        matching.insert(QStringLiteral("truckLength"), QStringLiteral("53 ft"));
        matching.insert(QStringLiteral("status"), QStringLiteral("Open"));
        matching.insert(QStringLiteral("notes"), QStringLiteral("needle"));

        QVariantMap other = loadMap(21, QStringLiteral("Chicago, IL"),
                                    QStringLiteral("Laredo, TX"));
        other.insert(QStringLiteral("commodity"), QStringLiteral("Produce"));

        const QVariantList loads{matching, other};
        QCOMPARE(Backend::filterAndSort(loads, QStringLiteral("general freight"),
                                        QStringLiteral("All"), false, QStringLiteral("Newest")).size(),
                 1);
        QCOMPARE(Backend::filterAndSort(loads, QStringLiteral("columbus general"),
                                        QStringLiteral("All"), false, QStringLiteral("Newest")).size(),
                 1);
        QCOMPARE(Backend::filterAndSort(loads, QStringLiteral("needle"),
                                        QStringLiteral("All"), false, QStringLiteral("Newest")).size(),
                 0);
        QCOMPARE(Backend::normalizedEquipmentForTest(QStringLiteral("Power_Only")),
                 QStringLiteral("power only"));
        QCOMPARE(Backend::normalizedEquipmentForTest(QStringLiteral("power-only")),
                 QStringLiteral("power only"));
        QCOMPARE(Backend::filterAndSort(loads, QString(), QStringLiteral("Power Only"),
                                        false, QStringLiteral("Newest")).size(), 1);
    }

    void backendPickupSortUsesMonthDayAndUnknownLast() {
        const QVariantList loads{
            loadMap(31, QStringLiteral("A"), QStringLiteral("B"), 0, QStringLiteral("Fri Dec 11")),
            loadMap(32, QStringLiteral("A"), QStringLiteral("B"), 0, QStringLiteral("Thu Dec 3")),
            loadMap(33, QStringLiteral("A"), QStringLiteral("B"), 0, QString()),
        };
        const auto sorted = Backend::filterAndSort(loads, QString(), QStringLiteral("All"),
                                                   false, QStringLiteral("Pickup Soonest"));
        QCOMPARE(sorted.at(0).toMap().value(QStringLiteral("id")).toInt(), 32);
        QCOMPARE(sorted.at(1).toMap().value(QStringLiteral("id")).toInt(), 31);
        QCOMPARE(sorted.at(2).toMap().value(QStringLiteral("id")).toInt(), 33);
    }

    void backendParsesCommodityTermsAndCoordinates() {
        const QByteArray json = R"JSON({
          "ok": true,
          "posts": [{
            "id": 40, "origin": "Detroit, MI", "dest": "Nashville, TN",
            "equip": "Box Truck", "rate": 1000, "commodity": "General freight",
            "terms": "net 30", "net30": true, "boardPoster": "Poster",
            "originPoster": "Origin", "sourceRef": "ref",
            "originLat": 42.3, "originLng": -83.1, "destLat": 36.1, "destLng": -86.7
          }]
        })JSON";
        QVariantList loads;
        QString error;
        QVERIFY2(Backend::parsePosts(json, loads, error), qPrintable(error));
        const QVariantMap load = loads.first().toMap();
        QCOMPARE(load.value(QStringLiteral("commodity")).toString(),
                 QStringLiteral("General freight"));
        QCOMPARE(load.value(QStringLiteral("terms")).toString(), QStringLiteral("net 30"));
        QCOMPARE(load.value(QStringLiteral("net30")).toBool(), true);
        QCOMPARE(load.value(QStringLiteral("boardPoster")).toString(), QStringLiteral("Poster"));
        QCOMPARE(load.value(QStringLiteral("originPoster")).toString(), QStringLiteral("Origin"));
        QCOMPARE(load.value(QStringLiteral("sourceRef")).toString(), QStringLiteral("ref"));
        QCOMPARE(load.value(QStringLiteral("destLat")).toDouble(), 36.1);
        QCOMPARE(load.value(QStringLiteral("destLng")).toDouble(), -86.7);
    }

    void backendRejectsFiveThousandOnePosts() {
        QJsonArray posts;
        for (int i = 0; i < 5001; ++i) {
            QJsonObject post;
            post.insert(QStringLiteral("id"), i + 1);
            post.insert(QStringLiteral("origin"), QStringLiteral("A"));
            post.insert(QStringLiteral("dest"), QStringLiteral("B"));
            posts.append(post);
        }
        QJsonObject root;
        root.insert(QStringLiteral("ok"), true);
        root.insert(QStringLiteral("posts"), posts);
        QVariantList loads;
        QString error;
        QVERIFY(!Backend::parsePosts(QJsonDocument(root).toJson(), loads, error));
        QVERIFY(!error.isEmpty());
    }

    void cacheSymlinkIsRefusedOnLoad() {
#ifdef Q_OS_WIN
        QSKIP("Windows uses the reparse-point/ACL adapter; POSIX symlink and mode assertions do not apply");
#endif
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString root = temp.path();
        const QString cacheDir = root + QStringLiteral("/tlc-loads-linux");
        QVERIFY(QDir().mkpath(cacheDir));
        const QString target = root + QStringLiteral("/target.json");
        QFile targetFile(target);
        QVERIFY(targetFile.open(QIODevice::WriteOnly));
        targetFile.write(R"({"savedAt":1,"posts":[{"id":1,"origin":"A","dest":"B"}]})");
        targetFile.close();
        const QString cacheFile = cacheDir + QStringLiteral("/posts.json");
        QVERIFY(QFile::link(target, cacheFile));

        const QByteArray oldCache = qgetenv("XDG_CACHE_HOME");
        const QByteArray oldTlcCache = qgetenv("TLC_CACHE_DIR");
        qputenv("XDG_CACHE_HOME", root.toUtf8());
        qputenv("TLC_CACHE_DIR", root.toUtf8());
        {
            const Backend backend;
            QCOMPARE(backend.allCount(), 0);
        }
        qputenv("XDG_CACHE_HOME", oldCache);
        qputenv("TLC_CACHE_DIR", oldTlcCache);
        QVERIFY(QFileInfo(cacheFile).isSymLink());
    }

    void localStorageRejectsSymlinkedParent() {
#ifdef Q_OS_WIN
        QSKIP("Windows uses the reparse-point/ACL adapter; POSIX symlink and mode assertions do not apply");
#endif
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString real = temp.path() + QStringLiteral("/real");
        QVERIFY(QDir().mkpath(real));
        const QString link = temp.path() + QStringLiteral("/link");
        QVERIFY(QFile::link(real, link));
        const QString child = link + QStringLiteral("/posts.json");
        QVERIFY(!LocalStorage::writeFileAtomic(child, QByteArrayLiteral("{}")));
        QByteArray out;
        bool exists = false;
        QVERIFY(!LocalStorage::readFile(child, 1024, out, &exists));
    }

    void routeParsesFullSiteFieldsAndModes() {
        Route::Result result;
        QString error;
        const QByteArray json = R"JSON({
          "ok": true, "mode": "valhalla", "origin": "Detroit, MI",
          "dest": "Nashville, TN", "equipment": "Box Truck", "miles": 538.4,
          "driveMinutes": 570, "hasTolls": true, "tollMiles": 36.24,
          "pointsXY": [[10,20],[30,40],[50,60]],
          "originApprox": true, "destApprox": false, "centroidFallback": true,
          "attribution": "Route data © OpenStreetMap contributors (ODbL)",
          "osmExtractDate": "2026-11-29", "disclaimer": "estimate only",
          "warnings": ["upstream_error"],
          "truckProfile": {"label": "Box Truck", "description": "26 ft box",
                           "lengthFt": 26, "heightFt": 13.5, "widthFt": 8.5,
                           "weightLb": 26000}
        })JSON";
        QVERIFY2(Route::parseRoute(json, result, error), qPrintable(error));
        QVERIFY(result.ok);
        QCOMPARE(result.mode, QStringLiteral("valhalla"));
        QCOMPARE(result.miles, 538.4);
        QVERIFY(result.hasMiles);
        QCOMPARE(result.driveMinutes, 570);
        QVERIFY(result.hasTolls);
        QCOMPARE(result.tollMiles, 36.24);
        QCOMPARE(result.pointsXY.size(), 3);
        QCOMPARE(result.truckProfile.value(QStringLiteral("description")).toString(),
                 QStringLiteral("26 ft box"));
        QCOMPARE(result.truckProfile.value(QStringLiteral("heightFt")).toDouble(), 13.5);
        QCOMPARE(result.attribution,
                 QStringLiteral("Route data © OpenStreetMap contributors (ODbL)"));
        QCOMPARE(result.osmExtractDate, QStringLiteral("2026-11-29"));
        QCOMPARE(Route::modeText(result), QStringLiteral("Valhalla route"));
        QCOMPARE(Route::profileText(result), QStringLiteral("26 ft box"));
    }

    void routeGateSupportsAllTenEquipmentAndHonestFallback() {
        const QStringList expected{
            QStringLiteral("Box Truck"), QStringLiteral("Power Only"),
            QStringLiteral("Dry Van"), QStringLiteral("Reefer"),
            QStringLiteral("Flatbed"), QStringLiteral("Step Deck"),
            QStringLiteral("Hotshot"), QStringLiteral("Straight Truck"),
            QStringLiteral("Cargo Van"), QStringLiteral("Sprinter Van"),
        };
        QCOMPARE(Route::supportedEquipment(), expected);
        for (const QString &equipment : expected) {
            QVERIFY2(Route::isSupportedEquipment(equipment), qPrintable(equipment));
            QCOMPARE(Route::canonicalEquipment(equipment.toLower()), equipment);
            QVERIFY2(Route::routeEligibilityNote(QStringLiteral("Detroit, MI"),
                                                 QStringLiteral("Jacksonville, FL"),
                                                 equipment).isEmpty(),
                     qPrintable(equipment));
        }
        QCOMPARE(Route::canonicalEquipment(QStringLiteral("Power_Only")),
                 QStringLiteral("Power Only"));
        QCOMPARE(Route::canonicalEquipment(QStringLiteral("sprinter-van")),
                 QStringLiteral("Sprinter Van"));
        QVERIFY(!Route::isSupportedEquipment(QString()));
        QVERIFY(!Route::isSupportedEquipment(QStringLiteral("Unknown")));
        QVERIFY(Route::routeEligibilityNote(QStringLiteral("Detroit, MI"),
                                             QStringLiteral("Jacksonville, FL"),
                                             QStringLiteral("Unknown"))
                    .contains(QStringLiteral("not available for this load's equipment")));
        QVERIFY(Route::routeEligibilityNote(QString(),
                                             QStringLiteral("Jacksonville, FL"),
                                             QStringLiteral("Hotshot"))
                    .contains(QStringLiteral("origin and destination")));
        QVERIFY(Route::routeEligibilityNote(QStringLiteral("Detroit, MI"),
                                             QString(),
                                             QStringLiteral("Dry Van"))
                    .contains(QStringLiteral("origin and destination")));
    }

    void routeGateStaleCopyAbsentAndV2FallbackFields() {
        const QString backendPath = QFINDTESTDATA("../src/backend.cpp");
        const QString detailPath = QFINDTESTDATA("../src/components/DetailPane.qml");
        QVERIFY2(!backendPath.isEmpty(), "backend.cpp source path");
        QVERIFY2(!detailPath.isEmpty(), "DetailPane.qml source path");
        QFile backendFile(backendPath);
        QVERIFY(backendFile.open(QIODevice::ReadOnly));
        const QByteArray backendBytes = backendFile.readAll();
        const QByteArray staleGateA = QByteArrayLiteral("Box Truck and ") + QByteArrayLiteral("Power Only");
        const QByteArray staleGateB = QByteArrayLiteral("Route estimate is ") + QByteArrayLiteral("available for");
        QVERIFY(!backendBytes.contains(staleGateA));
        QVERIFY(!backendBytes.contains(staleGateB));
        QFile detailFile(detailPath);
        QVERIFY(detailFile.open(QIODevice::ReadOnly));
        const QByteArray detailBytes = detailFile.readAll();
        QVERIFY(!detailBytes.contains(staleGateA));
        QVERIFY(detailBytes.contains("pane.routeEligible"));
        QVERIFY(detailBytes.contains("pane.routeEligibilityNote"));

        const QByteArray v2 = R"JSON({
          "ok": true, "mode": "fallback", "origin": "Detroit, MI", "dest": "Jacksonville, FL",
          "equipment": "Dry Van", "miles": null, "minutes": 600, "hasTolls": false,
          "pointsXY": [], "originApprox": false, "destApprox": true,
          "profileUsed": {"equipment": "Dry Van", "lengthFt": 70, "heightFt": 13.5,
                          "widthFt": 8.5, "weightLb": 80000},
          "attribution": "Route data © OpenStreetMap contributors (ODbL)",
          "disclaimer": "Estimate only.", "odbl": true
        })JSON";
        Route::Result result;
        QString error;
        QVERIFY2(Route::parseRoute(v2, result, error), qPrintable(error));
        QCOMPARE(result.mode, QStringLiteral("fallback_estimate"));
        QCOMPARE(result.driveMinutes, 600);
        QVERIFY(!result.hasMiles);
        QVERIFY(result.destApprox);
        QCOMPARE(result.truckProfile.value(QStringLiteral("description")).toString(),
                 QStringLiteral("Dry Van"));
        QCOMPARE(Route::modeText(result),
                 QStringLiteral("Fallback estimate — not a routed truck distance."));
    }

    void routeTollCopyNeverContainsDollars() {
        const QByteArray tollJson = R"({"ok":true,"mode":"cache","hasTolls":true,"tollMiles":36.24})";
        const QByteArray unknownJson = R"({"ok":true,"hasTolls":true,"tollMiles":0})";
        const QByteArray noneJson = R"({"ok":true,"hasTolls":false,"tollMiles":12})";
        Route::Result result;
        QString error;
        QVERIFY(Route::parseRoute(tollJson, result, error));
        const QStringList lines = Route::tollLines(result);
        QCOMPARE(lines.value(0), QStringLiteral("Toll road on route — cost not included"));
        QCOMPARE(lines.value(1), QStringLiteral("≈ 36.2 mi on toll roads"));
        QVERIFY(!lines.join(QLatin1Char(' ')).contains(QLatin1Char('$')));

        Route::Result unknown;
        QVERIFY(Route::parseRoute(unknownJson, unknown, error));
        QCOMPARE(Route::tollLines(unknown).value(1),
                 QStringLiteral("Distance on toll roads not reported"));
        QVERIFY(!Route::tollLines(unknown).join(QLatin1Char(' ')).contains(QLatin1Char('$')));

        Route::Result noTolls;
        QVERIFY(Route::parseRoute(noneJson, noTolls, error));
        QVERIFY(Route::tollLines(noTolls).isEmpty());
    }

    void routeMapFiltersNonFiniteAndNeedsTwoPoints() {
        const QVariantList raw{
            QVariant::fromValue(QVariantList{1.0, 2.0}),
            QVariant::fromValue(QVariantList{qQNaN(), 4.0}),
            QVariant::fromValue(QVariantList{5.0, std::numeric_limits<double>::infinity()}),
            QVariant::fromValue(QVariantList{3.0, 6.0}),
        };
        const QVariantList onePoint{QVariant::fromValue(QVariantList{1.0, 2.0})};
        const QVariantList empty;
        QCOMPARE(Route::finitePoints(raw).size(), 2);
        QVERIFY(Route::finitePoints(onePoint).size() < 2);
        QVERIFY(Route::finitePoints(empty).isEmpty());
    }

    void routeMapPointsAreBoundedWithEndpointsPreserved() {
        QVariantList boundary;
        boundary.reserve(Route::kMaxMapPoints);
        for (int i = 0; i < Route::kMaxMapPoints; ++i) {
            boundary.append(QVariant::fromValue(QVariantList{
                static_cast<double>(i), static_cast<double>(i) + 1.0,
            }));
        }
        const QVariantList boundaryOut = Route::finitePoints(boundary);
        QCOMPARE(boundaryOut.size(), Route::kMaxMapPoints);
        QCOMPARE(boundaryOut.first().toList().at(0).toDouble(), 0.0);
        QCOMPARE(boundaryOut.last().toList().at(0).toDouble(),
                 static_cast<double>(Route::kMaxMapPoints - 1));

        QVariantList oversized;
        oversized.reserve(5000);
        for (int i = 0; i < 5000; ++i) {
            oversized.append(QVariant::fromValue(QVariantList{
                static_cast<double>(i), static_cast<double>(i) + 1.0,
            }));
        }
        const QVariantList bounded = Route::finitePoints(oversized);
        QVERIFY(bounded.size() <= Route::kMaxMapPoints);
        QCOMPARE(bounded.first().toList().at(0).toDouble(), 0.0);
        QCOMPARE(bounded.first().toList().at(1).toDouble(), 1.0);
        QCOMPARE(bounded.last().toList().at(0).toDouble(), 4999.0);
        QCOMPARE(bounded.last().toList().at(1).toDouble(), 5000.0);

        QVariantList mixed = oversized;
        mixed.insert(10, QVariant::fromValue(QVariantList{qQNaN(), 4.0}));
        mixed.insert(20, QVariant::fromValue(QVariantList{
            5.0, std::numeric_limits<double>::infinity(),
        }));
        const QVariantList mixedOut = Route::finitePoints(mixed);
        QVERIFY(mixedOut.size() <= Route::kMaxMapPoints);
        QCOMPARE(mixedOut.first().toList().at(0).toDouble(), 0.0);
        QCOMPARE(mixedOut.last().toList().at(0).toDouble(), 4999.0);
    }

    void ratesParsesInsufficientAndSufficientLanes() {
        const QByteArray insufficientJson = R"JSON({
          "ok": true, "n": 0, "sufficient": false, "scope": "state_corridor",
          "message": "Not enough observed rates on this lane yet (n below 5)."
        })JSON";
        const QByteArray sufficientJson = R"JSON({
          "ok": true, "n": 8, "sufficient": true, "min": 400, "median": 650,
          "max": 900, "rpm": {"median": 1.85},
          "trend": [
            {"week": "2026-W47", "medianRate": 2150},
            {"week": "2026-W48", "medianRate": 2200},
            {"week": "bad", "medianRate": "not-a-number"}
          ],
          "trendNote": "Observed weekly medians.",
          "origin": "A, OH", "dest": "B, MI", "equipment": "Box Truck",
          "disclaimer": "Observed history only."
        })JSON";
        Route::Rates empty;
        QString error;
        QVERIFY(Route::parseRates(insufficientJson, empty, error));
        QCOMPARE(empty.n, 0);
        QVERIFY(!empty.sufficient);
        QCOMPARE(empty.message,
                 QStringLiteral("Not enough observed rates on this lane yet (n below 5)."));

        Route::Rates enough;
        QVERIFY(Route::parseRates(sufficientJson, enough, error));
        QCOMPARE(enough.n, 8);
        QVERIFY(enough.sufficient);
        QCOMPARE(enough.median, 650.0);
        QCOMPARE(enough.rpm.value(QStringLiteral("median")).toDouble(), 1.85);
        QCOMPARE(enough.trend.size(), 2);
        QCOMPARE(enough.trend.at(0).toMap().value(QStringLiteral("week")).toString(),
                 QStringLiteral("2026-W47"));
        QCOMPARE(enough.trend.at(0).toMap().value(QStringLiteral("medianRate")).toDouble(),
                 2150.0);
        QCOMPARE(enough.trend.at(1).toMap().value(QStringLiteral("medianRate")).toDouble(),
                 2200.0);
        QCOMPARE(enough.trendNote, QStringLiteral("Observed weekly medians."));

        const QByteArray nullTrendJson = R"JSON({
          "ok": true, "n": 0, "sufficient": false, "trend": null,
          "trendNote": "No history yet."
        })JSON";
        Route::Rates nullTrend;
        QVERIFY(Route::parseRates(nullTrendJson, nullTrend, error));
        QVERIFY(nullTrend.trend.isEmpty());
        QCOMPARE(nullTrend.trendNote, QStringLiteral("No history yet."));

        const QByteArray malformedTrendJson = R"JSON({
          "ok": true, "trend": [null, {"week": "2026-W49"}, {"medianRate": 3}]
        })JSON";
        Route::Rates malformedTrend;
        QVERIFY(Route::parseRates(malformedTrendJson, malformedTrend, error));
        QVERIFY(malformedTrend.trend.isEmpty());
    }

    void ratesEquipmentNormalizationAndLegacyFallbackGuard() {
        QCOMPARE(Backend::ratesRequestEquipment(QStringLiteral("Dry Van")), QStringLiteral("Dry Van"));
        QCOMPARE(Backend::ratesRequestEquipment(QStringLiteral("  Reefer  ")), QStringLiteral("Reefer"));
        QCOMPARE(Backend::ratesRequestEquipment(QStringLiteral("   ")), QStringLiteral("All"));
        QCOMPARE(Backend::ratesRequestEquipment(QString()), QStringLiteral("All"));
        QVERIFY(Backend::ratesShouldFallbackToAll(QStringLiteral("Dry Van"), 400, false));
        QVERIFY(Backend::ratesShouldFallbackToAll(QStringLiteral("Step Deck"), 400, false));
        QVERIFY(!Backend::ratesShouldFallbackToAll(QStringLiteral("Box Truck"), 400, false));
        QVERIFY(!Backend::ratesShouldFallbackToAll(QStringLiteral("Power Only"), 400, false));
        QVERIFY(!Backend::ratesShouldFallbackToAll(QStringLiteral("All"), 400, false));
        QVERIFY(!Backend::ratesShouldFallbackToAll(QStringLiteral("Dry Van"), 400, true));
        QVERIFY(!Backend::ratesShouldFallbackToAll(QStringLiteral("Dry Van"), 200, false));
        QVERIFY(!Backend::ratesShouldFallbackToAll(QStringLiteral("Dry Van"), 500, false));
    }

    void saferLookupPrecedenceFallbackAndHostAllowlist() {
        QVariantMap load;
        load.insert(QStringLiteral("dot"), QStringLiteral("DOT 12345"));
        load.insert(QStringLiteral("mc"), QStringLiteral("MC-999"));
        QCOMPARE(SaferLookup::url(load),
                 QStringLiteral("https://safer.fmcsa.dot.gov/query.asp"
                                "?searchtype=ANY&query_type=queryCarrierSnapshot"
                                "&query_param=DOT_NBR&query_string=12345"));

        load.remove(QStringLiteral("dot"));
        QCOMPARE(SaferLookup::url(load),
                 QStringLiteral("https://safer.fmcsa.dot.gov/query.asp"
                                "?searchtype=ANY&query_type=queryCarrierSnapshot"
                                "&query_param=MC_MX&query_string=999"));

        load.clear();
        const QString companyName = QString::fromUtf8("Acme Logistics, Inc. Chicago");
        load.insert(QStringLiteral("originPoster"), companyName);
        const QString named = SaferLookup::url(load);
        const bool nameQuery = named.contains(QStringLiteral("query_param=NAME"));
        const bool encodedName = named.contains(QStringLiteral("Acme%20Logistics"));
        QVERIFY(nameQuery);
        QVERIFY(encodedName);
        QVERIFY(SaferLookup::allowed(QUrl(named)));
        QVERIFY(SaferLookup::allowed(QUrl(QString::fromLatin1(SaferLookup::kGeneric))));
        QVERIFY(!SaferLookup::allowed(QUrl(QStringLiteral("http://safer.fmcsa.dot.gov/x"))));
        QVERIFY(!SaferLookup::allowed(QUrl(QStringLiteral("https://evil.example/x"))));

        load.clear();
        QCOMPARE(SaferLookup::url(load), QString::fromLatin1(SaferLookup::kGeneric));
    }

    void factoringAllowlistIsStrict() {
        QCOMPARE(ApprovedLinks::factoring(QStringLiteral("https://app.calocapital.io/#/funding")),
                 QStringLiteral("https://app.calocapital.io/#/funding"));
        QVERIFY(ApprovedLinks::factoring(QStringLiteral("http://app.calocapital.io/#/funding")).isEmpty());
        QVERIFY(ApprovedLinks::factoring(QStringLiteral("https://evil.example/#/funding")).isEmpty());
        QVERIFY(ApprovedLinks::factoring(QStringLiteral("https://app.calocapital.io:443/#/funding")).isEmpty());
        QVERIFY(ApprovedLinks::factoring(QStringLiteral("https://user@app.calocapital.io/#/funding")).isEmpty());
        QVERIFY(ApprovedLinks::factoring(QStringLiteral("https://app.calocapital.io/?x=1#/funding")).isEmpty());
        QVERIFY(ApprovedLinks::factoring(QStringLiteral("https://app.calocapital.io/#/other")).isEmpty());
    }

    void openAllowedRejectsQueryFragmentUserinfoAndPort() {
        const QString osm = QStringLiteral("https://www.openstreetmap.org/copyright");
        QVERIFY(!Backend::openAllowed(osm + QStringLiteral("?x=1"),
                                      QStringLiteral("www.openstreetmap.org")));
        QVERIFY(!Backend::openAllowed(osm + QStringLiteral("#section"),
                                      QStringLiteral("www.openstreetmap.org")));
        QVERIFY(!Backend::openAllowed(
            QStringLiteral("https://user@www.openstreetmap.org/copyright"),
            QStringLiteral("www.openstreetmap.org")));
        QVERIFY(!Backend::openAllowed(
            QStringLiteral("https://www.openstreetmap.org:443/copyright"),
            QStringLiteral("www.openstreetmap.org")));
        QVERIFY(!Backend::openAllowed(
            QStringLiteral("http://www.openstreetmap.org/copyright"),
            QStringLiteral("www.openstreetmap.org")));
        QVERIFY(!Backend::openAllowed(
            QStringLiteral("https://evil.example/copyright"),
            QStringLiteral("www.openstreetmap.org")));
    }

    void configParsesOnlyAllowlistedFactoringAndKeepsTtlConstants() {
        const QByteArray validConfig = R"({"ok":true,"escrowCopyState":"btc_live","factoringUrl":"https://app.calocapital.io/#/funding","expressPayoutEnabled":true})";
        const QByteArray hostileConfig = R"({"factoringUrl":"https://evil.example/#/funding"})";
        QString factoring;
        bool express = false;
        QVERIFY(Backend::parseConfig(validConfig, factoring, express));
        QCOMPARE(factoring, QStringLiteral("https://app.calocapital.io/#/funding"));
        QVERIFY(express);
        QVERIFY(Backend::parseConfig(hostileConfig, factoring, express));
        QVERIFY(factoring.isEmpty());
        QVERIFY(!express);
        QCOMPARE(Backend::MaxResponseBytes, qint64(8 * 1024 * 1024));
        QCOMPARE(Backend::RouteCacheMax, 64);
        QCOMPARE(Backend::RouteCacheTtlMs, qint64(30 * 60 * 1000));
        QVERIFY(Backend::cacheFresh(1000, 1000 + Backend::RouteCacheTtlMs));
        QVERIFY(!Backend::cacheFresh(1000, 1002 + Backend::RouteCacheTtlMs));
        QVERIFY(!Backend::cacheFresh(0, 1000));
    }

    void loadFromObjectKeepsBoostedAndSaferFields() {
        const QByteArray json = R"JSON({"ok":true,"posts":[{
          "id":41,"origin":"Detroit, MI","dest":"Nashville, TN","equip":"Power Only",
          "rate":0,"net30":true,"boosted":true,"dot":"123","mc":"MC-9",
          "brokerDot":"456","brokerMc":"MC-8"}]})JSON";
        QVariantList loads;
        QString error;
        QVERIFY2(Backend::parsePosts(json, loads, error), qPrintable(error));
        const QVariantMap load = loads.first().toMap();
        QCOMPARE(load.value(QStringLiteral("net30")).toBool(), true);
        QCOMPARE(load.value(QStringLiteral("boosted")).toBool(), true);
        QCOMPARE(load.value(QStringLiteral("dot")).toString(), QStringLiteral("123"));
        QCOMPARE(load.value(QStringLiteral("brokerMc")).toString(), QStringLiteral("MC-8"));
    }

    void equipmentParityAndUnpricedFilter() {
        QVariantMap stepDeck;
        stepDeck.insert(QStringLiteral("equip"), QStringLiteral("Step Deck"));
        QCOMPARE(LoadFilters::classifyLoadSize(stepDeck), QStringLiteral("TL"));
        QVariantMap straightTruck;
        straightTruck.insert(QStringLiteral("equip"), QStringLiteral("Straight Truck"));
        QCOMPARE(LoadFilters::classifyLoadSize(straightTruck), QStringLiteral("LTL"));
        QVariantMap cargoVan;
        cargoVan.insert(QStringLiteral("equip"), QStringLiteral("Cargo Van"));
        QCOMPARE(LoadFilters::classifyLoadSize(cargoVan), QStringLiteral("LTL"));
        QVariantMap sprinterVan;
        sprinterVan.insert(QStringLiteral("equip"), QStringLiteral("Sprinter Van"));
        QCOMPARE(LoadFilters::classifyLoadSize(sprinterVan), QStringLiteral("LTL"));

        QVariantList loads;
        QVariantMap priced;
        priced.insert(QStringLiteral("id"), 1);
        priced.insert(QStringLiteral("equip"), QStringLiteral("Step Deck"));
        priced.insert(QStringLiteral("rate"), 1200);
        loads << priced;
        QVariantMap unpriced;
        unpriced.insert(QStringLiteral("id"), 2);
        unpriced.insert(QStringLiteral("equip"), QStringLiteral("Straight Truck"));
        unpriced.insert(QStringLiteral("rate"), 0);
        loads << unpriced;
        QVERIFY(LoadFilters::rated(priced));
        QVERIFY(!LoadFilters::rated(unpriced));
        QCOMPARE(Backend::filterAndSort(loads, QString(), QStringLiteral("Step Deck"), false, QStringLiteral("Newest")).size(), 1);
        QCOMPARE(Backend::filterAndSort(loads, QString(), QStringLiteral("Straight Truck"), false, QStringLiteral("Newest")).size(), 1);
        QCOMPARE(Backend::filterAndSort(loads, QString(), QStringLiteral("All"), true, QStringLiteral("Newest")).size(), 1);
        QCOMPARE(Backend::filterAndSort(loads, QString(), QStringLiteral("All"), true, QStringLiteral("Newest")).first().toMap().value(QStringLiteral("id")).toInt(), 1);
        QCOMPARE(Backend::filterAndSort(loads, QString(), QStringLiteral("All"), false, QStringLiteral("Newest"), true).size(), 1);
        QCOMPARE(Backend::filterAndSort(loads, QString(), QStringLiteral("All"), false, QStringLiteral("Newest"), true).first().toMap().value(QStringLiteral("id")).toInt(), 2);
    }

    void nonRadiusParsersAndClassification() {
        const auto feet = LoadFilters::parseLengthFt(QStringLiteral("53 ft"));
        QVERIFY(feet.has_value());
        QCOMPARE(*feet, 53.0);
        const auto inches = LoadFilters::parseLengthFt(QStringLiteral("96 in"));
        QVERIFY(inches.has_value());
        QCOMPARE(*inches, 8.0);
        QVERIFY(!LoadFilters::parseLengthFt(QStringLiteral("81 ft")).has_value());
        QVERIFY(!LoadFilters::parseLengthFt(QStringLiteral("0 ft")).has_value());

        const auto kilos = LoadFilters::parseWeightLbs(QStringLiteral("24k"));
        QVERIFY(kilos.has_value());
        QCOMPARE(*kilos, 24000);
        const auto tons = LoadFilters::parseWeightLbs(QStringLiteral("12 tons"));
        QVERIFY(tons.has_value());
        QCOMPARE(*tons, 24000);
        const auto commas = LoadFilters::parseWeightLbs(QStringLiteral("48,000 lbs"));
        QVERIFY(commas.has_value());
        QCOMPARE(*commas, 48000);
        QVERIFY(!LoadFilters::parseWeightLbs(QStringLiteral("0 lbs")).has_value());

        QVariantMap explicitLtl;
        explicitLtl.insert(QStringLiteral("notes"), QStringLiteral("LTL partial"));
        explicitLtl.insert(QStringLiteral("weight"), QStringLiteral("60000"));
        QCOMPARE(LoadFilters::classifyLoadSize(explicitLtl), QStringLiteral("LTL"));

        QVariantMap explicitTl;
        explicitTl.insert(QStringLiteral("notes"), QStringLiteral("FTL full load"));
        explicitTl.insert(QStringLiteral("truckLength"), QStringLiteral("20 ft"));
        QCOMPARE(LoadFilters::classifyLoadSize(explicitTl), QStringLiteral("TL"));

        QVariantMap numericTl;
        numericTl.insert(QStringLiteral("weight"), QStringLiteral("30000"));
        QCOMPARE(LoadFilters::classifyLoadSize(numericTl), QStringLiteral("TL"));

        QVariantMap numericLtl;
        numericLtl.insert(QStringLiteral("truckLength"), QStringLiteral("26 ft"));
        QCOMPARE(LoadFilters::classifyLoadSize(numericLtl), QStringLiteral("LTL"));

        QVariantMap box;
        box.insert(QStringLiteral("equip"), QStringLiteral("Box Truck"));
        QCOMPARE(LoadFilters::classifyLoadSize(box), QStringLiteral("LTL"));

        QVariantMap reefer;
        reefer.insert(QStringLiteral("equip"), QStringLiteral("Reefer"));
        QCOMPARE(LoadFilters::classifyLoadSize(reefer), QStringLiteral("TL"));

        QVariantMap dryVan;
        dryVan.insert(QStringLiteral("equip"), QStringLiteral("Dry Van"));
        QCOMPARE(LoadFilters::classifyLoadSize(dryVan), QStringLiteral("TL"));

        QVariantMap flatbed;
        flatbed.insert(QStringLiteral("equip"), QStringLiteral("Flatbed"));
        QCOMPARE(LoadFilters::classifyLoadSize(flatbed), QStringLiteral("TL"));

        QVariantMap powerOnly;
        powerOnly.insert(QStringLiteral("equip"), QStringLiteral("Power Only"));
        QCOMPARE(LoadFilters::classifyLoadSize(powerOnly), QStringLiteral("TL"));

        QVariantMap hotshot;
        hotshot.insert(QStringLiteral("equip"), QStringLiteral("Hotshot"));
        QCOMPARE(LoadFilters::classifyLoadSize(hotshot), QStringLiteral("LTL"));

        QCOMPARE(LoadFilters::classifyLoadSize(QVariantMap()), QString());
    }

    void pickupInferenceAndNyWindows() {
        const QDate today = day(2026, 12, 30);
        const auto rollover = LoadFilters::parsePickupDate(QStringLiteral("Fri Jan 1"), today);
        QVERIFY(rollover.has_value());
        QCOMPARE(rollover->toString(Qt::ISODate), QStringLiteral("2027-01-01"));

        const auto leap = LoadFilters::parsePickupDate(
            QStringLiteral("Thu Feb 29"), day(2024, 2, 28));
        QVERIFY(leap.has_value());
        QCOMPARE(leap->toString(Qt::ISODate), QStringLiteral("2024-02-29"));

        const auto springForward = LoadFilters::parsePickupDate(
            QStringLiteral("Sun Mar 8"), day(2026, 3, 7));
        QVERIFY(springForward.has_value());
        QCOMPARE(springForward->toString(Qt::ISODate), QStringLiteral("2026-03-08"));

        const auto fallBack = LoadFilters::parsePickupDate(
            QStringLiteral("Sun Nov 1"), day(2026, 10, 31));
        QVERIFY(fallBack.has_value());
        QCOMPARE(fallBack->toString(Qt::ISODate), QStringLiteral("2026-11-01"));

        QVERIFY(!LoadFilters::parsePickupDate(QStringLiteral("Mon Jan 1"), today).has_value());
        QVERIFY(!LoadFilters::parsePickupDate(QStringLiteral("Feb 30"), today).has_value());
        QVERIFY(!LoadFilters::parsePickupDate(QStringLiteral("soon"), today).has_value());

        QVariantMap todayLoad;
        todayLoad.insert(QStringLiteral("pickup"), QStringLiteral("Wed Dec 30"));
        QVariantMap tomorrowLoad;
        tomorrowLoad.insert(QStringLiteral("pickup"), QStringLiteral("Thu Dec 31"));
        QVariantMap thirdLoad;
        thirdLoad.insert(QStringLiteral("pickup"), QStringLiteral("Fri Jan 1"));
        QVariantMap fourthLoad;
        fourthLoad.insert(QStringLiteral("pickup"), QStringLiteral("Sat Jan 2"));
        QVariantMap unreadable;
        unreadable.insert(QStringLiteral("pickup"), QStringLiteral("soon"));

        QVERIFY(LoadFilters::pickupVisible(todayLoad, QStringLiteral("Today"), today));
        QVERIFY(!LoadFilters::pickupVisible(tomorrowLoad, QStringLiteral("Today"), today));
        QVERIFY(LoadFilters::pickupVisible(tomorrowLoad, QStringLiteral("Tomorrow"), today));
        QVERIFY(LoadFilters::pickupVisible(todayLoad, QStringLiteral("Next 3 Days"), today));
        QVERIFY(LoadFilters::pickupVisible(thirdLoad, QStringLiteral("Next 3 Days"), today));
        QVERIFY(!LoadFilters::pickupVisible(fourthLoad, QStringLiteral("Next 3 Days"), today));
        QVERIFY(LoadFilters::pickupVisible(unreadable, QStringLiteral("Today"), today));
    }

    void nonRadiusFilterStatsAndSafeRpm() {
        QVariantList loads;
        QVariantMap blank = loadMap(1, QStringLiteral("Detroit, MI"),
                                    QStringLiteral("Nashville, TN"));
        blank.insert(QStringLiteral("truckLength"), QString());
        blank.insert(QStringLiteral("weight"), QString());
        QVariantMap shortLoad = loadMap(2, QStringLiteral("Detroit, MI"),
                                        QStringLiteral("Nashville, TN"), 100,
                                        QStringLiteral("Wed Dec 30"));
        shortLoad.insert(QStringLiteral("truckLength"), QStringLiteral("40 ft"));
        shortLoad.insert(QStringLiteral("weight"), QStringLiteral("30000"));
        shortLoad.insert(QStringLiteral("miles"), 10);
        QVariantMap longLoad = shortLoad;
        longLoad.insert(QStringLiteral("id"), 3);
        longLoad.insert(QStringLiteral("truckLength"), QStringLiteral("60 ft"));
        longLoad.insert(QStringLiteral("weight"), QStringLiteral("50000"));
        loads << blank << shortLoad << longLoad;

        LoadFilters::Options lengthOptions;
        lengthOptions.maxLengthFt = 52;
        lengthOptions.today = day(2026, 12, 30);
        const auto lengthResult = LoadFilters::filterAndSort(loads, lengthOptions);
        QCOMPARE(lengthResult.loads.size(), 1);
        QCOMPARE(lengthResult.stats.blankLengthHidden, 1);

        LoadFilters::Options weightOptions;
        weightOptions.maxWeightLbs = 40000;
        weightOptions.today = day(2026, 12, 30);
        const auto weightResult = LoadFilters::filterAndSort(loads, weightOptions);
        QCOMPARE(weightResult.loads.size(), 1);
        QCOMPARE(weightResult.stats.blankLengthHidden, 0);
        QCOMPARE(weightResult.stats.blankWeightHidden, 1);

        QVariantMap noMiles = shortLoad;
        noMiles.insert(QStringLiteral("id"), 4);
        noMiles.insert(QStringLiteral("miles"), 0);
        QVERIFY(!LoadFilters::rpm(noMiles).has_value());
        QCOMPARE(*LoadFilters::rpm(shortLoad), 10.0);
        LoadFilters::Options rpmOptions;
        rpmOptions.minRpm = 5.0;
        rpmOptions.today = day(2026, 12, 30);
        const auto rpmResult = LoadFilters::filterAndSort(
            QVariantList{shortLoad, noMiles}, rpmOptions);
        QCOMPARE(rpmResult.loads.size(), 1);
    }

    void fiveStableSortsAndBackendReset() {
        QVariantMap early = loadMap(4, QStringLiteral("A"), QStringLiteral("B"), 100,
                                    QStringLiteral("Fri Jan 1"));
        early.insert(QStringLiteral("miles"), 100);
        early.insert(QStringLiteral("postedMinutesAgo"), 30);
        QVariantMap recent = loadMap(5, QStringLiteral("A"), QStringLiteral("B"), 0,
                                     QStringLiteral("Wed Dec 30"));
        recent.insert(QStringLiteral("miles"), 0);
        recent.insert(QStringLiteral("postedMinutesAgo"), 1);
        QVariantMap high = loadMap(6, QStringLiteral("A"), QStringLiteral("B"), 2000,
                                   QStringLiteral("Thu Dec 31"));
        high.insert(QStringLiteral("miles"), 100);
        high.insert(QStringLiteral("postedMinutesAgo"), 10);
        QVariantMap shortLoad = loadMap(7, QStringLiteral("A"), QStringLiteral("B"), 100,
                                        QStringLiteral("soon"));
        shortLoad.insert(QStringLiteral("miles"), 50);
        shortLoad.insert(QStringLiteral("postedMinutesAgo"), 20);
        const QVariantList loads{early, recent, high, shortLoad};
        const QDate today = day(2026, 12, 30);

        auto ids = [](const QVariantList &list) {
            QList<int> result;
            for (const QVariant &item : list) result << item.toMap().value(QStringLiteral("id")).toInt();
            return result;
        };

        LoadFilters::Options options;
        options.today = today;
        options.sort = QStringLiteral("Newest");
        QCOMPARE(ids(LoadFilters::filterAndSort(loads, options).loads), QList<int>({5, 6, 7, 4}));
        options.sort = QStringLiteral("Highest Rate");
        QCOMPARE(ids(LoadFilters::filterAndSort(loads, options).loads), QList<int>({6, 4, 7, 5}));
        options.sort = QStringLiteral("Best $/mi");
        QCOMPARE(ids(LoadFilters::filterAndSort(loads, options).loads), QList<int>({6, 7, 4, 5}));
        options.sort = QStringLiteral("Pickup Soonest");
        QCOMPARE(ids(LoadFilters::filterAndSort(loads, options).loads), QList<int>({5, 6, 4, 7}));
        options.sort = QStringLiteral("Shortest Haul");
        QCOMPARE(ids(LoadFilters::filterAndSort(loads, options).loads), QList<int>({5, 7, 4, 6}));

        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QByteArray oldCache = qgetenv("XDG_CACHE_HOME");
        const QByteArray oldTlcCache = qgetenv("TLC_CACHE_DIR");
        qputenv("XDG_CACHE_HOME", temp.path().toUtf8());
        qputenv("TLC_CACHE_DIR", temp.path().toUtf8());
        {
            Backend backend;
            backend.setEquipment(QStringLiteral("Hotshot"));
            backend.setLoadSize(QStringLiteral("LTL"));
            backend.setPickupWindow(QStringLiteral("Today"));
            backend.setMaxLengthText(QStringLiteral("50"));
            backend.setMaxWeightText(QStringLiteral("40000"));
            backend.setMinRpmText(QStringLiteral("2.5"));
            backend.setSortMode(QStringLiteral("Best $/mi"));
            backend.resetFilters();
            QCOMPARE(backend.equipment(), QStringLiteral("All"));
            QCOMPARE(backend.loadSize(), QStringLiteral("All"));
            QCOMPARE(backend.pickupWindow(), QStringLiteral("All"));
            QCOMPARE(backend.maxLengthText(), QStringLiteral("53"));
            QCOMPARE(backend.maxWeightText(), QStringLiteral("48000"));
            QCOMPARE(backend.minRpmText(), QString());
            QCOMPARE(backend.sortMode(), QStringLiteral("Newest"));
            QCOMPARE(backend.blankLengthHidden(), 0);
            QCOMPARE(backend.blankWeightHidden(), 0);
        }
        qputenv("XDG_CACHE_HOME", oldCache);
        qputenv("TLC_CACHE_DIR", oldTlcCache);
    }

    void replyBufferAssemblyAndCleanup() {
        QHash<QNetworkReply *, QByteArray> buffers;

        ChunkReply tailReply;
        buffers.insert(&tailReply, QByteArrayLiteral("head-"));
        tailReply.addChunk(QByteArrayLiteral("tail"));
        const QByteArray withFinal = Backend::finishReplyForTest(&tailReply, buffers, 1024);
        QCOMPARE(withFinal, QByteArrayLiteral("head-tail"));
        QVERIFY(buffers.isEmpty());
        QVERIFY(!tailReply.aborted());
        QVERIFY(!tailReply.property("tlcTooLarge").toBool());

        ChunkReply emptyFinalReply;
        buffers.insert(&emptyFinalReply, QByteArrayLiteral("head-only"));
        emptyFinalReply.addChunk(QByteArray());
        const QByteArray emptyFinal = Backend::finishReplyForTest(&emptyFinalReply, buffers, 1024);
        QCOMPARE(emptyFinal, QByteArrayLiteral("head-only"));
        QVERIFY(buffers.isEmpty());

        ChunkReply errorReply;
        buffers.insert(&errorReply, QByteArrayLiteral("buffered-before-error"));
        errorReply.fail(QNetworkReply::TimeoutError);
        const QByteArray errorBytes = Backend::finishReplyForTest(&errorReply, buffers, 1024);
        QCOMPARE(errorBytes, QByteArrayLiteral("buffered-before-error"));
        QVERIFY(buffers.isEmpty());
        QVERIFY(!errorReply.aborted());

        ChunkReply tooLargeReply;
        buffers.insert(&tooLargeReply, QByteArray(7, 'x'));
        tooLargeReply.addChunk(QByteArrayLiteral("yy"));
        const QByteArray oversized = Backend::finishReplyForTest(&tooLargeReply, buffers, 8);
        QCOMPARE(oversized.size(), 7);
        QVERIFY(tooLargeReply.property("tlcTooLarge").toBool());
        QVERIFY(tooLargeReply.aborted());
        QVERIFY(buffers.isEmpty());

        QHash<QNetworkReply *, QByteArray> nullBuffers;
        QCOMPARE(Backend::finishReplyForTest(nullptr, nullBuffers, 1024), QByteArray());
        QVERIFY(nullBuffers.isEmpty());
    }

    void realisticLargePostsPayloadParses() {
        QJsonArray posts;
        for (int i = 1; i <= 240; ++i) {
            QJsonObject load;
            load.insert(QStringLiteral("id"), i);
            load.insert(QStringLiteral("origin"), QStringLiteral("Detroit, MI"));
            load.insert(QStringLiteral("dest"), QStringLiteral("Nashville, TN"));
            load.insert(QStringLiteral("equip"), QStringLiteral("Box Truck"));
            load.insert(QStringLiteral("rate"), 1450 + i);
            load.insert(QStringLiteral("miles"), 536);
            load.insert(QStringLiteral("weight"), QStringLiteral("42000"));
            load.insert(QStringLiteral("truckLength"), QStringLiteral("53 ft"));
            load.insert(QStringLiteral("pickup"), QStringLiteral("Wed Dec 3"));
            load.insert(QStringLiteral("company"), QStringLiteral("Large payload fixture"));
            load.insert(QStringLiteral("status"), QStringLiteral("Open"));
            load.insert(QStringLiteral("notes"), QString(500, QLatin1Char('x')));
            posts.append(load);
        }
        QJsonObject root;
        root.insert(QStringLiteral("ok"), true);
        root.insert(QStringLiteral("posts"), posts);
        const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Compact);
        QVERIFY2(payload.size() > 173000, qPrintable(QString::number(payload.size())));

        QVariantList parsed;
        QString error;
        QVERIFY2(Backend::parsePosts(payload, parsed, error), qPrintable(error));
        QCOMPARE(parsed.size(), 240);
        QCOMPARE(parsed.first().toMap().value(QStringLiteral("id")).toInt(), 1);
        QCOMPARE(parsed.last().toMap().value(QStringLiteral("id")).toInt(), 240);
    }

    void geoMapGeometryAndProjection() {
        const auto geometry = Geo::loadMapGeometry(QString::fromLatin1(TLC_GEO_DIR));
        QVERIFY(geometry.has_value());
        QCOMPARE(geometry->states.size(), 49);
        QCOMPARE(geometry->lakes.size(), 5);
        const auto bundled = Geo::loadMapGeometryBundled();
        QVERIFY(bundled.has_value());
        QCOMPARE(bundled->states.size(), 49);
        QCOMPARE(bundled->lakes.size(), 5);

        QCOMPARE(Geo::projectMapPoint(49.5, -125.0), QPointF(22, 22));
        QCOMPARE(Geo::projectMapPoint(49.5, -66.5), QPointF(938, 22));
        QCOMPARE(Geo::projectMapPoint(24.5, -125.0), QPointF(22, 498));
        QCOMPARE(Geo::projectMapPoint(24.5, -66.5), QPointF(938, 498));
        QCOMPARE(Geo::projectMapPoint(40.0, -100.0), QPointF(413, 203));
        QCOMPARE(Geo::projectMapPoint(60.0, -170.0), QPointF(22, 22));

        const auto texas = geometry->states.value(QStringLiteral("TX")).first();
        double sumX = 0.0;
        double sumY = 0.0;
        for (const QPointF &point : texas) { sumX += point.x(); sumY += point.y(); }
        QCOMPARE(Geo::stateAt(&*geometry, sumX / texas.size(), sumY / texas.size()),
                 QStringLiteral("TX"));
        QVERIFY(Geo::radiusPixels(42.3, 250.0) > Geo::radiusPixels(42.3, 50.0));
        QVERIFY(!Geo::mapGeometryFromJson(R"({"states":{"TX":[[0,0,10,0,10,10,0,10]]},"lakes":{"L":[0,0,1,0,1]}})").has_value());
        QVERIFY(!Geo::mapGeometryFromJson(R"({"states":{"TX":[[0,0,10,0,10,10,0,10]]},"lakes":{"L":[0,0,9999,0,1,1]}})").has_value());
        QVERIFY(!Geo::mapGeometryFromJson(R"({"states":{"TX":[[0,0,"bad",0,10,10,0,10]]},"lakes":{"L":[0,0,1,0,1,1]}})").has_value());
        QVERIFY(!Geo::mapGeometryFromJson(R"({"states":{"TX":[[0,0,null,0,10,10,0,10]]},"lakes":{"L":[0,0,1,0,1,1]}})").has_value());
        QVERIFY(!Geo::mapGeometryFromJson(R"({"states":{"TX":[[0,0,10,0,10,10,0,10]]},"lakes":{"L":[0,0,"bad",0,1,1]}})").has_value());
        QVERIFY(!Geo::mapGeometryFromJson(R"({"states":{"TX":[[0,0,10,0,10,10,0,10]]},"lakes":{"L":[0,0,null,0,1,1]}})").has_value());
    }

    void noCoordinateSortsUseSiteZeroSentinel() {
        Geo::Data geo;
        geo.cities.insert(QStringLiteral("nashville, tn"), Geo::Point{36.1718, -86.785002});
        geo.cities.insert(QStringLiteral("detroit, mi"), Geo::Point{42.383037, -83.102237});
        geo.states.insert(QStringLiteral("TN"), Geo::Point{35.858, -86.350});

        QVariantMap unmapped = loadMap(1, QStringLiteral("Nashville, TN / Unmapped"),
                                       QStringLiteral("Detroit, MI"));
        QVariantMap valid = loadMap(2, QStringLiteral("Detroit, MI"),
                                    QStringLiteral("Nashville, TN"));
        QVERIFY(Geo::placeMatches(unmapped.value(QStringLiteral("origin")).toString(),
                                  QStringLiteral("Nashville, TN")));
        QVERIFY(!Geo::coords(&geo, unmapped.value(QStringLiteral("origin")).toString()).has_value());

        LoadFilters::Options origin;
        origin.geo = &geo;
        origin.origin = QStringLiteral("Nashville, TN");
        origin.originRadiusMiles = 1000;
        origin.sort = QStringLiteral("Shortest Deadhead");
        origin.today = day(2026, 12, 3);
        auto first = LoadFilters::filterAndSort({valid, unmapped}, origin).loads;
        auto reverse = LoadFilters::filterAndSort({unmapped, valid}, origin).loads;
        QCOMPARE(first.at(0).toMap().value(QStringLiteral("id")).toInt(), 1);
        QCOMPARE(first.at(1).toMap().value(QStringLiteral("id")).toInt(), 2);
        QCOMPARE(reverse.at(0).toMap().value(QStringLiteral("id")).toInt(), 1);
        QCOMPARE(reverse.at(1).toMap().value(QStringLiteral("id")).toInt(), 2);

        QVariantMap nowhere = loadMap(3, QStringLiteral("Nowhere, ZZ"),
                                      QStringLiteral("Detroit, MI"));
        LoadFilters::Options zero = origin;
        zero.originRadiusMiles = 0;
        QVERIFY(LoadFilters::filterAndSort({valid, nowhere}, zero).loads.isEmpty());
        QVERIFY(LoadFilters::filterAndSort({valid, nowhere}, origin).loads.size() == 1);
        QVERIFY(LoadFilters::filterAndSort({valid}, zero).loads.isEmpty());
        QCOMPARE(Geo::deadheadMiles(&geo, QString(), QStringLiteral("Nowhere, ZZ")),
                 std::optional<int>());

        QVariantMap unknownHaul = loadMap(4, QStringLiteral("Nowhere, ZZ"),
                                          QStringLiteral("Nowhere, ZZ"));
        QVariantMap knownHaul = loadMap(5, QStringLiteral("Detroit, MI"),
                                        QStringLiteral("Detroit, MI"));
        knownHaul.insert(QStringLiteral("miles"), 100);
        LoadFilters::Options haul;
        haul.geo = &geo;
        haul.sort = QStringLiteral("Shortest Haul");
        haul.today = day(2026, 12, 3);
        const auto hauled = LoadFilters::filterAndSort({knownHaul, unknownHaul}, haul).loads;
        QCOMPARE(hauled.size(), 2);
        QCOMPARE(hauled.at(0).toMap().value(QStringLiteral("id")).toInt(), 4);
        QCOMPARE(hauled.at(1).toMap().value(QStringLiteral("id")).toInt(), 5);
    }

    void backhaulUnknownCityUsesSameStateFallback() {
        Geo::Data geo;
        geo.cities.insert(QStringLiteral("nashville, tn"), Geo::Point{36.1718, -86.785002});
        geo.states.insert(QStringLiteral("TN"), Geo::Point{35.858, -86.350});
        const QVariantMap seed = loadMap(20, QStringLiteral("Detroit, MI"),
                                         QStringLiteral("Nashville, TN"));
        const QList<QVariantMap> loads{
            loadMap(21, QStringLiteral("Nowhere, TN"), QStringLiteral("Detroit, MI")),
        };
        const auto matches = Backhaul::find(seed, loads, day(2026, 12, 3), 7, 100.0, &geo);
        QCOMPARE(matches.size(), 1);
        QVERIFY(matches.first().fallback);
        QVERIFY(!matches.first().hasDistance);
        QVERIFY(matches.first().sameState);
    }

    void geoBundleLoadsAndMatchesCanonicalHashes() {
        const auto data = Geo::load(QString::fromLatin1(TLC_GEO_DIR));
        QVERIFY(data.has_value());
        const auto bundled = Geo::loadBundled();
        QVERIFY(bundled.has_value());
        QCOMPARE(bundled->cities.size(), 902);
        QCOMPARE(bundled->states.size(), 51);
        QCOMPARE(bundled->statePolygonCount, 49);
        QCOMPARE(bundled->lakeCount, 5);
        QCOMPARE(data->cities.size(), 902);
        QCOMPARE(data->states.size(), 51);
        QCOMPARE(data->statePolygonCount, 49);
        QCOMPARE(data->lakeCount, 5);

        const auto hashFile = [](const QString &name) {
            QFile file(QString::fromLatin1(TLC_GEO_DIR) + QLatin1Char('/') + name);
            if (!file.open(QIODevice::ReadOnly)) return QByteArray();
            return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex();
        };
        QCOMPARE(hashFile(QStringLiteral("cities.json")),
                 QByteArray("40ed5f0054212bc94ed40fe60061527e468911c273a30e8419623b0c98556d06"));
        QCOMPARE(hashFile(QStringLiteral("state-geom.json")),
                 QByteArray("5b152b4feddf36931e8258e2d71f4636c9423220af16a43d067dc787ad1d4474"));
        QCOMPARE(hashFile(QStringLiteral("NOTICE-GEO.txt")),
                 QByteArray("615a7d89e58138bd424ac7c1f39014514fd8a5269a1b5371331cf03d757b4407"));
    }

    void geoLookupDistanceFallbackAndMilesFor() {
        const auto data = Geo::load(QString::fromLatin1(TLC_GEO_DIR));
        QVERIFY(data.has_value());
        const auto detroit = Geo::coords(&*data, QStringLiteral("Detroit, MI"));
        const auto nashville = Geo::coords(&*data, QStringLiteral("Nashville, TN"));
        QVERIFY(detroit.has_value());
        QVERIFY(nashville.has_value());
        QVERIFY(Geo::validPoint(*detroit));
        const double straight = Geo::haversineMiles(*detroit, *nashville);
        QVERIFY(straight > 450.0 && straight < 650.0);
        const auto road = Geo::estRoadMiles(detroit, nashville);
        QVERIFY(road.has_value());
        QVERIFY(*road > static_cast<int>(straight));

        const auto stateFallback = Geo::coords(&*data, QStringLiteral("Nowhere, MI"));
        QVERIFY(stateFallback.has_value());
        QVERIFY(!Geo::coords(&*data, QStringLiteral("Nowhere, ZZ")).has_value());
        QVERIFY(Geo::placeMatches(QStringLiteral("Detroit, MI"), QStringLiteral("detroit")));
        QVERIFY(Geo::placeMatches(QStringLiteral("Detroit, MI"), QStringLiteral("MI")));
        QVERIFY(!Geo::placeMatches(QStringLiteral("Detroit, MI"), QStringLiteral("Ohio")));

        QCOMPARE(Geo::milesFor(536, QStringLiteral("Detroit, MI"), QStringLiteral("Nashville, TN"), &*data),
                 std::optional<int>(536));
        QCOMPARE(Geo::milesFor(0, QStringLiteral("Detroit, MI"), QStringLiteral("Nashville, TN"), &*data),
                 road);
    }

    void geoRadiusDeadheadEstMilesAndSorts() {
        const auto data = Geo::load(QString::fromLatin1(TLC_GEO_DIR));
        QVERIFY(data.has_value());
        const QVariantList loads{
            loadMap(1, QStringLiteral("Detroit, MI"), QStringLiteral("Nashville, TN"), 5000),
            loadMap(2, QStringLiteral("Cleveland, OH"), QStringLiteral("Nashville, TN"), 1200),
            loadMap(3, QStringLiteral("Atlanta, GA"), QStringLiteral("Miami, FL"), 1500),
        };

        LoadFilters::Options origin;
        origin.geo = &*data;
        origin.origin = QStringLiteral("Detroit, MI");
        origin.originRadiusMiles = 250;
        origin.sort = QStringLiteral("Highest Rate");
        origin.today = day(2026, 12, 3);
        const auto nearby = LoadFilters::filterAndSort(loads, origin);
        QCOMPARE(nearby.loads.size(), 2);
        QCOMPARE(nearby.loads.at(0).toMap().value(QStringLiteral("id")).toInt(), 1);
        QCOMPARE(nearby.loads.at(1).toMap().value(QStringLiteral("id")).toInt(), 2);

        LoadFilters::Options destination;
        destination.geo = &*data;
        destination.dest = QStringLiteral("Nashville, TN");
        destination.today = day(2026, 12, 3);
        const auto exactDest = LoadFilters::filterAndSort(loads, destination);
        QCOMPARE(exactDest.loads.size(), 2);

        LoadFilters::Options deadhead;
        deadhead.geo = &*data;
        deadhead.origin = QStringLiteral("Detroit, MI");
        deadhead.sort = QStringLiteral("Shortest Deadhead");
        deadhead.today = day(2026, 12, 3);
        const auto nearest = LoadFilters::filterAndSort(loads, deadhead);
        QCOMPARE(nearest.loads.first().toMap().value(QStringLiteral("id")).toInt(), 1);

        LoadFilters::Options best;
        best.geo = &*data;
        best.sort = QStringLiteral("Best $/mi");
        best.today = day(2026, 12, 3);
        const auto ranked = LoadFilters::filterAndSort(loads, best);
        QCOMPARE(ranked.loads.first().toMap().value(QStringLiteral("id")).toInt(), 1);

        const QVariantMap seed = loadMap(99, QStringLiteral("Detroit, MI"),
                                         QStringLiteral("Nashville, TN"), 0);
        const QList<QVariantMap> backhaulLoads{
            loadMap(100, QStringLiteral("Franklin, TN"), QStringLiteral("Detroit, MI"), 900),
            loadMap(101, QStringLiteral("Miami, FL"), QStringLiteral("Detroit, MI"), 1100),
        };
        const auto geoMatches = Backhaul::find(seed, backhaulLoads, day(2026, 12, 3), 7, 100.0, &*data);
        QCOMPARE(geoMatches.size(), 1);
        QCOMPARE(geoMatches.first().load.value(QStringLiteral("id")).toInt(), 100);
        QVERIFY(geoMatches.first().hasDistance);
        QVERIFY(!geoMatches.first().exactCity);
    }

    void signedValuesHugeKAndStrictPickupWindow() {
        QVERIFY(!LoadFilters::parseLengthFt(QStringLiteral("-53 ft")).has_value());
        QVERIFY(!LoadFilters::parseLengthFt(QStringLiteral("+53 ft")).has_value());
        QVERIFY(!LoadFilters::parseWeightLbs(QStringLiteral("-45000")).has_value());
        QVERIFY(!LoadFilters::parseWeightLbs(QStringLiteral("+45,000")).has_value());
        QVERIFY(!LoadFilters::parseWeightLbs(QStringLiteral("999999999999k")).has_value());
        QCOMPARE(LoadFilters::parseWeightLbs(QStringLiteral("45k")), std::optional<int>(45000));

        QCOMPARE(LoadFilters::parsePickupDate(QStringLiteral("Thu Dec 31"), day(2027, 1, 1)),
                 std::optional<QDate>(day(2026, 12, 31)));
        QVERIFY(!LoadFilters::parsePickupDate(QStringLiteral("Jul 1"), day(2026, 12, 30)).has_value());
        QVERIFY(!LoadFilters::parsePickupDate(QStringLiteral("Feb 29"), day(2027, 3, 1)).has_value());
    }

    void destroyedReplyCleanupRemovesBuffersAndPointers() {
        ChunkReply reply;
        QHash<QNetworkReply *, QByteArray> buffers;
        buffers.insert(&reply, QByteArrayLiteral("partial"));
        QNetworkReply *routeReply = &reply;
        QNetworkReply *ratesReply = nullptr;
        Backend::forgetReplyForTest(&reply, buffers, routeReply, ratesReply);
        QVERIFY(buffers.isEmpty());
        QVERIFY(routeReply == nullptr);
        QVERIFY(ratesReply == nullptr);

        QNetworkReply *unrelated = reinterpret_cast<QNetworkReply *>(0x1);
        buffers.insert(&reply, QByteArrayLiteral("again"));
        routeReply = unrelated;
        ratesReply = &reply;
        Backend::forgetReplyForTest(&reply, buffers, routeReply, ratesReply);
        QVERIFY(buffers.isEmpty());
        QCOMPARE(routeReply, unrelated);
        QVERIFY(ratesReply == nullptr);
    }

    void privateFileWriterEnforcesPermissionsAndRejectsSymlink() {
#ifdef Q_OS_WIN
        QSKIP("Windows uses the reparse-point/ACL adapter; POSIX symlink and mode assertions do not apply");
#endif
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString path = temp.path() + QStringLiteral("/private/posts.json");
        bool sawPrivateTemp = false;
        QVERIFY(LocalStorage::writeFileAtomic(
            path, QByteArrayLiteral("{}"), nullptr,
            [&](const QString &tempPath) {
                sawPrivateTemp = hasNoGroupOrOtherPermissions(QFileInfo(tempPath));
            }));
        QVERIFY(sawPrivateTemp);
        QVERIFY(hasNoGroupOrOtherPermissions(QFileInfo(path)));
        QVERIFY(hasNoGroupOrOtherPermissions(QFileInfo(QFileInfo(path).absolutePath())));

        QByteArray roundTrip;
        bool exists = false;
        QVERIFY(LocalStorage::readFile(path, 1024, roundTrip, &exists));
        QVERIFY(exists);
        QCOMPARE(roundTrip, QByteArrayLiteral("{}"));

        const QString target = temp.path() + QStringLiteral("/target.json");
        {
            QFile file(target);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QByteArrayLiteral("{}"));
        }
        const QString link = temp.path() + QStringLiteral("/link.json");
        QVERIFY(QFile::link(target, link));
        QVERIFY(!LocalStorage::writeFileAtomic(link, QByteArrayLiteral("changed")));
        QVERIFY(!LocalStorage::readFile(link, 1024, roundTrip, &exists));
    }
};

QTEST_GUILESS_MAIN(TestParity)
#include "test_parity.moc"
