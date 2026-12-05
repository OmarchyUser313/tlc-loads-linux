#include "backhaul.h"
#include "contact_intent.h"
#include "cost_model.h"
#include "geo.h"

#include <QVariantMap>
#include <QtTest>

#include <cmath>

class TestLx1 final : public QObject {
    Q_OBJECT

private slots:
    void costDefaultsTo185() {
        CostSettings s;
        QCOMPARE(CostModel::costPerMile(s), 1.85);
    }

    void costFromMpgDieselFixed() {
        CostSettings s{QString(), QStringLiteral("9"), QStringLiteral("3.85"),
                       QStringLiteral("0")};
        QVERIFY(std::abs(CostModel::costPerMile(s) - (3.85 / 9.0)) < 1e-9);
        CostSettings fixed{QString(), QStringLiteral("9"), QStringLiteral("3.85"),
                           QStringLiteral("0.10")};
        QVERIFY(std::abs(CostModel::costPerMile(fixed) - (3.85 / 9.0 + 0.10)) < 1e-9);
    }

    void explicitCostWinsIncludingSiteZeroAndNegativeQuirk() {
        CostSettings s{QStringLiteral("1.20"), QStringLiteral("9"),
                       QStringLiteral("3.85"), QStringLiteral("0")};
        QCOMPARE(CostModel::costPerMile(s), 1.20);
        CostSettings zero{QStringLiteral("0"), QStringLiteral("9"),
                          QStringLiteral("3.85"), QStringLiteral("0")};
        QCOMPARE(CostModel::costPerMile(zero), 0.0);
        CostSettings negative{QStringLiteral("-0.25"), QStringLiteral("9"),
                              QStringLiteral("3.85"), QStringLiteral("0")};
        QCOMPARE(CostModel::costPerMile(negative), -0.25);
    }

    void invalidCostFallsBack() {
        CostSettings s{QStringLiteral("not-a-number"), QStringLiteral("0"),
                       QStringLiteral("3.85"), QString()};
        QCOMPARE(CostModel::costPerMile(s), 1.85);
        CostSettings mpgZero{QString(), QStringLiteral("0"),
                             QStringLiteral("3.85"), QString()};
        QCOMPARE(CostModel::costPerMile(mpgZero), 1.85);
        CostSettings invalidFixed{QString(), QStringLiteral("9"),
                                  QStringLiteral("3.85"), QStringLiteral("bad")};
        QVERIFY(std::abs(CostModel::costPerMile(invalidFixed) - (3.85 / 9.0)) < 1e-9);
    }

    void netOnlyWithPositiveRateAndMiles() {
        QVariantMap load;
        load.insert(QStringLiteral("rate"), 1450);
        load.insert(QStringLiteral("miles"), 500);
        load.insert(QStringLiteral("origin"), QStringLiteral("Detroit, MI"));
        load.insert(QStringLiteral("dest"), QStringLiteral("Nashville, TN"));
        CostSettings s;
        const QVariantMap math = CostModel::mathFor(load, nullptr, s);
        QCOMPARE(math.value(QStringLiteral("hasNet")).toBool(), true);
        QCOMPARE(math.value(QStringLiteral("miles")).toInt(), 500);
        QVERIFY(std::abs(math.value(QStringLiteral("net")).toDouble() - (1450.0 - 500.0 * 1.85)) < 1e-9);
        QVERIFY(std::abs(math.value(QStringLiteral("rpm")).toDouble() - (1450.0 / 500.0)) < 1e-9);

        load.insert(QStringLiteral("rate"), 0);
        const QVariantMap noRate = CostModel::mathFor(load, nullptr, s);
        QCOMPARE(noRate.value(QStringLiteral("hasNet")).toBool(), false);
        QCOMPARE(noRate.value(QStringLiteral("hasRate")).toBool(), false);
    }

