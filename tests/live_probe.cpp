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
    bool finished = false;

    auto finishIfReady = [&]() {
        if (finished || !postsOk || !configOk) return;
        finished = true;
        out << "PROBE posts=ok loads=" << backend.allCount()
            << " visible=" << backend.visible().size() << "\n";
        out << "PROBE config=ok factoring=" << backend.factoringUrl()
            << " express=" << (backend.expressPayoutEnabled() ? "true" : "false") << "\n";
        app.quit();
    };

    QObject::connect(&backend, &Backend::statusChanged, &app, [&]() {
        if (backend.statusText().startsWith(QStringLiteral("Live board"))) {
            postsOk = true;
            finishIfReady();
        }
    });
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
