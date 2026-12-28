#include "api_client.h"
#include "backend.h"
#include "theme.h"

#include <QCryptographicHash>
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
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <cstdio>

namespace {
void settle(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

struct ShotStats { int width = 0; int height = 0; int colors = 0; double nonBlack = 0.0; };
ShotStats inspect(const QImage &image)
{
    ShotStats stats;
    stats.width = image.width();
    stats.height = image.height();
    QSet<QRgb> colors;
    qint64 nonBlack = 0, total = 0;
    for (int y = 0; y < image.height(); y += 2) {
        for (int x = 0; x < image.width(); x += 2) {
            const QRgb pixel = image.pixel(x, y);
            colors.insert(pixel);
            if (qRed(pixel) > 12 || qGreen(pixel) > 16 || qBlue(pixel) > 20) ++nonBlack;
            ++total;
        }
    }
    stats.colors = colors.size();
    stats.nonBlack = total > 0 ? static_cast<double>(nonBlack) / static_cast<double>(total) : 0.0;
    return stats;
}

QJsonObject makeLoad(int id, const QString &origin, const QString &dest, const QString &equip,
                     int rate, int miles, const QString &company)
{
    QJsonObject load;
    load.insert(QStringLiteral("id"), id);
    load.insert(QStringLiteral("origin"), origin);
    load.insert(QStringLiteral("dest"), dest);
    load.insert(QStringLiteral("miles"), miles);
    load.insert(QStringLiteral("equip"), equip);
    load.insert(QStringLiteral("weight"), QStringLiteral("42000"));
    load.insert(QStringLiteral("rate"), rate);
    load.insert(QStringLiteral("rateNote"), QString());
    load.insert(QStringLiteral("pickup"), QStringLiteral("Sun Dec 27"));
    load.insert(QStringLiteral("company"), company);
    load.insert(QStringLiteral("truckLength"), QStringLiteral("53 ft"));
    load.insert(QStringLiteral("commodity"), QStringLiteral("General freight"));
    load.insert(QStringLiteral("terms"), QStringLiteral("quick pay"));
    load.insert(QStringLiteral("net30"), true);
    load.insert(QStringLiteral("boosted"), false);
    load.insert(QStringLiteral("status"), QStringLiteral("open"));
    load.insert(QStringLiteral("isNew"), true);
    load.insert(QStringLiteral("postedMinutesAgo"), id);
    load.insert(QStringLiteral("created_at"), QStringLiteral("2026-12-27T07:00:00Z"));
    return load;
}

QJsonArray buildFixture()
{
    QJsonArray posts;
    posts.append(makeLoad(1001, QStringLiteral("Chicago, IL"), QStringLiteral("Minneapolis, MN"), QStringLiteral("Dry Van"), 3200, 410, QStringLiteral("Northstar Freight")));
    posts.append(makeLoad(1002, QStringLiteral("Minneapolis, MN"), QStringLiteral("Milwaukee, WI"), QStringLiteral("Dry Van"), 2800, 340, QStringLiteral("Great Lakes Carriers")));
    posts.append(makeLoad(1003, QStringLiteral("Minneapolis, MN"), QStringLiteral("Chicago, IL"), QStringLiteral("Reefer"), 2600, 410, QStringLiteral("Northstar Freight")));
    posts.append(makeLoad(1004, QStringLiteral("St. Paul, MN"), QStringLiteral("Chicago, IL"), QStringLiteral("Dry Van"), 2400, 410, QStringLiteral("Midwest Line")));
    posts.append(makeLoad(1005, QStringLiteral("Detroit, MI"), QStringLiteral("Nashville, TN"), QStringLiteral("Dry Van"), 2200, 540, QStringLiteral("Northline")));
    posts.append(makeLoad(1006, QStringLiteral("Milwaukee, WI"), QStringLiteral("Detroit, MI"), QStringLiteral("Box Truck"), 1500, 380, QStringLiteral("Great Lakes Carriers")));
    posts.append(makeLoad(1007, QStringLiteral("Minneapolis, MN"), QStringLiteral("Des Moines, IA"), QStringLiteral("Flatbed"), 1900, 240, QStringLiteral("Prairie Flatbed")));
    posts.append(makeLoad(1008, QStringLiteral("Madison, WI"), QStringLiteral("Minneapolis, MN"), QStringLiteral("Step Deck"), 1700, 280, QStringLiteral("Badger Heavy")));
    posts.append(makeLoad(1009, QStringLiteral("Chicago, IL"), QStringLiteral("Detroit, MI"), QStringLiteral("Power Only"), 1400, 280, QStringLiteral("Northstar Freight")));
    posts.append(makeLoad(1010, QStringLiteral("Minneapolis, MN"), QStringLiteral("Denver, CO"), QStringLiteral("Reefer"), 3400, 930, QStringLiteral("Northstar Freight")));
    return posts;
}

class MockPostServer : public QObject {
public:
    QTcpServer server;
    int requests = 0;
    MockPostServer()
    {
        if (!server.listen(QHostAddress::LocalHost, 0)) qFatal("mock listen failed");
        connect(&server, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket *socket = server.nextPendingConnection()) {
                socket->setParent(this);
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                    if (socket->property("done").toBool()) return;
                    QByteArray data = socket->property("buf").toByteArray();
                    data += socket->readAll();
                    socket->setProperty("buf", data);
                    const int headerEnd = data.indexOf("\r\n\r\n");
                    if (headerEnd < 0) return;
                    int contentLength = 0;
                    for (const QByteArray &line : data.left(headerEnd).split('\n')) {
                        if (line.trimmed().toLower().startsWith("content-length:"))
                            contentLength = line.mid(15).trimmed().toInt();
                    }
                    if (data.size() < headerEnd + 4 + contentLength) return;
                    socket->setProperty("done", true);
                    ++requests;
                    const QByteArray body = QByteArrayLiteral("{\"ok\":true,\"id\":1042,\"post\":{\"id\":1042},\"manageToken\":\"demo-manage-token\",\"manageUrl\":\"/#manage=1042:demo-manage-token\"}");
                    QByteArray out = "HTTP/1.1 201 Created\r\nContent-Type: application/json\r\nContent-Length: "
                        + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
                    socket->write(out);
                    socket->flush();
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
    QString origin() const { return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()); }
};
} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Trackwell"));
    QCoreApplication::setApplicationName(QStringLiteral("tlc-loads-write-screenshots"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.4.1"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    const QString outputDir = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                       : QDir::tempPath() + QStringLiteral("/builder326-shots");
    if (!QDir().mkpath(outputDir)) return 2;

    QTemporaryDir fixtureDir(QDir::tempPath() + QStringLiteral("/builder326-fixture-XXXXXX"));
    if (!fixtureDir.isValid()) return 3;
    const QString cacheRoot = fixtureDir.path();
    const QString cacheDir = cacheRoot + QStringLiteral("/tlc-loads-linux");
    if (!QDir().mkpath(cacheDir)) return 4;
    QFile::setPermissions(cacheRoot, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QFile::setPermissions(cacheDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QJsonObject cacheRootObject;
    cacheRootObject.insert(QStringLiteral("savedAt"), QDateTime::currentMSecsSinceEpoch());
    cacheRootObject.insert(QStringLiteral("posts"), buildFixture());
    QFile cacheFile(cacheDir + QStringLiteral("/posts.json"));
    if (!cacheFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) return 5;
    cacheFile.write(QJsonDocument(cacheRootObject).toJson(QJsonDocument::Compact));
    cacheFile.close();
    qputenv("TLC_CACHE_DIR", cacheRoot.toUtf8());
    qputenv("XDG_CACHE_HOME", cacheRoot.toUtf8());
    qputenv("XDG_STATE_HOME", cacheRoot.toUtf8());
    qputenv("TLC_STATE_DIR", cacheRoot.toUtf8());
    qputenv("XDG_CONFIG_HOME", cacheRoot.toUtf8());
    qunsetenv("TLC_THEME");

    // Keep Backend.refresh() triggered by post success strictly loopback-only.
    {
        QSettings settings;
        settings.setValue(QStringLiteral("server/baseUrl"), QStringLiteral("https://127.0.0.1:1"));
        settings.sync();
    }
    Backend backend;
    Theme theme;
    ApiClient api;
    api.setChallengeTestMode(false, true);
    api.setTestConfig(true, true, QStringLiteral("/app/challenge"));

    MockPostServer mock;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("api"), &api);
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, [](const QList<QQmlError> &warnings) {
        for (const QQmlError &warning : warnings)
            std::fprintf(stderr, "WRITE_SHOT_QML_WARNING %s\n", qPrintable(warning.toString()));
    });
    engine.load(QUrl::fromLocalFile(QStringLiteral(TLC_SOURCE_DIR "/src/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        std::fprintf(stderr, "WRITE_SHOT_QML_LOAD_FAILED\n");
        return 8;
    }
    QObject *rootObj = engine.rootObjects().constFirst();
    QQuickWindow *window = qobject_cast<QQuickWindow *>(rootObj);
    if (!window) return 9;
    rootObj->setProperty("width", 1440);
    rootObj->setProperty("height", 920);
    window->resize(1440, 920);
    settle(700);
    QVariant selected;
    for (const QVariant &item : backend.visible()) {
        const QVariantMap map = item.toMap();
        if (map.value(QStringLiteral("id")).toInt() == 1001) { selected = map; break; }
    }
    std::fprintf(stderr, "WRITE_SHOT_FIXTURE all=%d visible=%d selected=%d\n",
                 backend.allCount(), backend.visible().size(), selected.isValid() ? 1 : 0);

    QObject *postDialog = rootObj->findChild<QObject *>(QStringLiteral("postDialog"));
    QObject *bookDialog = rootObj->findChild<QObject *>(QStringLiteral("bookDialog"));
    if (!postDialog || !bookDialog) {
        std::fprintf(stderr, "WRITE_SHOT_DIALOGS_MISSING post=%d book=%d\n", postDialog ? 1 : 0, bookDialog ? 1 : 0);
        return 10;
    }

    auto capture = [&](const QString &name) -> int {
        settle(550);
        const QImage frame = window->grabWindow();
        if (frame.isNull() || frame.width() != 1440 || frame.height() != 920) {
            std::fprintf(stderr, "WRITE_SHOT_BAD_FRAME %s %dx%d\n", name.toLocal8Bit().constData(), frame.width(), frame.height());
            return 11;
        }
        const ShotStats stats = inspect(frame);
        if (stats.colors < 220 || stats.nonBlack < 0.20) {
            std::fprintf(stderr, "WRITE_SHOT_BLANK %s colors=%d nonblack=%.3f\n", name.toLocal8Bit().constData(), stats.colors, stats.nonBlack);
            return 12;
        }
        const QString path = outputDir + QStringLiteral("/") + name;
        if (!frame.save(path)) return 13;
        QFile saved(path); saved.open(QIODevice::ReadOnly);
        const QByteArray raw = saved.readAll();
        const QByteArray sha = QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex();
        std::printf("WRITE_SCREENSHOT_OK name=%s path=%s w=%d h=%d colors=%d nonblack=%.3f bytes=%lld sha256=%s\n",
                    name.toLocal8Bit().constData(), path.toLocal8Bit().constData(),
                    stats.width, stats.height, stats.colors, stats.nonBlack,
                    static_cast<long long>(raw.size()), sha.constData());
        return 0;
    };

    auto setText = [&](const QString &objectName, const QString &value) {
        QObject *field = rootObj->findChild<QObject *>(objectName);
        if (field) field->setProperty("text", value);
        else std::fprintf(stderr, "WRITE_SHOT_FIELD_MISSING %s\n", objectName.toLocal8Bit().constData());
    };
    auto fillValidPost = [&]() {
        setText(QStringLiteral("postOriginField"), QStringLiteral("Detroit, MI"));
        setText(QStringLiteral("postDestField"), QStringLiteral("Nashville, TN"));
        if (QObject *eq = rootObj->findChild<QObject *>(QStringLiteral("postEquipmentBox"))) eq->setProperty("currentIndex", 6);
        setText(QStringLiteral("postLengthField"), QStringLiteral("53 ft"));
        setText(QStringLiteral("postRateField"), QStringLiteral("2400"));
        setText(QStringLiteral("postWeightField"), QStringLiteral("42000"));
        setText(QStringLiteral("postMilesField"), QStringLiteral("540"));
        setText(QStringLiteral("postPickupField"), QStringLiteral("Tomorrow · 08:00–14:00"));
        setText(QStringLiteral("postCommodityField"), QStringLiteral("General freight"));
        setText(QStringLiteral("postCompanyField"), QStringLiteral("Northstar Freight"));
        setText(QStringLiteral("postPhoneField"), QStringLiteral("(313) 555-0142"));
        setText(QStringLiteral("postEmailField"), QStringLiteral("dispatch@northstar.example"));
        setText(QStringLiteral("postSourceField"), QStringLiteral("LOAD-42"));
        setText(QStringLiteral("postNotesField"), QStringLiteral("Auto parts, pickup 8am–2pm, liftgate at delivery"));
    };

    // 01 — filled post form, human check complete, ready to submit.
    QMetaObject::invokeMethod(postDialog, "openFresh");
    settle(250);
    api.setTestTurnstileToken(QStringLiteral("post_load"), QStringLiteral("demo-human-check-token"));
    fillValidPost();
    if (int rc = capture(QStringLiteral("01-post-load-filled.png"))) return rc;

    // 04 — inline validation error state.
    setText(QStringLiteral("postDestField"), QStringLiteral("Anywhere, USA"));
    setText(QStringLiteral("postRateField"), QStringLiteral("50"));
    setText(QStringLiteral("postPhoneField"), QStringLiteral("123"));
    QMetaObject::invokeMethod(postDialog, "submit");
    settle(250);
    if (int rc = capture(QStringLiteral("04-post-load-error.png"))) return rc;

    // 02 — post success (local loopback mock only; 0 live requests) with manage link.
    api.setServerOverride(mock.origin(), true);
    api.setTestConfig(true, true, QStringLiteral("/app/challenge"));
    QMetaObject::invokeMethod(postDialog, "close");
    settle(150);
    QMetaObject::invokeMethod(postDialog, "openFresh");
    settle(250);
    api.setTestTurnstileToken(QStringLiteral("post_load"), QStringLiteral("demo-human-check-token-2"));
    fillValidPost();
    QMetaObject::invokeMethod(postDialog, "submit");
    for (int i = 0; i < 80 && !api.lastPostSucceeded(); ++i) settle(50);
    if (!api.lastPostSucceeded()) {
        std::fprintf(stderr, "WRITE_SHOT_POST_SUCCESS_MISSING err=%s code=%s requests=%d\n",
                     api.lastError().toLocal8Bit().constData(), api.lastErrorCode().toLocal8Bit().constData(), mock.requests);
        return 14;
    }
    settle(250);
    if (int rc = capture(QStringLiteral("02-post-load-success.png"))) return rc;

    // 03 — request dispatch dialog for selected open load.
    QMetaObject::invokeMethod(postDialog, "close");
    settle(150);
    api.cancelChallenge();
    api.clearErrors();
    if (!selected.isValid()) return 15;
    rootObj->setProperty("selectedLoad", selected);
    QMetaObject::invokeMethod(bookDialog, "openForLoad", Q_ARG(QVariant, selected));
    settle(250);
    setText(QStringLiteral("bookCarrierField"), QStringLiteral("Great Lakes Carriers"));
    setText(QStringLiteral("bookContactField"), QStringLiteral("Dana · (313) 555-0199"));
    setText(QStringLiteral("bookMcField"), QStringLiteral("MC 123456"));
    setText(QStringLiteral("bookEquipField"), QStringLiteral("Dry Van"));
    setText(QStringLiteral("bookNotesField"), QStringLiteral("Available tomorrow morning"));
    if (int rc = capture(QStringLiteral("03-request-dispatch.png"))) return rc;

    return 0;
}