    void costUsesGeoMilesFallbackAndFailsClosed() {
        const auto geo = Geo::loadBundled();
        QVERIFY(geo.has_value());
        QVariantMap load;
        load.insert(QStringLiteral("rate"), 1450);
        load.insert(QStringLiteral("miles"), 0);
        load.insert(QStringLiteral("origin"), QStringLiteral("Detroit, MI"));
        load.insert(QStringLiteral("dest"), QStringLiteral("Nashville, TN"));
        const QVariantMap math = CostModel::mathFor(load, &*geo, CostSettings());
        QVERIFY(math.value(QStringLiteral("hasMiles")).toBool());
        QVERIFY(math.value(QStringLiteral("miles")).toInt() > 0);
        QVERIFY(math.value(QStringLiteral("hasNet")).toBool());
        QVERIFY(std::isfinite(math.value(QStringLiteral("net")).toDouble()));
        QVERIFY(std::isfinite(math.value(QStringLiteral("rpm")).toDouble()));
        QVERIFY(math.value(QStringLiteral("rpm")).toDouble() > 0.0);

        QVariantMap unknown = load;
        unknown.insert(QStringLiteral("origin"), QStringLiteral("Nowhere, ZZ"));
        unknown.insert(QStringLiteral("dest"), QStringLiteral("Elsewhere, ZZ"));
        const QVariantMap failed = CostModel::mathFor(unknown, &*geo, CostSettings());
        QVERIFY(!failed.value(QStringLiteral("hasNet")).toBool());
        QVERIFY(failed.value(QStringLiteral("net")).isNull());
    }

    void contactIntentRejectsMalformedAndNonSchemes() {
        QCOMPARE(ContactIntent::telUri(QStringLiteral("(313) 555-1212")),
                 QStringLiteral("tel:3135551212"));
        QCOMPARE(ContactIntent::telUri(QStringLiteral("313-555-1212 x9")), QString());
        QCOMPARE(ContactIntent::telUri(QStringLiteral("123")), QString());
        QCOMPARE(ContactIntent::telUri(QStringLiteral("javascript:alert(1)")), QString());
        QCOMPARE(ContactIntent::mailtoUri(QStringLiteral("broker@example.com")),
                 QStringLiteral("mailto:broker@example.com"));
        QCOMPARE(ContactIntent::mailtoUri(QStringLiteral("broker@example")), QString());
        QCOMPARE(ContactIntent::mailtoUri(QStringLiteral("a@b.com?subject=x")), QString());
        QCOMPARE(ContactIntent::mailtoUri(QStringLiteral("a@b.com\nBcc:x")), QString());
    }

