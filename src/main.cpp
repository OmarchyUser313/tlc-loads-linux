#include "backend.h"
#include "theme.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQuickStyle>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTimer>
#include <QUrl>

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Trackwell"));
#ifdef Q_OS_WIN
    QCoreApplication::setApplicationName(QStringLiteral("tlc-loads"));
#else
    QCoreApplication::setApplicationName(QStringLiteral("tlc-loads-linux"));
#endif
    QCoreApplication::setApplicationVersion(QStringLiteral("0.3.0"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("TLC Loads"));
    QGuiApplication::setDesktopFileName(QStringLiteral("tlc-loads"));
    // Keep control metrics identical across Windows/Linux; the native Windows
    // style changes implicit sizing enough to clip the compact filter bar.
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Read-only TLC Loads desktop board"));
    parser.addHelpOption();
    const QCommandLineOption selfCheck(
        QStringLiteral("self-check"),
        QStringLiteral("Load the QML shell, then exit cleanly without network access."));
    parser.addOption(selfCheck);
    parser.process(app);
    const bool selfCheckMode = parser.isSet(selfCheck);

    Backend backend;
    Theme theme;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 2;
    }

    if (selfCheckMode) {
        QTimer::singleShot(250, &app, &QCoreApplication::quit);
    } else {
        backend.refresh();
    }
    return app.exec();
}
