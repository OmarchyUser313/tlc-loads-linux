#include "backend.h"
#include "theme.h"
#include "server_settings.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTemporaryDir>
#include <QVariantMap>
#include <QtTest>

class TestCore final : public QObject {
    Q_OBJECT

private slots:
    void serverOriginNormalizationAndIpv6() {
        QCOMPARE(ServerSettings::normalize("https://tlcloads.com"), QString("https://tlcloads.com"));
        QCOMPARE(ServerSettings::normalize("https://EXAMPLE.test/"), QString("https://example.test"));
        QCOMPARE(ServerSettings::normalize("https://example.test:8443"), QString("https://example.test:8443"));
        QCOMPARE(ServerSettings::normalize("https://example.test:443"), QString("https://example.test"));
        QCOMPARE(ServerSettings::normalize("https://[::1]:8443"), QString("https://[::1]:8443"));
        QCOMPARE(ServerSettings::normalize("https://[2001:db8::1]"), QString("https://[2001:db8::1]"));
        QVERIFY(ServerSettings::versionUrl("https://custom.example").endsWith("/app/version.json"));
        QVERIFY(ServerSettings::versionUrl("https://custom.example").startsWith("https://custom.example/"));
    }

    void serverOriginRejectsUnsafeForms() {
        const QStringList bad = {
            "http://localhost", "http://127.0.0.1", "http://10.0.2.2",
            "javascript:alert(1)", "file:///tmp/x", "data:text/plain,x",
            "https://user:pass@example.test", "https://example.test/x",
            "https://example.test?x=1", "https://example.test#frag",
            "https://example.test:0", "https://example.test:99999",
            "https://example.test:0443", "https://example.test.", "https://.example.test",
            "https://example..test", "https://", "", "https://example.test bad",
        };
        for (const QString &raw : bad) QVERIFY2(ServerSettings::normalize(raw).isEmpty(), qPrintable(raw));
        QVERIFY(!ServerSettings::normalize("https://[::1]", false).isEmpty());
    }

    void serverOriginDebugCleartextOnlyLoopback() {
        QCOMPARE(ServerSettings::normalize("http://localhost", true), QString("http://localhost"));
        QCOMPARE(ServerSettings::normalize("http://127.0.0.1", true), QString("http://127.0.0.1"));
        QCOMPARE(ServerSettings::normalize("http://[::1]", true), QString("http://[::1]"));
        QVERIFY(ServerSettings::normalize("http://192.168.1.4", true).isEmpty());
        QVERIFY(ServerSettings::normalize("http://example.test", true).isEmpty());
    }

