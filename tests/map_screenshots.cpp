#include "backend.h"
#include "theme.h"
#include "api_client.h"

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSet>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <cstdio>
#include <vector>

namespace {

void settle(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

struct ShotStats {
    int width = 0;
    int height = 0;
    int colors = 0;
    double nonBlack = 0.0;
};

ShotStats inspect(const QImage &image) {
    ShotStats stats;
    stats.width = image.width();
    stats.height = image.height();
    QSet<QRgb> colors;
    qint64 nonBlack = 0;
    qint64 total = 0;
    for (int y = 0; y < image.height(); y += 2) {
        for (int x = 0; x < image.width(); x += 2) {
            const QRgb pixel = image.pixel(x, y);
            colors.insert(pixel);
            const int r = qRed(pixel), g = qGreen(pixel), b = qBlue(pixel);
            if (r > 12 || g > 16 || b > 20) ++nonBlack;
            ++total;
        }
    }
    stats.colors = colors.size();
    stats.nonBlack = total > 0 ? static_cast<double>(nonBlack) / static_cast<double>(total) : 0.0;
    return stats;
}

QJsonObject makeLoad(int id, const QString &origin, const QString &dest, const QString &equip,
                     int rate, int miles, const QString &company, const QString &rateNote,
                     int postedMinutesAgo) {
    QJsonObject load;
    load.insert(QStringLiteral("id"), id);
    load.insert(QStringLiteral("origin"), origin);
    load.insert(QStringLiteral("dest"), dest);
    load.insert(QStringLiteral("miles"), miles);
    load.insert(QStringLiteral("equip"), equip);
    load.insert(QStringLiteral("weight"), QStringLiteral("42000"));
    load.insert(QStringLiteral("rate"), rate);
    load.insert(QStringLiteral("rateNote"), rateNote);
    load.insert(QStringLiteral("pickup"), id % 3 == 0 ? QStringLiteral("Mon Dec 28") : QStringLiteral("Sun Dec 27"));
    load.insert(QStringLiteral("company"), company);
    load.insert(QStringLiteral("truckLength"), QStringLiteral("53 ft"));
    load.insert(QStringLiteral("commodity"), QStringLiteral("General freight"));
    load.insert(QStringLiteral("terms"), QStringLiteral("quick pay"));
    load.insert(QStringLiteral("net30"), false);
    load.insert(QStringLiteral("boosted"), postedMinutesAgo < 8);
    load.insert(QStringLiteral("status"), QStringLiteral("Open"));
    load.insert(QStringLiteral("isNew"), postedMinutesAgo < 15);
    load.insert(QStringLiteral("postedMinutesAgo"), postedMinutesAgo);
    load.insert(QStringLiteral("created_at"), QStringLiteral("2026-12-27T07:00:00Z"));
    return load;
}

QJsonArray buildFixture() {
    QJsonArray posts;
    int id = 1001;
    struct Corridor { const char *origin; const char *dest; const char *equip; int rate; int miles; const char *company; };
    const Corridor corridor[] = {
        {"Chicago, IL", "Minneapolis, MN", "Dry Van", 3200, 410, "Northstar Freight"},
        {"Minneapolis, MN", "Milwaukee, WI", "Dry Van", 2800, 340, "Great Lakes Carriers"},
        {"Minneapolis, MN", "Chicago, IL", "Reefer", 2600, 410, "Northstar Freight"},
        {"St. Paul, MN", "Chicago, IL", "Dry Van", 2400, 410, "Midwest Line"},
        {"Minneapolis, MN", "Des Moines, IA", "Flatbed", 1900, 240, "Prairie Flatbed"},
        {"Duluth, MN", "Minneapolis, MN", "Dry Van", 1100, 155, "North Shore"},
        {"Rochester, MN", "St. Paul, MN", "Reefer", 850, 90, "Mayo Freight"},
        {"Madison, WI", "Minneapolis, MN", "Step Deck", 1700, 280, "Badger Heavy"},
        {"Milwaukee, WI", "Detroit, MI", "Dry Van", 1500, 380, "Great Lakes Carriers"},
        {"Grand Rapids, MI", "Minneapolis, MN", "Hotshot", 2100, 620, "Westline"},
        {"Chicago, IL", "Detroit, MI", "Dry Van", 1400, 280, "Northstar Freight"},
        {"Detroit, MI", "Nashville, TN", "Dry Van", 2200, 540, "Northline"},
        {"Minneapolis, MN", "Denver, CO", "Reefer", 3400, 930, "Northstar Freight"},
        {"St. Paul, MN", "Kansas City, MO", "Dry Van", 2100, 440, "Midwest Line"},
        {"Minneapolis, MN", "Indianapolis, IN", "Dry Van", 2300, 600, "Great Lakes Carriers"},
        {"Milwaukee, WI", "Chicago, IL", "Box Truck", 650, 95, "Lakefront"}
    };
    int age = 1;
    for (const auto &c : corridor) {
        const bool unpriced = age == 13;
        posts.append(makeLoad(id++, QString::fromLatin1(c.origin), QString::fromLatin1(c.dest),
                              QString::fromLatin1(c.equip), unpriced ? 0 : c.rate, c.miles,
                              QString::fromLatin1(c.company), unpriced ? QStringLiteral("Rate not posted") : QString(),
                              age++));
    }

    const std::vector<QString> cities = {
        "Detroit, MI", "Chicago, IL", "Minneapolis, MN", "St. Paul, MN", "Milwaukee, WI",
        "Indianapolis, IN", "Columbus, OH", "Cleveland, OH", "Cincinnati, OH", "Toledo, OH",
        "Grand Rapids, MI", "Madison, WI", "Des Moines, IA", "Kansas City, MO", "St. Louis, MO",
        "Omaha, NE", "Louisville, KY", "Nashville, TN", "Memphis, TN", "Atlanta, GA",
        "Charlotte, NC", "Jacksonville, FL", "Orlando, FL", "Miami, FL", "Tampa, FL",
        "Dallas, TX", "Houston, TX", "Oklahoma City, OK", "New Orleans, LA", "Denver, CO",
        "Phoenix, AZ", "Las Vegas, NV", "Salt Lake City, UT", "Los Angeles, CA", "San Diego, CA",
        "San Francisco, CA", "Portland, OR", "Seattle, WA", "Boston, MA", "New York, NY",
        "Philadelphia, PA", "Pittsburgh, PA", "Baltimore, MD", "Richmond, VA", "Boise, ID"
    };
    const QStringList equips = {
        "Dry Van", "Reefer", "Flatbed", "Step Deck", "Power Only", "Box Truck", "Hotshot", "Straight Truck"
    };
    const QStringList companies = {
        "Northline", "Great Lakes Carriers", "Midwest Line", "Westline", "Southstar",
        "Lakeshore", "Prairie Flatbed", "Northstar Freight", "Buckeye", "Summit Logistics"
    };
    int bulk = 0;
    for (size_t i = 0; i < cities.size(); ++i) {
        for (int j = 0; j < 3; ++j) {
            const QString origin = cities[i];
            const QString dest = cities[(i * 5 + j * 3 + 7) % cities.size()];
            if (origin == dest) continue;
            const QString equip = equips[(static_cast<int>(i) + j) % equips.size()];
            const bool unpriced = ((static_cast<int>(i) + j) % 11) == 0;
            const int rate = unpriced ? 0 : 650 + ((static_cast<int>(i) * 137 + j * 211) % 3100);
            const int miles = 140 + ((static_cast<int>(i) * 97 + j * 53) % 1250);
            posts.append(makeLoad(id++, origin, dest, equip, rate, miles,
                                  companies[(static_cast<int>(i) + j) % companies.size()],
                                  unpriced ? QStringLiteral("Rate not posted") : QString(),
                                  20 + bulk));
            ++bulk;
        }
    }
    return posts;
}

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Trackwell"));
    QCoreApplication::setApplicationName(QStringLiteral("tlc-loads-linux-screenshots"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.4.1"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    const QString outputDir = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                       : QDir::tempPath() + QStringLiteral("/builder325-shots");
    if (!QDir().mkpath(outputDir)) {
        std::fprintf(stderr, "SHOT_OUTPUT_DIR_FAILED %s\n", outputDir.toLocal8Bit().constData());
        return 2;
    }

    QTemporaryDir fixtureDir(QDir::tempPath() + QStringLiteral("/builder325-fixture-XXXXXX"));
    if (!fixtureDir.isValid()) return 3;
    const QString cacheRoot = fixtureDir.path();
    const QString cacheDir = cacheRoot + QStringLiteral("/tlc-loads-linux");
    if (!QDir().mkpath(cacheDir)) return 4;
    QFile::setPermissions(cacheRoot, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QFile::setPermissions(cacheDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QJsonArray posts = buildFixture();
    QJsonObject cacheRootObject;
    cacheRootObject.insert(QStringLiteral("savedAt"), QDateTime::currentMSecsSinceEpoch());
    cacheRootObject.insert(QStringLiteral("posts"), posts);
    QFile cacheFile(cacheDir + QStringLiteral("/posts.json"));
    if (!cacheFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) return 5;
    cacheFile.write(QJsonDocument(cacheRootObject).toJson(QJsonDocument::Compact));
    cacheFile.close();
    qputenv("TLC_CACHE_DIR", cacheRoot.toUtf8());
    qputenv("XDG_CACHE_HOME", cacheRoot.toUtf8());
    qputenv("XDG_STATE_HOME", cacheRoot.toUtf8());
    qputenv("TLC_STATE_DIR", cacheRoot.toUtf8());
    qunsetenv("TLC_THEME");
    qputenv("XDG_CONFIG_HOME", cacheRoot.toUtf8());

    Backend backend;
    if (backend.allCount() < 100) {
        std::fprintf(stderr, "SHOT_FIXTURE_LOAD_FAILED count=%d\n", backend.allCount());
        return 6;
    }
    const QVariantMap probe = backend.mapPointForPlace(QStringLiteral("Minneapolis, MN"));
    if (!probe.contains(QStringLiteral("x"))) {
        std::fprintf(stderr, "SHOT_GEO_PROBE_FAILED\n");
        return 7;
    }
    std::printf("SHOT_FIXTURE count=%d minneapolis_x=%.2f\n", backend.allCount(), probe.value(QStringLiteral("x")).toDouble());

    Theme theme;
    ApiClient api;
    api.setTestConfig(true, true, QStringLiteral("/app/challenge"));
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("api"), &api);
    engine.load(QUrl::fromLocalFile(QStringLiteral(TLC_SOURCE_DIR "/src/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        std::fprintf(stderr, "SHOT_QML_LOAD_FAILED\n");
        return 8;
    }
    QObject *rootObj = engine.rootObjects().constFirst();
    QQuickWindow *window = qobject_cast<QQuickWindow *>(rootObj);
    if (!window) {
        std::fprintf(stderr, "SHOT_WINDOW_CAST_FAILED\n");
        return 9;
    }
    rootObj->setProperty("width", 1440);
    rootObj->setProperty("height", 920);
    window->resize(1440, 920);
    rootObj->setProperty("viewMode", QStringLiteral("Map"));
    rootObj->setProperty("showMap", false);
    settle(700);

    QObject *mapBoard = rootObj->findChild<QObject *>(QStringLiteral("mapBoardView"));
    QObject *mapView = rootObj->findChild<QObject *>(QStringLiteral("boardSchematicMap"));
    if (!mapBoard || !mapView) {
        std::fprintf(stderr, "SHOT_MAP_CHILDREN_MISSING board=%d view=%d\n", mapBoard ? 1 : 0, mapView ? 1 : 0);
        return 10;
    }

    auto capture = [&](const QString &name, bool requireChain) -> int {
        settle(650);
        const QImage frame = window->grabWindow();
        if (frame.isNull() || frame.width() < 900 || frame.height() < 600) {
            std::fprintf(stderr, "SHOT_GRAB_FAILED %s\n", name.toLocal8Bit().constData());
            return 11;
        }
        const ShotStats stats = inspect(frame);
        if (stats.colors < 220 || stats.nonBlack < 0.25) {
            std::fprintf(stderr, "SHOT_BLANK_OR_LOW_VARIANCE %s colors=%d nonblack=%.3f\n",
                         name.toLocal8Bit().constData(), stats.colors, stats.nonBlack);
            return 12;
        }
        const QString path = outputDir + QStringLiteral("/") + name;
        if (!frame.save(path)) {
            std::fprintf(stderr, "SHOT_SAVE_FAILED %s\n", path.toLocal8Bit().constData());
            return 13;
        }
        const QVariant chain = rootObj->property("activeChainLegs");
        const int chainCount = chain.canConvert<QVariantList>() ? chain.toList().size() : -1;
        if (requireChain && chainCount < 2) {
            std::fprintf(stderr, "SHOT_CHAIN_MISSING count=%d\n", chainCount);
            return 14;
        }
        std::printf("SCREENSHOT_OK name=%s path=%s w=%d h=%d colors=%d nonblack=%.3f bytes=%lld chain=%d zoom=%.2f\n",
                    name.toLocal8Bit().constData(), path.toLocal8Bit().constData(),
                    stats.width, stats.height, stats.colors, stats.nonBlack,
                    static_cast<long long>(QFileInfo(path).size()), chainCount,
                    mapView->property("zoom").toDouble());
        return 0;
    };

    // 01 — national overview: state geometry, clusters/markers, load cards side-by-side.
    mapBoard->setProperty("region", QStringLiteral("US"));
    mapView->setProperty("zoom", 1.0);
    mapView->setProperty("panX", 0.0);
    mapView->setProperty("panY", 0.0);
    if (int rc = capture(QStringLiteral("01-map-overview-clusters.png"), false)) return rc;

    // 02 — zoomed Midwest/MN regional corridor with crisp borders, decluttered markers, zoom controls.
    mapBoard->setProperty("region", QStringLiteral("Midwest"));
    if (int rc = capture(QStringLiteral("02-map-zoomed-corridor.png"), false)) return rc;

    // 03 — card <-> map two-way highlight: selected route arc + chained/backhaul legs + highlighted card.
    QVariant selected;
    const QVariantList visibleLoads = backend.visible();
    for (const QVariant &item : visibleLoads) {
        const QVariantMap load = item.toMap();
        if (load.value(QStringLiteral("id")).toInt() == 1001) {
            selected = load;
            break;
        }
    }
    if (!selected.isValid()) {
        std::fprintf(stderr, "SHOT_FIXTURE_SELECTED_MISSING\n");
        return 15;
    }
    const QVariantList directMatches = backend.backhaulsQuery(
        QStringLiteral("Minneapolis, MN"), QStringLiteral("Chicago, IL"), 300,
        QString(), 1001);
    std::printf("SHOT_DIRECT_CHAIN count=%d\n", static_cast<int>(directMatches.size()));
    rootObj->setProperty("selectedLoad", selected);
    mapBoard->setProperty("region", QStringLiteral("Midwest"));
    settle(300);
    if (int rc = capture(QStringLiteral("03-map-card-chain-highlight.png"), true)) return rc;

    return 0;
}
