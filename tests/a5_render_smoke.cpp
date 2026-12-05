#include "backend.h"
#include "theme.h"

#include <QColor>
#include <QDir>
#include <QEventLoop>
#include <QGuiApplication>
#include <QImage>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickView>
#include <QSet>
#include <QTimer>
#include <QUrl>

#include <cstdio>

namespace {
int colorCount(const QImage &image) {
    QSet<QRgb> colors;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) colors.insert(image.pixel(x, y));
    return colors.size();
}
void settle(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}
} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    const QString outputDir = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                       : QDir::tempPath() + QStringLiteral("/tlc-a5");
    QDir().mkpath(outputDir);

    Backend backend;
    Theme theme;
    QQuickView view;
    view.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    view.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.resize(1280, 800);
    view.setSource(QUrl::fromLocalFile(
        QStringLiteral(TLC_SOURCE_DIR "/tests/a5_render_smoke.qml")));
    if (view.status() != QQuickView::Ready || !view.rootObject()) {
        std::fprintf(stderr, "A5_RENDER_LOAD_FAILED status=%d\n", static_cast<int>(view.status()));
        for (const auto &error : view.errors()) {
            std::fprintf(stderr, "%s\n", error.toString().toLocal8Bit().constData());
        }
        return 2;
    }
    view.show();
    settle(400);

    struct Shot { const char *name; const char *mode; bool selected; double zoom; const char *region; };
    const Shot shots[] = {
        {"table", "table", false, 1.0, "US"},
        {"cards", "cards", false, 1.0, "US"},
        {"map-us", "map", false, 1.0, "US"},
        {"map-midwest", "map", false, 1.0, "Midwest"},
        {"map-zoom-selected", "map", true, 3.0, "US"},
        {"detail-a6-a9", "detail", false, 1.0, "US"},
        {"detail-backhauls", "detail", false, 1.0, "US"}
    };
    for (const Shot &shot : shots) {
        QQuickItem *root = view.rootObject();
        root->setProperty("mode", shot.mode);
        root->setProperty("selected", shot.selected);
        root->setProperty("boardZoom", shot.zoom);
        root->setProperty("region", shot.region);
        root->setProperty("detailBackhauls",
                          QString::fromLatin1(shot.name) == QStringLiteral("detail-backhauls"));
        if (QObject *detail = root->findChild<QObject *>(QStringLiteral("detailPane"))) {
            detail->setProperty("showBackhauls",
                                QString::fromLatin1(shot.name) == QStringLiteral("detail-backhauls"));
            detail->setProperty("bhOrigin", QStringLiteral("Nashville, TN"));
            detail->setProperty("bhReturn", QStringLiteral("Detroit, MI"));
            QVariantMap math;
            math.insert(QStringLiteral("costPerMile"), 1.85);
            math.insert(QStringLiteral("miles"), 540);
            math.insert(QStringLiteral("hasMiles"), true);
            math.insert(QStringLiteral("hasRate"), true);
            math.insert(QStringLiteral("hasNet"), true);
            math.insert(QStringLiteral("net"), 2400.0 - 540.0 * 1.85);
            math.insert(QStringLiteral("rpm"), 2400.0 / 540.0);
            detail->setProperty("truckMath", math);
        }
        view.resize(1280, QString::fromLatin1(shot.mode) == QStringLiteral("detail") ? 1700 : 800);
        settle(300);
        const QImage frame = view.grabWindow();
        if (frame.isNull()) {
            std::fprintf(stderr, "A5_RENDER_GRAB_FAILED %s\n", shot.name);
            return 3;
        }
        const int colors = colorCount(frame);
        if (colors < 30) {
            std::fprintf(stderr, "A5_RENDER_BLANK %s colors=%d\n", shot.name, colors);
            return 4;
        }
        const QString path = outputDir + QStringLiteral("/") + QString::fromLatin1(shot.name) + QStringLiteral(".png");
        if (!frame.save(path)) {
            std::fprintf(stderr, "A5_RENDER_SAVE_FAILED %s\n", shot.name);
            return 5;
        }
        std::printf("A5_RENDER %s colors=%d path=%s\n", shot.name, colors,
                    path.toLocal8Bit().constData());
    }
    return 0;
}
