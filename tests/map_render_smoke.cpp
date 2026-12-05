#include "backend.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QGuiApplication>
#include <QImage>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickView>
#include <QTimer>
#include <QSet>
#include <QUrl>

#include <cstdio>

namespace {

int colorCount(const QImage &image) {
    QSet<QRgb> colors;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) colors.insert(image.pixel(x, y));
    }
    return colors.size();
}

bool hasColorNear(const QImage &image, const QColor &wanted, int tolerance = 12) {
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor pixel = image.pixelColor(x, y);
            if (qAbs(pixel.red() - wanted.red()) <= tolerance
                && qAbs(pixel.green() - wanted.green()) <= tolerance
                && qAbs(pixel.blue() - wanted.blue()) <= tolerance) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    const QString outputDir = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                       : QDir::tempPath() + QStringLiteral("/tlc-map-smoke");
    QDir().mkpath(outputDir);

    Backend backend;
    QQuickView view;
    view.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.resize(1200, 600);
    view.setSource(QUrl::fromLocalFile(
        QStringLiteral(TLC_SOURCE_DIR "/tests/map_render_smoke.qml")));
    if (view.status() != QQuickView::Ready) {
        std::fprintf(stderr, "MAP_RENDER_LOAD_FAILED status=%d\n", static_cast<int>(view.status()));
        return 2;
    }
    view.show();
    for (const auto &error : view.errors()) {
        std::fprintf(stderr, "MAP_RENDER_QML_ERROR: %s\n", error.toString().toLocal8Bit().constData());
    }
    QEventLoop settle;
    QTimer::singleShot(500, &settle, &QEventLoop::quit);
    settle.exec();
    const QImage frame = view.grabWindow();
    if (frame.isNull()) {
        std::fprintf(stderr, "MAP_RENDER_GRAB_FAILED\n");
        return 3;
    }

    const QImage map = frame.copy(0, 0, 600, 600);
    const QImage route = frame.copy(600, 0, 600, 600);
    const QString mapPath = outputDir + QStringLiteral("/board-map.png");
    const QString routePath = outputDir + QStringLiteral("/route-map.png");
    if (!map.save(mapPath) || !route.save(routePath)) {
        std::fprintf(stderr, "MAP_RENDER_SAVE_FAILED\n");
        return 4;
    }

    const int mapColors = colorCount(map);
    const int routeColors = colorCount(route);
    const bool mapShapes = hasColorNear(map, QColor(0x55, 0x7F, 0x8C))
        && (hasColorNear(map, QColor(0x4C, 0xCB, 0x86))
            || hasColorNear(map, QColor(0x3E, 0x8F, 0xAE)));
    const bool routeShapes = hasColorNear(route, QColor(0x3E, 0xE0, 0x8A))
        && hasColorNear(route, QColor(0x55, 0x7F, 0x8C));

    QQuickItem *root = view.rootObject();
    if (!root || !root->setProperty("boardZoom", 1.5)) {
        std::fprintf(stderr, "MAP_RENDER_ZOOM_PROPERTY_FAILED\n");
        return 6;
    }
    QEventLoop zoomSettle;
    QTimer::singleShot(500, &zoomSettle, &QEventLoop::quit);
    zoomSettle.exec();
    const QImage zoomFrame = view.grabWindow();
    if (zoomFrame.isNull()) {
        std::fprintf(stderr, "MAP_RENDER_ZOOM_GRAB_FAILED\n");
        return 7;
    }
    const QImage zoomMap = zoomFrame.copy(0, 0, 600, 600);
    const QString zoomPath = outputDir + QStringLiteral("/board-map-zoom.png");
    if (!zoomMap.save(zoomPath)) {
        std::fprintf(stderr, "MAP_RENDER_ZOOM_SAVE_FAILED\n");
        return 8;
    }
    const int zoomColors = colorCount(zoomMap);
    const bool zoomShapes = hasColorNear(zoomMap, QColor(0x55, 0x7F, 0x8C))
        && (hasColorNear(zoomMap, QColor(0x4C, 0xCB, 0x86))
            || hasColorNear(zoomMap, QColor(0x3E, 0x8F, 0xAE)));
    std::printf("MAP_RENDER map_colors=%d route_colors=%d map_shapes=%d route_shapes=%d zoom_colors=%d zoom_shapes=%d\n",
                mapColors, routeColors, mapShapes ? 1 : 0, routeShapes ? 1 : 0,
                zoomColors, zoomShapes ? 1 : 0);
    std::printf("MAP_RENDER files=%s,%s,%s\n",
                mapPath.toLocal8Bit().constData(), routePath.toLocal8Bit().constData(),
                zoomPath.toLocal8Bit().constData());
    return mapColors >= 50 && routeColors >= 50 && mapShapes && routeShapes
        && zoomColors >= 50 && zoomShapes ? 0 : 5;
}