    void customBackhaulSeedExactRadiusAndSourceExclusion() {
        const auto geo = Geo::loadBundled();
        QVERIFY(geo.has_value());
        QList<QVariantMap> loads;
        auto add = [&](int id, const QString &origin, const QString &dest, const QString &equip,
                       int rate) {
            QVariantMap load;
            load.insert(QStringLiteral("id"), id);
            load.insert(QStringLiteral("origin"), origin);
            load.insert(QStringLiteral("dest"), dest);
            load.insert(QStringLiteral("equip"), equip);
            load.insert(QStringLiteral("rate"), rate);
            loads.append(load);
        };
        add(1, QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"), QStringLiteral("Box Truck"), 900);
        add(2, QStringLiteral("Louisville, KY"), QStringLiteral("Detroit, MI"), QStringLiteral("Box Truck"), 700);
        add(3, QStringLiteral("Miami, FL"), QStringLiteral("Detroit, MI"), QStringLiteral("Power Only"), 1200);
        add(4, QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"), QStringLiteral("Box Truck"), 500);

        const auto matches = Backhaul::findCustom(
            QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"), 50,
            QStringLiteral("Box Truck"), 4, loads, &*geo);
        QCOMPARE(matches.size(), 1);
        QCOMPARE(matches.first().load.value(QStringLiteral("id")).toInt(), 1);
        QVERIFY(matches.first().hasDistance);
        QVERIFY(matches.first().headsBack);
    }

    void customBackhaulAllWildcardAndRadiusBoundary() {
        const auto geo = Geo::loadBundled();
        QVERIFY(geo.has_value());
        QList<QVariantMap> loads;
        auto add = [&](int id, const QString &origin, const QString &dest,
                       const QString &equip) {
            QVariantMap load;
            load.insert(QStringLiteral("id"), id);
            load.insert(QStringLiteral("origin"), origin);
            load.insert(QStringLiteral("dest"), dest);
            load.insert(QStringLiteral("equip"), equip);
            load.insert(QStringLiteral("rate"), 1000);
            loads.append(load);
        };
        add(1, QStringLiteral("Nashville, TN"), QStringLiteral("Nashville, TN"), QStringLiteral("Box Truck"));
        add(2, QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"), QStringLiteral("Power Only"));
        const auto all = Backhaul::findCustom(
            QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"), 50,
            QStringLiteral("  all  "), 0, loads, &*geo);
        QCOMPARE(all.size(), 2);
        QCOMPARE(all.at(0).load.value(QStringLiteral("id")).toInt(), 2);
        QVERIFY(all.at(0).headsBack);
        QCOMPARE(all.at(1).load.value(QStringLiteral("id")).toInt(), 1);
        QVERIFY(!all.at(1).headsBack); // Nashville -> Nashville does not head back

        const auto zeroRadius = Backhaul::findCustom(
            QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"), 0,
            QString(), 0, loads, &*geo);
        QCOMPARE(zeroRadius.size(), 0);
    }

    void customBackhaulStateOnlyUsesSameStateFallback() {
        const auto geo = Geo::loadBundled();
        QVERIFY(geo.has_value());
        QList<QVariantMap> loads;
        QVariantMap tn;
        tn.insert(QStringLiteral("id"), 1);
        tn.insert(QStringLiteral("origin"), QStringLiteral("Nashville, TN"));
        tn.insert(QStringLiteral("dest"), QStringLiteral("Detroit, MI"));
        QVariantMap ga;
        ga.insert(QStringLiteral("id"), 2);
        ga.insert(QStringLiteral("origin"), QStringLiteral("Atlanta, GA"));
        ga.insert(QStringLiteral("dest"), QStringLiteral("Detroit, MI"));
        loads << tn << ga;
        const auto matches = Backhaul::findCustom(
            QStringLiteral("TN"), QStringLiteral("Detroit, MI"), 100,
            QString(), 0, loads, &*geo);
        QCOMPARE(matches.size(), 1);
        QCOMPARE(matches.first().load.value(QStringLiteral("id")).toInt(), 1);
        QVERIFY(matches.first().fallback);
        QVERIFY(!matches.first().hasDistance);
    }

    void customBackhaulFallbackAndDeterministicSort() {
        const auto geo = Geo::loadBundled();
        QVERIFY(geo.has_value());
        QList<QVariantMap> loads;
        auto add = [&](int id, const QString &origin, const QString &dest, int rate) {
            QVariantMap load;
            load.insert(QStringLiteral("id"), id);
            load.insert(QStringLiteral("origin"), origin);
            load.insert(QStringLiteral("dest"), dest);
            load.insert(QStringLiteral("equip"), QStringLiteral("Box Truck"));
            load.insert(QStringLiteral("rate"), rate);
            loads.append(load);
        };
        add(1, QStringLiteral("Nowhere, TN"), QStringLiteral("Detroit, MI"), 1000);
        add(2, QStringLiteral("Nashville, TN"), QStringLiteral("Atlanta, GA"), 800);
        add(3, QStringLiteral("Nashville, TN"), QStringLiteral("Detroit, MI"), 900);
        const auto matches = Backhaul::findCustom(
            QStringLiteral("Nashville, TN"), QStringLiteral("Nowhere, MI"), 250,
            QString(), 0, loads, &*geo);
        QCOMPARE(matches.size(), 3);
        QVERIFY(matches.at(0).exactCity);
        QVERIFY(matches.at(1).exactCity);
        QVERIFY(matches.at(2).fallback);
        QCOMPARE(matches.at(2).load.value(QStringLiteral("id")).toInt(), 1);
    }
};

QTEST_MAIN(TestLx1)
#include "test_lx1.moc"
