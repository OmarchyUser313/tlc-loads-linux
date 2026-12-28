// Non-default read-only live probe. It uses the compiled Backend/QNetworkAccessManager
// path against the public GET endpoints; it never dispatches, signs, or writes remotely.
#include "backend.h"

#include <QCoreApplication>
#include <QTextStream>
#include <QTimer>
#include <QTemporaryDir>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!temp.isValid()) {
        QTextStream(stderr) << "PROBE_ERROR temp-dir\n";
        return 2;
    }
    qputenv("XDG_CACHE_HOME", temp.path().toUtf8());
    qputenv("XDG_STATE_HOME", temp.path().toUtf8());
    qputenv("TLC_CACHE_DIR", temp.path().toUtf8());
    qputenv("TLC_STATE_DIR", temp.path().toUtf8());

    Backend backend;
    QTextStream out(stdout);
    bool postsOk = false;
    bool configOk = false;
    bool ratesStarted = false;
    bool ratesDone = false;
    bool finished = false;

    auto finishIfReady = [&]() {
        if (finished || !postsOk || !configOk || !ratesDone) return;
        finished = true;
        out << "PROBE posts=ok loads=" << backend.allCount()
            << " visible=" << backend.visible().size() << "\n";
        out << "PROBE config=ok factoring=" << backend.factoringUrl()
            << " express=" << (backend.expressPayoutEnabled() ? "true" : "false") << "\n";
        const QVariantMap rr = backend.ratesResult();
        out << "PROBE rates=ok error=" << backend.ratesError()
            << " equipment=" << rr.value(QStringLiteral("equipment")).toString()
            << " scope=" << rr.value(QStringLiteral("scope")).toString()
            << " n=" << rr.value(QStringLiteral("n")).toInt()
            << " sufficient=" << (rr.value(QStringLiteral("sufficient")).toBool() ? "true" : "false")
            << " min=" << rr.value(QStringLiteral("min")).toString()
            << " median=" << rr.value(QStringLiteral("median")).toString()
            << " max=" << rr.value(QStringLiteral("max")).toString()
            << " lane=" << rr.value(QStringLiteral("origin")).toString()
            << " -> " << rr.value(QStringLiteral("dest")).toString() << "\n";
        app.quit();
    };

    auto maybeStartRates = [&]() {
        if (ratesStarted || backend.visible().isEmpty()) return;
        const QVariantList loads = backend.visible();
        QVariantMap chosen = loads.first().toMap();
        for (const QVariant &v : loads) {
            const QVariantMap m = v.toMap();
            const QString e = m.value(QStringLiteral("equip")).toString();
            if (e != QLatin1String("Box Truck") && e != QLatin1String("Power Only")
                && e != QLatin1String("All")) {
                chosen = m;
                break;
            }
        }
        ratesStarted = true;
        out << "PROBE rates_start load=" << chosen.value(QStringLiteral("id")).toInt()
            << " equip=" << chosen.value(QStringLiteral("equip")).toString()
            << " lane=" << chosen.value(QStringLiteral("origin")).toString()
            << " -> " << chosen.value(QStringLiteral("dest")).toString() << "\n";
        out.flush();
        backend.requestRates(chosen.value(QStringLiteral("id")).toInt());
    };
    QObject::connect(&backend, &Backend::visibleChanged, &app, [&]() {
        if (postsOk) maybeStartRates();
    });
    QObject::connect(&backend, &Backend::statusChanged, &app, [&]() {
        if (backend.statusText().startsWith(QStringLiteral("Live board"))) {
            postsOk = true;
            maybeStartRates();
            finishIfReady();
        }
    });
    auto maybeFinishRates = [&]() {
        if (ratesStarted && !backend.ratesLoading()
            && (!backend.ratesResult().isEmpty() || !backend.ratesError().isEmpty())) {
            ratesDone = true;
            finishIfReady();
        }
    };
    QObject::connect(&backend, &Backend::ratesLoadingChanged, &app, maybeFinishRates);
    QObject::connect(&backend, &Backend::ratesResultChanged, &app, maybeFinishRates);
    QObject::connect(&backend, &Backend::ratesErrorChanged, &app, maybeFinishRates);
    QObject::connect(&backend, &Backend::configLoadedChanged, &app, [&]() {
        if (backend.configLoaded()) {
            configOk = true;
            finishIfReady();
        }
    });
    QTimer::singleShot(25000, &app, [&]() {
        if (finished) return;
        finished = true;
        out << "PROBE timeout postsOk=" << (postsOk ? "true" : "false")
            << " configOk=" << (configOk ? "true" : "false")
            << " ratesStarted=" << (ratesStarted ? "true" : "false")
            << " ratesDone=" << (ratesDone ? "true" : "false")
            << " ratesError=" << backend.ratesError()
            << " status=" << backend.statusText() << "\n";
        app.exit(3);
    });

    out << "PROBE start GET https://tlcloads.com/api/posts and /api/config\n";
    out.flush();
    backend.refresh();
    const int rc = app.exec();
    out.flush();
    return rc;
}
