#include "backend.h"
#include "theme.h"
#include "api_client.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQuickStyle>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTimer>
#include <QQmlError>
#include <cstdio>
#include <QUrl>

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Trackwell"));
#ifdef Q_OS_WIN
    QCoreApplication::setApplicationName(QStringLiteral("tlc-loads"));
#else
    QCoreApplication::setApplicationName(QStringLiteral("tlc-loads-linux"));
#endif
    QCoreApplication::setApplicationVersion(QStringLiteral("0.4.0"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("TLC Loads"));
    QGuiApplication::setDesktopFileName(QStringLiteral("tlc-loads"));
    // Keep control metrics identical across Windows/Linux; the native Windows
    // style changes implicit sizing enough to clip the compact filter bar.
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("TLC Loads desktop board"));
    parser.addHelpOption();
    const QCommandLineOption selfCheck(
        QStringLiteral("self-check"),
        QStringLiteral("Load the QML shell, then exit cleanly without network access."));
    parser.addOption(selfCheck);
    parser.process(app);
    const bool selfCheckMode = parser.isSet(selfCheck);

    Backend backend;
    Theme theme;
    ApiClient api;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("api"), &api);
    QObject::connect(&engine, &QQmlApplicationEngine::warnings,
                     [](const QList<QQmlError> &warnings) {
        for (const QQmlError &warning : warnings) {
            std::fprintf(stderr, "QML_WARNING %s\n", qPrintable(warning.toString()));
        }
    });
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 2;
    }

    if (selfCheckMode) {
        QTimer::singleShot(250, &app, &QCoreApplication::quit);
    } else {
        backend.refresh();
        api.loadConfig();
    }
    return app.exec();
}