    void serverTestStatusUiUsesApprovedStrings() {
        QFile qml(QStringLiteral(TLC_SOURCE_DIR "/src/Main.qml"));
        QVERIFY(qml.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString text = QString::fromUtf8(qml.readAll());
        QVERIFY(text.contains(QStringLiteral("backend.serverTestState")));
        QVERIFY(text.contains(QStringLiteral("serverTestState === \"loading\"")));
        QVERIFY(text.contains(QStringLiteral("Testing connection…")));
        QVERIFY(text.contains(QStringLiteral("Connection OK.")));
        QVERIFY(text.contains(QStringLiteral("Connection unavailable.")));
        QVERIFY(text.contains(QStringLiteral("backend.resetServerTestState()")));
    }

    void serverTestStateStartsAndResetsIdle() {
        Backend backend;
        QCOMPARE(backend.serverTestState(), QStringLiteral("idle"));
        QVERIFY(!backend.saveServerUrl(QStringLiteral("http://example.test")));
        QCOMPARE(backend.serverTestState(), QStringLiteral("idle"));
    }

    void resetFiltersKeepsSessionHiddenAndFreshBackendIsEmpty() {
        Backend backend;
        QCOMPARE(backend.hiddenCount(), 0);
        backend.hideLoad(7);
        QCOMPARE(backend.hiddenCount(), 1);
        backend.resetFilters();
        QCOMPARE(backend.hiddenCount(), 1);
        Backend fresh;
        QCOMPARE(fresh.hiddenCount(), 0);
    }

    void backendContactIntentsAcceptPostedOnlyAndRejectInvalid() {
        QVariantMap posted;
        posted.insert("brokerPhone", "(313) 555-1212");
        posted.insert("brokerEmail", "broker@example.com");
        QCOMPARE(Backend::validatedTelUri(posted), QString("tel:3135551212"));
        QCOMPARE(Backend::validatedEmailUri(posted), QString("mailto:broker@example.com"));

        QVariantMap unposted;
        QVERIFY(Backend::validatedTelUri(unposted).isEmpty());
        QVERIFY(Backend::validatedEmailUri(unposted).isEmpty());

        QVariantMap invalid;
        invalid.insert("brokerPhone", "313-555-1212 x9");
        invalid.insert("brokerEmail", "a@b.com?subject=x");
        QVERIFY(Backend::validatedTelUri(invalid).isEmpty());
        QVERIFY(Backend::validatedEmailUri(invalid).isEmpty());
    }

    void hiddenLoadsStayOutOfVisibleListAndAreSessionOnly() {
        QVariantList loads;
        QVariantMap first;
        first.insert("id", 1);
        QVariantMap second;
        second.insert("id", 2);
        loads << first << second;
        QSet<int> hidden;
        hidden.insert(1);
        const QVariantList visible = Backend::withoutHidden(loads, hidden);
        QCOMPARE(visible.size(), 1);
        QCOMPARE(visible.first().toMap().value("id").toInt(), 2);
        QCOMPARE(Backend::withoutHidden(loads, QSet<int>()).size(), 2);
    }

    void parsePostsSupportsNullableAndOptionalFields() {
        const QByteArray json = R"JSON({
          "ok": true,
          "posts": [
            {"id": 1, "origin": "Detroit, MI", "dest": "Nashville, TN",
             "miles": null, "equip": "Box Truck", "rate": 1450,
             "rateNote": "", "weight": "8,279", "pickup": "Wed Dec 2",
             "company": "Example", "brokerPhone": "", "brokerEmail": "",
             "notes": "read-only", "truckLength": "26 ft"},
            {"id": 2, "origin": "Chicago, IL", "dest": "Laredo, TX",
             "miles": 1352, "equip": "Power Only", "rate": 0,
             "rateNote": "Rate not shown", "pickup": "Thu Dec 3"}
          ]
        })JSON";
        QVariantList loads;
        QString error;
        QVERIFY2(Backend::parsePosts(json, loads, error), qPrintable(error));
        QCOMPARE(loads.size(), 2);
        const QVariantMap first = loads.at(0).toMap();
        const QVariantMap second = loads.at(1).toMap();
        QCOMPARE(first.value("id").toInt(), 1);
        QCOMPARE(first.value("miles"), QVariant());
        QCOMPARE(first.value("rate").toInt(), 1450);
        QCOMPARE(first.value("equip").toString(), QStringLiteral("Box Truck"));
        QCOMPARE(second.value("rate").toInt(), 0);
        QCOMPARE(second.value("rateNote").toString(), QStringLiteral("Rate not shown"));
        QCOMPARE(second.value("miles").toInt(), 1352);
        QCOMPARE(first.value("truckLength").toString(), QStringLiteral("26 ft"));
    }

    void malformedPostsAreRejected() {
        QVariantList loads;
        QString error;
        QVERIFY(!Backend::parsePosts("not json", loads, error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!Backend::parsePosts(R"({"ok":false,"posts":[]})", loads, error));
    }

    void equipmentSearchRatedAndSortCompose() {
        QVariantList loads;
        auto add = [&](int id, const QString &origin, const QString &dest,
                       const QString &equip, int rate, int age,
                       const QString &pickup) {
            QVariantMap load;
            load.insert("id", id);
            load.insert("origin", origin);
            load.insert("dest", dest);
            load.insert("equip", equip);
            load.insert("rate", rate);
            load.insert("postedMinutesAgo", age);
            load.insert("pickup", pickup);
            load.insert("company", "Example");
            load.insert("notes", "");
            load.insert("rateNote", rate > 0 ? "" : "Rate not shown");
            loads.append(load);
        };
        add(1, "Chicago, IL", "Nashville, TN", "Box Truck", 1450, 30, "Fri Dec 5");
        add(2, "Chicago, IL", "Laredo, TX", "Power Only", 900, 10, "Wed Dec 2");
        add(3, "Detroit, MI", "Laredo, TX", "Power Only", 0, 20, "Thu Dec 3");

        const auto allChicago = Backend::filterAndSort(loads, "chicago", "All", false, "Newest");
        QCOMPARE(allChicago.size(), 2);
        QCOMPARE(allChicago.at(0).toMap().value("id").toInt(), 2);

        const auto power = Backend::filterAndSort(loads, "", "power_only", false, "Newest");
        QCOMPARE(power.size(), 2);
        const auto rated = Backend::filterAndSort(loads, "", "All", true, "Highest Rate");
        QCOMPARE(rated.size(), 2);
        QCOMPARE(rated.at(0).toMap().value("id").toInt(), 1);
        QCOMPARE(rated.at(1).toMap().value("id").toInt(), 2);

        const auto soonest = Backend::filterAndSort(loads, "", "All", false, "Pickup Soonest");
        QCOMPARE(soonest.at(0).toMap().value("id").toInt(), 2);
        QCOMPARE(soonest.at(1).toMap().value("id").toInt(), 3);
        QCOMPARE(soonest.at(2).toMap().value("id").toInt(), 1);

        const auto box = Backend::filterAndSort(loads, "", "Box Truck", true, "Newest");
        QCOMPARE(box.size(), 1);
        QCOMPARE(box.first().toMap().value("id").toInt(), 1);
    }

    void configParsingAndInvalidConfigAreSafe() {
        QVERIFY(Backend::parseConfig(R"({"ok":true,"escrowLive":true,"escrowMock":false})"));
        QVERIFY(!Backend::parseConfig("not json"));
        QVERIFY(!Backend::parseConfig("[]"));
    }

    void themeParsesLiveColorsAndHasFallback() {
        const auto parsed = Theme::parseToml(
            "mode = \"dark\"\n"
            "accent = \"#f7931a\"\n"
            "background = \"#050b07\"\n"
            "foreground = \"#c8f5d4\"\n"
            "lighter_background = \"#0b170f\"\n"
            "red = \"#ff4d2e\"\n");
        QCOMPARE(parsed.value("accent"), QColor("#f7931a"));
        QCOMPARE(parsed.value("background"), QColor("#050b07"));
        QCOMPARE(parsed.value("foreground"), QColor("#c8f5d4"));
        QCOMPARE(parsed.value("lighter_background"), QColor("#0b170f"));
        QVERIFY(parsed.contains("red"));
        QVERIFY(Theme::fallbackPalette().contains("accent"));
        QVERIFY(Theme::fallbackPalette().value("background").isValid());
        QCOMPARE(Theme::parseToml("not toml").size(), 0);
    }

    void disclaimerIsTheApprovedReadOnlyCopy() {
        const Backend backend;
        QCOMPARE(backend.escrowDisclaimer(),
                 QStringLiteral("Escrow is not live — that section is a demonstration of how it would work."));
        QCOMPARE(backend.approvalDisclaimer(),
                 QStringLiteral("Trackwell Logistics is a dispatch agency, not a broker. "
                                "Rates and loads are subject to confirmation; the dispatch desk approves every load, "
                                "and C.H. Robinson loads follow a separate approval route."));

        const QString all = backend.escrowDisclaimer() + QLatin1Char('\n')
                          + backend.approvalDisclaimer();
        QVERIFY(!all.contains(QStringLiteral("first load")));
        QVERIFY(!all.contains(QStringLiteral("LLC")));
        QVERIFY(!all.contains(QStringLiteral("funds held"), Qt::CaseInsensitive));
        QVERIFY(!all.contains(QStringLiteral("escrow is live"), Qt::CaseInsensitive));
        QVERIFY(!all.contains(QStringLiteral("guarantee"), Qt::CaseInsensitive));
        QVERIFY(!all.contains(QStringLiteral("promise"), Qt::CaseInsensitive));
    }

    void sizeLimitHelpersRejectOversizedResponses() {
        QCOMPARE(Backend::MaxResponseBytes, qint64(8 * 1024 * 1024));
        QVERIFY(!Backend::wouldExceedSizeLimit(0, 0));
        QVERIFY(!Backend::wouldExceedSizeLimit(Backend::MaxResponseBytes - 1, 1));
        QVERIFY(Backend::wouldExceedSizeLimit(Backend::MaxResponseBytes, 1));
        QVERIFY(Backend::contentLengthTooLarge(Backend::MaxResponseBytes + 1));
        QVERIFY(!Backend::contentLengthTooLarge(Backend::MaxResponseBytes));
    }

    void postsFetchRequestsLimit5000AndParsesLargeFixtures() {
        // Brief 323: 5,000-row public cap parity; 2,336-row live fixture passes, >5,000 rejects cleanly.
        QFile source(QStringLiteral(TLC_SOURCE_DIR "/src/backend.cpp"));
        QVERIFY(source.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString backendSource = QString::fromUtf8(source.readAll());
        QVERIFY(backendSource.contains(QStringLiteral("serverEndpoint(QStringLiteral(\"/api/posts?limit=5000\"))")));
        QVERIFY(!backendSource.contains(QStringLiteral("serverEndpoint(QStringLiteral(\"/api/posts\"))")));
        auto fixture = [](int count) {
            QJsonArray posts;
            for (int i = 0; i < count; ++i) {
                QJsonObject post;
                post.insert(QStringLiteral("id"), i + 1);
                post.insert(QStringLiteral("origin"), QStringLiteral("Detroit, MI"));
                post.insert(QStringLiteral("dest"), QStringLiteral("Nashville, TN"));
                post.insert(QStringLiteral("equip"), QStringLiteral("Dry Van"));
                posts.append(post);
            }
            QJsonObject root;
            root.insert(QStringLiteral("ok"), true);
            root.insert(QStringLiteral("posts"), posts);
            return QJsonDocument(root).toJson(QJsonDocument::Compact);
        };
        QVariantList loads;
        QString error;
        QVERIFY2(Backend::parsePosts(fixture(2336), loads, error), qPrintable(error));
        QCOMPARE(loads.size(), 2336);
        loads.clear(); error.clear();
        QVERIFY2(Backend::parsePosts(fixture(5000), loads, error), qPrintable(error));
        QCOMPARE(loads.size(), 5000);
        loads.clear(); error.clear();
        QVERIFY(!Backend::parsePosts(fixture(5001), loads, error));
        QCOMPARE(error, QStringLiteral("Posts document exceeds load limit"));
        QVERIFY(loads.isEmpty());
    }

    void oversizedCacheIsIgnored() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QByteArray oldCache = qgetenv("XDG_CACHE_HOME");
        const QByteArray oldTlcCache = qgetenv("TLC_CACHE_DIR");
        QVERIFY(QDir().mkpath(temp.path() + QStringLiteral("/tlc-loads-linux")));

        QFile file(temp.path() + QStringLiteral("/tlc-loads-linux/posts.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray oversized(static_cast<int>(Backend::MaxResponseBytes) + 1, 'x');
        QCOMPARE(file.write(oversized), oversized.size());
        file.close();

        qputenv("XDG_CACHE_HOME", temp.path().toUtf8());
        qputenv("TLC_CACHE_DIR", temp.path().toUtf8());
        {
            const Backend backend;
            QCOMPARE(backend.allCount(), 0);
            QVERIFY(backend.offline());
            QVERIFY(backend.statusText().contains(QStringLiteral("No saved copy")));
        }
        qputenv("XDG_CACHE_HOME", oldCache);
        qputenv("TLC_CACHE_DIR", oldTlcCache);
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "test_core.moc"
