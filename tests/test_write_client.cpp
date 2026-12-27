#include "api_client.h"
#include "challenge_server.h"
#include "server_settings.h"

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QUrl>

#include <functional>

namespace {

class MockServer : public QObject {
public:
    struct Response { int status = 200; QByteArray body; };
    struct Request { QByteArray method; QByteArray path; QMap<QByteArray, QByteArray> headers; QByteArray body; QByteArray raw; };

    QTcpServer server;
    QList<Response> responses;
    QList<Request> requests;

    MockServer()
    {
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
                    const QByteArray head = data.left(headerEnd);
                    int contentLength = 0;
                    const QList<QByteArray> lines = head.split('\n');
                    for (const QByteArray &rawLine : lines) {
                        const QByteArray line = rawLine.trimmed();
                        if (line.toLower().startsWith("content-length:")) {
                            contentLength = line.mid(15).trimmed().toInt();
                        }
                    }
                    if (data.size() < headerEnd + 4 + contentLength) return;
                    socket->setProperty("done", true);
                    Request req;
                    const QList<QByteArray> first = lines.first().trimmed().split(' ');
                    if (first.size() >= 2) { req.method = first.at(0).toUpper(); req.path = first.at(1); }
                    for (int i = 1; i < lines.size(); ++i) {
                        const QByteArray line = lines.at(i).trimmed();
                        const int colon = line.indexOf(':');
                        if (colon > 0) req.headers.insert(line.left(colon).trimmed().toLower(),
                                                          line.mid(colon + 1).trimmed());
                    }
                    req.body = data.mid(headerEnd + 4, contentLength);
                    req.raw = data;
                    requests.append(req);
                    Response resp;
                    if (!responses.isEmpty()) resp = responses.takeFirst();
                    else { resp.status = 500; resp.body = "{\"ok\":false,\"error\":\"unexpected\"}"; }
                    QByteArray out = "HTTP/1.1 " + QByteArray::number(resp.status) + " X\r\n";
                    out += "Content-Type: application/json\r\n";
                    out += "Content-Length: " + QByteArray::number(resp.body.size()) + "\r\n";
                    out += "Connection: close\r\n\r\n";
                    out += resp.body;
                    socket->write(out);
                    socket->flush();
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        if (!server.listen(QHostAddress::LocalHost, 0)) qFatal("mock server listen failed");
    }

    QString origin() const { return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()); }
    void queue(int status, const QByteArray &body) { responses.append(Response{status, body}); }
    int requestCount() const { return requests.size(); }
    Request lastRequest() const { return requests.isEmpty() ? Request() : requests.last(); }
};

QByteArray exchange(quint16 port, const QByteArray &request)
{
    QTcpSocket socket;
    socket.connectToHost(QStringLiteral("127.0.0.1"), port);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 3000 && socket.state() != QAbstractSocket::ConnectedState) {
        QCoreApplication::processEvents();
        QTest::qWait(2);
    }
    if (socket.state() != QAbstractSocket::ConnectedState) return {};
    socket.write(request);
    socket.flush();
    QByteArray out;
    timer.restart();
    while (timer.elapsed() < 3000) {
        QCoreApplication::processEvents();
        if (socket.bytesAvailable() > 0) out += socket.readAll();
        if (socket.state() == QAbstractSocket::UnconnectedState) break;
        QTest::qWait(3);
    }
    if (socket.bytesAvailable() > 0) out += socket.readAll();
    return out;
}

QByteArray postRequest(const QByteArray &path, const QByteArray &origin, const QByteArray &json,
                       bool withOrigin = true)
{
    QByteArray req = "POST " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\n";
    if (withOrigin) req += "Origin: " + origin + "\r\n";
    req += "Content-Type: application/json\r\nContent-Length: " + QByteArray::number(json.size()) + "\r\n\r\n" + json;
    return req;
}

QByteArray optionsRequest(const QByteArray &path, const QByteArray &origin)
{
    return "OPTIONS " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nOrigin: " + origin
        + "\r\nAccess-Control-Request-Method: POST\r\nAccess-Control-Request-Headers: content-type\r\n"
          "Access-Control-Request-Private-Network: true\r\n\r\n";
}

QVariantMap validPostFields()
{
    return {
        {QStringLiteral("origin"), QStringLiteral("Detroit, MI")},
        {QStringLiteral("dest"), QStringLiteral("Nashville, TN")},
        {QStringLiteral("equipment"), QStringLiteral("Dry Van")},
        {QStringLiteral("truck_length"), QStringLiteral("53 ft")},
        {QStringLiteral("rate"), QStringLiteral("2400")},
        {QStringLiteral("weight"), QStringLiteral("42000")},
        {QStringLiteral("miles"), QStringLiteral("540")},
        {QStringLiteral("pickup_window"), QStringLiteral("Tomorrow · 08:00–14:00")},
        {QStringLiteral("commodity"), QStringLiteral("General freight")},
        {QStringLiteral("company"), QStringLiteral("Northstar Freight")},
        {QStringLiteral("broker_phone"), QStringLiteral("(313) 555-0142")},
        {QStringLiteral("broker_email"), QStringLiteral("dispatch@northstar.example")},
        {QStringLiteral("source_ref"), QStringLiteral("LOAD-42")},
        {QStringLiteral("notes"), QStringLiteral("Dock 4, liftgate")},
        {QStringLiteral("terms"), QStringLiteral("btc")},
        {QStringLiteral("turnstileToken"), QStringLiteral("test-token")}
    };
}

QVariantMap validDispatchFields()
{
    return {
        {QStringLiteral("load_id"), 1001},
        {QStringLiteral("carrier_name"), QStringLiteral("Great Lakes Carriers")},
        {QStringLiteral("contact"), QStringLiteral("Dana · (313) 555-0199")},
        {QStringLiteral("mc_dot"), QStringLiteral("MC 123456")},
        {QStringLiteral("equipment"), QStringLiteral("Dry Van")},
        {QStringLiteral("notes"), QStringLiteral("Available tomorrow morning")},
        {QStringLiteral("turnstileToken"), QStringLiteral("dispatch-token")}
    };
}

} // namespace

class WriteClientTests : public QObject {
    Q_OBJECT

private slots:
    void payloadPostParity()
    {
        QVariantMap fields = validPostFields();
        const ApiClient::Validation v = ApiClient::validatePost(fields);
        QVERIFY2(v.ok, qPrintable(v.errors.join(",")));
        QCOMPARE(v.payload.value(QStringLiteral("origin")).toString(), QStringLiteral("Detroit, MI"));
        QCOMPARE(v.payload.value(QStringLiteral("dest")).toString(), QStringLiteral("Nashville, TN"));
        QCOMPARE(v.payload.value(QStringLiteral("rate")).toInt(), 2400);
        QCOMPARE(v.payload.value(QStringLiteral("miles")).toInt(), 540);
        QCOMPARE(v.payload.value(QStringLiteral("terms")).toString(), QStringLiteral("net30"));
        QCOMPARE(v.payload.value(QStringLiteral("company")).toString(), QStringLiteral("Northstar Freight"));
        QCOMPARE(v.payload.value(QStringLiteral("broker_phone")).toString(), QStringLiteral("(313) 555-0142"));
        QCOMPARE(v.payload.value(QStringLiteral("broker_email")).toString(), QStringLiteral("dispatch@northstar.example"));
        QCOMPARE(v.payload.value(QStringLiteral("turnstileToken")).toString(), QStringLiteral("test-token"));
        const QStringList expectedKeys = {
            QStringLiteral("origin"), QStringLiteral("dest"), QStringLiteral("equipment"),
            QStringLiteral("truck_length"), QStringLiteral("rate"), QStringLiteral("weight"),
            QStringLiteral("miles"), QStringLiteral("pickup_window"), QStringLiteral("commodity"),
            QStringLiteral("company"), QStringLiteral("broker_phone"), QStringLiteral("broker_email"),
            QStringLiteral("source_ref"), QStringLiteral("notes"), QStringLiteral("terms"),
            QStringLiteral("turnstileToken")
        };
        QStringList keys = v.payload.keys(); keys.sort(); QStringList expectedSorted = expectedKeys; expectedSorted.sort();
        QCOMPARE(keys, expectedSorted);
        // terms is always net30, never btc, even if caller supplies btc.
        QCOMPARE(v.payload.value(QStringLiteral("terms")).toString(), QStringLiteral("net30"));
        QVariantMap noMiles = fields; noMiles.remove(QStringLiteral("miles"));
        const ApiClient::Validation v2 = ApiClient::validatePost(noMiles);
        QVERIFY(v2.ok);
        QVERIFY(v2.payload.contains(QStringLiteral("miles")));
        QVERIFY(v2.payload.value(QStringLiteral("miles")).isNull());
    }

    void payloadDispatchParity()
    {
        const ApiClient::Validation v = ApiClient::validateDispatch(validDispatchFields());
        QVERIFY2(v.ok, qPrintable(v.errors.join(",")));
        QCOMPARE(v.payload.value(QStringLiteral("load_id")).toInt(), 1001);
        QCOMPARE(v.payload.value(QStringLiteral("carrier_name")).toString(), QStringLiteral("Great Lakes Carriers"));
        QCOMPARE(v.payload.value(QStringLiteral("contact")).toString(), QStringLiteral("Dana · (313) 555-0199"));
        QCOMPARE(v.payload.value(QStringLiteral("mc_dot")).toString(), QStringLiteral("MC 123456"));
        QCOMPARE(v.payload.value(QStringLiteral("equipment")).toString(), QStringLiteral("Dry Van"));
        QCOMPARE(v.payload.value(QStringLiteral("notes")).toString(), QStringLiteral("Available tomorrow morning"));
        QCOMPARE(v.payload.value(QStringLiteral("turnstileToken")).toString(), QStringLiteral("dispatch-token"));
        const QStringList expectedKeys = {
            QStringLiteral("load_id"), QStringLiteral("carrier_name"), QStringLiteral("contact"),
            QStringLiteral("mc_dot"), QStringLiteral("equipment"), QStringLiteral("notes"),
            QStringLiteral("turnstileToken")
        };
        QStringList keys = v.payload.keys(); keys.sort(); QStringList expectedSorted = expectedKeys; expectedSorted.sort();
        QCOMPARE(keys, expectedSorted);
    }

    void validationParity()
    {
        QVariantMap fields = validPostFields();
        fields[QStringLiteral("origin")] = QStringLiteral("   ");
        fields[QStringLiteral("dest")] = QStringLiteral(" ");
        fields[QStringLiteral("rate")] = QStringLiteral("99");
        fields[QStringLiteral("pickup_window")] = QStringLiteral("");
        fields[QStringLiteral("miles")] = QStringLiteral("100000");
        fields[QStringLiteral("broker_phone")] = QStringLiteral("123");
        fields[QStringLiteral("broker_email")] = QStringLiteral("bad-email");
        ApiClient::Validation v = ApiClient::validatePost(fields);
        QVERIFY(!v.ok);
        auto hasError = [&v](const QString &field, const QString &message) {
            for (const QVariant &entry : v.details) {
                const QVariantMap map = entry.toMap();
                if (map.value(QStringLiteral("field")).toString() == field
                    && map.value(QStringLiteral("message")).toString() == message) return true;
            }
            return false;
        };
        QVERIFY(hasError(QStringLiteral("origin"), QStringLiteral("Pickup city is required.")));
        QVERIFY(hasError(QStringLiteral("dest"), QStringLiteral("Delivery city is required.")));
        QVERIFY(hasError(QStringLiteral("rate"), QStringLiteral("Enter a whole-dollar rate of at least $100.")));
        QVERIFY(hasError(QStringLiteral("pickup_window"), QStringLiteral("Pickup window is required.")));
        QVERIFY(hasError(QStringLiteral("miles"), QStringLiteral("Miles must be a whole number between 1 and 99999.")));
        QVERIFY(hasError(QStringLiteral("broker_phone"), QStringLiteral("Phone number does not look right.")));
        QVERIFY(hasError(QStringLiteral("broker_email"), QStringLiteral("Email address does not look right.")));

        QVariantMap anywhere = validPostFields();
        anywhere[QStringLiteral("dest")] = QStringLiteral("Anywhere, USA");
        QVERIFY(!ApiClient::validatePost(anywhere).ok);
        QVERIFY(ApiClient::validatePost(anywhere).errors.join(" ").contains(QStringLiteral("anywhere")));

        QVariantMap fractional = validPostFields();
        fractional[QStringLiteral("rate")] = QStringLiteral("100.5");
        QVERIFY(!ApiClient::validatePost(fractional).ok);
        QVariantMap badMiles0 = validPostFields();
        badMiles0[QStringLiteral("miles")] = 0;
        QVERIFY(!ApiClient::validatePost(badMiles0).ok);
        QVariantMap forbidden = validPostFields();
        forbidden[QStringLiteral("bank_account")] = QStringLiteral("123");
        forbidden[QStringLiteral("escrow")] = true;
        const ApiClient::Validation fv = ApiClient::validatePost(forbidden);
        QVERIFY(!fv.ok);
        QVERIFY(fv.errors.join(" ").contains(QStringLiteral("Check the highlighted fields.")));

        QVariantMap badDispatch = validDispatchFields();
        badDispatch[QStringLiteral("load_id")] = 0;
        badDispatch[QStringLiteral("carrier_name")] = QStringLiteral("");
        badDispatch[QStringLiteral("contact")] = QStringLiteral("");
        QVERIFY(!ApiClient::validateDispatch(badDispatch).ok);
        QVariantMap dispatchForbidden = validDispatchFields();
        dispatchForbidden[QStringLiteral("card_number")] = QStringLiteral("4111");
        QVERIFY(!ApiClient::validateDispatch(dispatchForbidden).ok);
    }

    void configLoadParsesAuthoritativeFlags()
    {
        MockServer mock;
        mock.queue(200, "{\"ok\":true,\"escrowReady\":false,\"turnstileRequired\":true,\"turnstileMisconfigured\":false,\"challengeUrl\":\"/app/challenge\"}");
        ApiClient api;
        api.setServerOverride(mock.origin(), true);
        api.setChallengeTestMode(false, true);
        QSignalSpy configSpy(&api, &ApiClient::configChanged);
        api.loadConfig();
        QTRY_VERIFY_WITH_TIMEOUT(configSpy.count() >= 1 && !api.busy(), 3000);
        QVERIFY(api.configLoaded());
        QCOMPARE(api.turnstileRequired(), true);
        QCOMPARE(api.escrowReady(), false);
        QCOMPARE(api.challengeUrl(), QStringLiteral("/app/challenge"));
        QCOMPARE(mock.requestCount(), 1);
        QCOMPARE(mock.lastRequest().method, QByteArray("GET"));
        QCOMPARE(mock.lastRequest().path, QByteArray("/api/config"));
    }

    void loopbackPostStatuses()
    {
        MockServer mock;
        ApiClient api;
        api.setServerOverride(mock.origin(), true);
        api.setChallengeTestMode(false, true);
        api.setTestConfig(true, true, QStringLiteral("/app/challenge"));

        // 201 success + payload/wire header assertions.
        api.setTestTurnstileToken(QStringLiteral("post_load"), QStringLiteral("wire-token"));
        mock.queue(201, "{\"ok\":true,\"id\":42,\"post\":{\"id\":42},\"manageToken\":\"abc123\",\"manageUrl\":\"/#manage=42:abc123\"}");
        QSignalSpy postSpy(&api, &ApiClient::postSucceeded);
        api.postLoad(validPostFields());
        QTRY_COMPARE_WITH_TIMEOUT(postSpy.count(), 1, 3000);
        QCOMPARE(postSpy.takeFirst().at(0).toInt(), 42);
        QCOMPARE(api.lastPostId(), 42);
        QCOMPARE(api.lastManageUrl(), QStringLiteral("/#manage=42:abc123"));
        QCOMPARE(api.lastManageToken(), QStringLiteral("abc123"));
        QVERIFY(api.lastPostSucceeded());
        QCOMPARE(mock.requestCount(), 1);
        {
            const auto req = mock.lastRequest();
            QCOMPARE(req.method, QByteArray("POST"));
            QCOMPARE(req.path, QByteArray("/api/posts"));
            QCOMPARE(req.headers.value("user-agent"), QByteArray("TLC-Loads-Desktop/0.4.0"));
            QVERIFY(req.headers.value("content-type").contains("application/json"));
            const QJsonDocument body = QJsonDocument::fromJson(req.body);
            QVERIFY(body.isObject());
            const QJsonObject obj = body.object();
            QCOMPARE(obj.value(QStringLiteral("terms")).toString(), QStringLiteral("net30"));
            QCOMPARE(obj.value(QStringLiteral("rate")).toInt(), 2400);
            QCOMPARE(obj.value(QStringLiteral("miles")).toInt(), 540);
            QCOMPARE(obj.value(QStringLiteral("turnstileToken")).toString(), QStringLiteral("wire-token"));
            QVERIFY(!obj.contains(QStringLiteral("card")));
            QVERIFY(!obj.contains(QStringLiteral("escrow")));
            QVERIFY(!obj.contains(QStringLiteral("payment")));
            QVERIFY(!req.headers.contains("cookie"));
            QVERIFY(!req.headers.contains("authorization"));
        }
        // Fresh token is one-shot: a second post without a new challenge fails closed.
        api.postLoad(validPostFields());
        QTRY_VERIFY_WITH_TIMEOUT(api.lastErrorCode() == QStringLiteral("human_check_failed"), 1000);
        QCOMPARE(mock.requestCount(), 1);

        auto runFailure = [&](int status, const QByteArray &body, const QString &expectedCopy,
                              const QString &expectedCode = QString()) {
            api.setTestTurnstileToken(QStringLiteral("post_load"), QStringLiteral("wire-token"));
            mock.queue(status, body);
            QSignalSpy doneSpy(&api, &ApiClient::operationFinished);
            api.postLoad(validPostFields());
            QTRY_VERIFY_WITH_TIMEOUT(doneSpy.count() >= 1, 3000);
            QCOMPARE(doneSpy.takeFirst().at(0).toBool(), false);
            QCOMPARE(api.lastError(), expectedCopy);
            if (!expectedCode.isEmpty()) QCOMPARE(api.lastErrorCode(), expectedCode);
            QVERIFY(!api.busy());
        };
        runFailure(400, "{\"ok\":false,\"error\":\"check the highlighted fields\",\"details\":[{\"field\":\"broker_phone\",\"message\":\"bad\"},{\"field\":\"broker_email\",\"message\":\"bad\"}]}",
                   QStringLiteral("Check the highlighted fields."), QStringLiteral("invalid_input"));
        QCOMPARE(api.errorFor(QStringLiteral("broker_phone")), QStringLiteral("Phone number does not look right."));
        QCOMPARE(api.errorFor(QStringLiteral("broker_email")), QStringLiteral("Email address does not look right."));
        runFailure(409, "{\"ok\":false,\"error\":\"duplicate_post\"}",
                   QStringLiteral("This load is already posted."), QStringLiteral("duplicate_post"));
        runFailure(429, "{\"ok\":false,\"error\":\"rate_limited\"}",
                   QStringLiteral("Too many attempts. Wait a minute and try again."), QStringLiteral("rate_limited"));
        runFailure(500, "{\"ok\":false,\"error\":\"db\"}",
                   QStringLiteral("Could not save this load. Try again."), QStringLiteral("server_error"));
        runFailure(201, "{\"ok\":true,\"id\":42", QStringLiteral("Could not save this load. Try again."),
                   QStringLiteral("invalid_response"));
        runFailure(201, QByteArray(), QStringLiteral("Could not save this load. Try again."),
                   QStringLiteral("invalid_response"));
        runFailure(400, "{\"ok\":false,\"error\":\"human_check_failed\"}",
                   QStringLiteral("Human check failed. Try again."), QStringLiteral("human_check_failed"));

        // Config unknown fails closed with no network request.
        ApiClient noConfig;
        noConfig.setServerOverride(mock.origin(), true);
        QSignalSpy noCfgSpy(&noConfig, &ApiClient::operationFinished);
        noConfig.postLoad(validPostFields());
        QCOMPARE(noConfig.lastError(), QStringLiteral("Human check unavailable. Try again later."));
        QVERIFY(noCfgSpy.count() >= 1);

        // Network error path.
        MockServer deadMock;
        ApiClient deadApi;
        deadApi.setServerOverride(deadMock.origin(), true);
        deadApi.setTestConfig(true, true);
        deadApi.setTestTurnstileToken(QStringLiteral("post_load"), QStringLiteral("wire-token"));
        deadMock.server.close();
        QSignalSpy deadSpy(&deadApi, &ApiClient::operationFinished);
        deadApi.postLoad(validPostFields());
        QTRY_VERIFY_WITH_TIMEOUT(deadSpy.count() >= 1, 5000);
        QCOMPARE(deadApi.lastError(), QStringLiteral("Could not reach the board. Nothing was saved."));
        QCOMPARE(deadApi.lastErrorCode(), QStringLiteral("network_error"));
    }

    void loopbackDispatchStatuses()
    {
        MockServer mock;
        ApiClient api;
        api.setServerOverride(mock.origin(), true);
        api.setChallengeTestMode(false, true);
        api.setTestConfig(true, true, QStringLiteral("/app/challenge"));
        api.setTestTurnstileToken(QStringLiteral("dispatch_request"), QStringLiteral("dispatch-token"));
        mock.queue(201, "{\"ok\":true,\"id\":7,\"status\":\"submitted\",\"requiredApprover\":\"nicholas\",\"requestToken\":\"req-48-hex\"}");
        QSignalSpy dispatchSpy(&api, &ApiClient::dispatchSucceeded);
        api.requestDispatch(validDispatchFields());
        QTRY_COMPARE_WITH_TIMEOUT(dispatchSpy.count(), 1, 3000);
        QCOMPARE(api.lastDispatchId(), 7);
        QCOMPARE(api.lastRequiredApprover(), QStringLiteral("nicholas"));
        QCOMPARE(api.lastRequestToken(), QStringLiteral("req-48-hex"));
        QVERIFY(api.lastDispatchSucceeded());
        {
            const auto req = mock.lastRequest();
            QCOMPARE(req.method, QByteArray("POST"));
            QCOMPARE(req.path, QByteArray("/api/dispatch-requests"));
            QCOMPARE(req.headers.value("user-agent"), QByteArray("TLC-Loads-Desktop/0.4.0"));
            const QJsonObject obj = QJsonDocument::fromJson(req.body).object();
            QCOMPARE(obj.value(QStringLiteral("load_id")).toInt(), 1001);
            QCOMPARE(obj.value(QStringLiteral("carrier_name")).toString(), QStringLiteral("Great Lakes Carriers"));
            QVERIFY(obj.contains(QStringLiteral("turnstileToken")));
        }

        // Status GET with x-request-token.
        mock.queue(200, "{\"ok\":true,\"id\":7,\"status\":\"under_review\"}");
        QSignalSpy statusSpy(&api, &ApiClient::dispatchStatusFetched);
        api.checkDispatchStatus(7, QStringLiteral("req-48-hex"));
        QTRY_COMPARE_WITH_TIMEOUT(statusSpy.count(), 1, 3000);
        QCOMPARE(statusSpy.takeFirst().at(0).toString(), QStringLiteral("under_review"));
        QCOMPARE(mock.lastRequest().method, QByteArray("GET"));
        QCOMPARE(mock.lastRequest().path, QByteArray("/api/dispatch-requests/7"));
        QCOMPARE(mock.lastRequest().headers.value("x-request-token"), QByteArray("req-48-hex"));

        auto runDispatchFailure = [&](int status, const QByteArray &body, const QString &expectedCopy) {
            api.setTestTurnstileToken(QStringLiteral("dispatch_request"), QStringLiteral("dispatch-token"));
            mock.queue(status, body);
            QSignalSpy doneSpy(&api, &ApiClient::operationFinished);
            api.requestDispatch(validDispatchFields());
            QTRY_VERIFY_WITH_TIMEOUT(doneSpy.count() >= 1, 3000);
            QCOMPARE(doneSpy.takeFirst().at(0).toBool(), false);
            QCOMPARE(api.lastError(), expectedCopy);
        };
        runDispatchFailure(404, "{\"ok\":false,\"error\":\"not_found\"}",
                           QStringLiteral("This load is no longer open on the board."));
        runDispatchFailure(409, "{\"ok\":false,\"error\":\"conflict\"}",
                           QStringLiteral("Could not send request. Try again."));
        runDispatchFailure(429, "{\"ok\":false,\"error\":\"rate_limited\"}",
                           QStringLiteral("Too many attempts. Wait a minute and try again."));
        runDispatchFailure(500, "{\"ok\":false,\"error\":\"db\"}",
                           QStringLiteral("Could not send request. Try again."));
    }

    void allowlistAndForbiddenRejected()
    {
        QVERIFY(ApiClient::isAllowedEndpointPath(QStringLiteral("/api/posts"), QStringLiteral("POST")));
        QVERIFY(!ApiClient::isAllowedEndpointPath(QStringLiteral("/api/posts"), QStringLiteral("GET")));
        QVERIFY(ApiClient::isAllowedEndpointPath(QStringLiteral("/api/dispatch-requests"), QStringLiteral("POST")));
        QVERIFY(ApiClient::isAllowedEndpointPath(QStringLiteral("/api/dispatch-requests/12"), QStringLiteral("GET")));
        QVERIFY(!ApiClient::isAllowedEndpointPath(QStringLiteral("/api/dispatch-requests/12"), QStringLiteral("POST")));
        QVERIFY(!ApiClient::isAllowedEndpointPath(QStringLiteral("/api/dispatch-requests/0"), QStringLiteral("GET")));
        QVERIFY(ApiClient::isAllowedEndpointPath(QStringLiteral("/api/config"), QStringLiteral("GET")));
        const QStringList forbidden = {
            QStringLiteral("/api/escrow"), QStringLiteral("/api/btc"), QStringLiteral("/api/deposit"),
            QStringLiteral("/api/usdc"), QStringLiteral("/api/ads"), QStringLiteral("/api/agent/loads/1/book"),
            QStringLiteral("/api/admin"), QStringLiteral("/api/report"), QStringLiteral("/api/carriers"),
            QStringLiteral("/api/funnel"), QStringLiteral("/api/podcast"), QStringLiteral("/api/posts/1/manage"),
            QStringLiteral("https://evil.example/api/posts"), QStringLiteral("/api/../api/escrow")
        };
        for (const QString &path : forbidden) {
            QVERIFY2(!ApiClient::isAllowedEndpointPath(path, QStringLiteral("POST")), qPrintable(path));
            QVERIFY2(!ApiClient::isAllowedEndpointPath(path, QStringLiteral("GET")), qPrintable(path));
            QVERIFY2(ApiClient::buildEndpointUrl(QStringLiteral("https://tlcloads.com"), path).isEmpty(), qPrintable(path));
        }
        QVERIFY(ApiClient::buildEndpointUrl(QStringLiteral("https://tlcloads.com"),
                                            QStringLiteral("/api/posts")).toString()
                == QStringLiteral("https://tlcloads.com/api/posts"));
        QVERIFY(ApiClient::buildEndpointUrl(QStringLiteral("http://127.0.0.1:8080"),
                                            QStringLiteral("/api/posts"), false).isEmpty());
        QVERIFY(ApiClient::buildEndpointUrl(QStringLiteral("http://127.0.0.1:8080"),
                                            QStringLiteral("/api/posts"), true).toString()
                == QStringLiteral("http://127.0.0.1:8080/api/posts"));
        QCOMPARE(ServerSettings::normalize(QStringLiteral("https://tlcloads.com")),
                 QStringLiteral("https://tlcloads.com"));
        QCOMPARE(ServerSettings::normalize(QStringLiteral("https://www.tlcloads.com")),
                 QStringLiteral("https://www.tlcloads.com"));
        QVERIFY(ServerSettings::normalize(QStringLiteral("http://127.0.0.1:8080"), false).isEmpty());
        QCOMPARE(ServerSettings::normalize(QStringLiteral("http://127.0.0.1:8080"), true),
                 QStringLiteral("http://127.0.0.1:8080"));
        for (const QString &key : {QStringLiteral("card_number"), QStringLiteral("cvv"),
                                   QStringLiteral("bank_account"), QStringLiteral("routing_number"),
                                   QStringLiteral("iban"), QStringLiteral("ssn"), QStringLiteral("ein"),
                                   QStringLiteral("tax_id"), QStringLiteral("w9"), QStringLiteral("ach"),
                                   QStringLiteral("escrow"), QStringLiteral("payment"), QStringLiteral("wallet"),
                                   QStringLiteral("invoice"), QStringLiteral("usdc"), QStringLiteral("btc")}) {
            QVERIFY2(ApiClient::isForbiddenKey(key), qPrintable(key));
            QVariantMap fields = validPostFields();
            fields.insert(key, QStringLiteral("x"));
            QVERIFY2(!ApiClient::validatePost(fields).ok, qPrintable(key));
        }
        QVERIFY(!ApiClient::isForbiddenKey(QStringLiteral("broker_phone")));
        QVERIFY(!ApiClient::isForbiddenKey(QStringLiteral("broker_email")));
        QVERIFY(!ApiClient::isForbiddenKey(QStringLiteral("company")));
        QVERIFY(!ApiClient::isForbiddenKey(QStringLiteral("terms")));
    }

    void challengeServerFlow()
    {
        const QString origin = QStringLiteral("https://tlcloads.com");

        // Invalid actions/origins are rejected.
        ChallengeServer invalid;
        QSignalSpy invalidFailed(&invalid, &ChallengeServer::failed);
        QVERIFY(!invalid.start(origin, QStringLiteral("/app/challenge"), QStringLiteral("carrier_signup"),
                               1000, false, false));
        QCOMPARE(invalidFailed.count(), 1);
        QVERIFY(!ChallengeServer::isValidAction(QStringLiteral("escrow")));
        QVERIFY(!ChallengeServer::isValidOrigin(QStringLiteral("http://127.0.0.1:1234"), false));
        QVERIFY(ChallengeServer::isValidOrigin(QStringLiteral("http://127.0.0.1:1234"), true));
        QVERIFY(ChallengeServer::isValidOrigin(QStringLiteral("https://www.tlcloads.com"), false));

        ChallengeServer cs;
        QSignalSpy tokenSpy(&cs, &ChallengeServer::tokenReceived);
        QSignalSpy failedSpy(&cs, &ChallengeServer::failed);
        QVERIFY(cs.start(origin, QStringLiteral("/app/challenge"), QStringLiteral("post_load"),
                         5000, false, false));
        QVERIFY(cs.isActive());
        QVERIFY(cs.port() >= 1024 && cs.port() <= 65535);
        QCOMPARE(cs.state().size(), 32);
        QVERIFY(QRegularExpression(QStringLiteral("^[0-9a-f]{32}$")).match(cs.state()).hasMatch());
        QVERIFY(cs.challengeUrl().startsWith(QStringLiteral("https://tlcloads.com/app/challenge?action=post_load&state=")));
        QVERIFY(cs.challengeUrl().contains(QStringLiteral("callback=")));
        QVERIFY(cs.challengeUrl().contains(QStringLiteral("127.0.0.1")));
        QVERIFY(cs.challengeUrl().contains(QStringLiteral("/turnstile")));
        QVERIFY(cs.callbackUrl().endsWith(QStringLiteral("/turnstile")));

        // OPTIONS CORS + PNA.
        QByteArray resp = exchange(cs.port(), optionsRequest("/turnstile", origin.toUtf8()));
        QVERIFY(resp.startsWith("HTTP/1.1 204"));
        QVERIFY(resp.contains("Access-Control-Allow-Origin: https://tlcloads.com\r\n"));
        QVERIFY(resp.contains("Access-Control-Allow-Methods: POST, OPTIONS\r\n"));
        QVERIFY(resp.contains("Access-Control-Allow-Headers: content-type\r\n"));
        QVERIFY(resp.contains("Access-Control-Allow-Private-Network: true\r\n"));

        // Wrong origin, path, method, state, action, token are rejected without a token.
        resp = exchange(cs.port(), optionsRequest("/turnstile", "https://www.tlcloads.com"));
        QVERIFY(resp.startsWith("HTTP/1.1 403"));
        resp = exchange(cs.port(), postRequest("/other", origin.toUtf8(), "{}"));
        QVERIFY(resp.startsWith("HTTP/1.1 404"));
        resp = exchange(cs.port(), "GET /turnstile HTTP/1.1\r\nHost: 127.0.0.1\r\nOrigin: " + origin.toUtf8() + "\r\n\r\n");
        QVERIFY(resp.startsWith("HTTP/1.1 405"));
        resp = exchange(cs.port(), postRequest("/turnstile", origin.toUtf8(), "{bad"));
        QVERIFY(resp.startsWith("HTTP/1.1 400"));
        QByteArray badState = QJsonDocument(QJsonObject{{QStringLiteral("token"), QStringLiteral("tok")},
            {QStringLiteral("state"), QStringLiteral("wrong")},
            {QStringLiteral("action"), QStringLiteral("post_load")}}).toJson(QJsonDocument::Compact);
        resp = exchange(cs.port(), postRequest("/turnstile", origin.toUtf8(), badState));
        QVERIFY(resp.startsWith("HTTP/1.1 400"));
        QByteArray badAction = QJsonDocument(QJsonObject{{QStringLiteral("token"), QStringLiteral("tok")},
            {QStringLiteral("state"), cs.state()},
            {QStringLiteral("action"), QStringLiteral("dispatch_request")}}).toJson(QJsonDocument::Compact);
        resp = exchange(cs.port(), postRequest("/turnstile", origin.toUtf8(), badAction));
        QVERIFY(resp.startsWith("HTTP/1.1 400"));
        QByteArray emptyToken = QJsonDocument(QJsonObject{{QStringLiteral("token"), QStringLiteral("")},
            {QStringLiteral("state"), cs.state()},
            {QStringLiteral("action"), QStringLiteral("post_load")}}).toJson(QJsonDocument::Compact);
        resp = exchange(cs.port(), postRequest("/turnstile", origin.toUtf8(), emptyToken));
        QVERIFY(resp.startsWith("HTTP/1.1 400"));
        QCOMPARE(tokenSpy.count(), 0);
        QVERIFY(cs.isActive());

        // Valid token: 200, CORS, token once, immediate one-shot close.
        QByteArray valid = QJsonDocument(QJsonObject{{QStringLiteral("token"), QStringLiteral("turnstile-token-123")},
            {QStringLiteral("state"), cs.state()},
            {QStringLiteral("action"), QStringLiteral("post_load")}}).toJson(QJsonDocument::Compact);
        resp = exchange(cs.port(), postRequest("/turnstile", origin.toUtf8(), valid));
        QVERIFY(resp.startsWith("HTTP/1.1 200"));
        QVERIFY(resp.contains("Access-Control-Allow-Origin: https://tlcloads.com\r\n"));
        QVERIFY(resp.contains("{\"ok\":true}"));
        QTRY_COMPARE_WITH_TIMEOUT(tokenSpy.count(), 1, 1000);
        QCOMPARE(tokenSpy.takeFirst().at(0).toString(), QStringLiteral("turnstile-token-123"));
        QVERIFY(!cs.isActive());
        cs.cancel();

        // Timeout fails closed and deactivates.
        ChallengeServer timeoutServer;
        QSignalSpy timeoutFailed(&timeoutServer, &ChallengeServer::failed);
        QVERIFY(timeoutServer.start(origin, QStringLiteral("/app/challenge"), QStringLiteral("dispatch_request"),
                                    80, false, false));
        QTRY_VERIFY_WITH_TIMEOUT(timeoutFailed.count() >= 1, 1500);
        QVERIFY(!timeoutServer.isActive());

        // Test-only loopback origin is echoed exactly for CORS.
        ChallengeServer loopServer;
        QVERIFY(loopServer.start(QStringLiteral("http://127.0.0.1:4567"), QStringLiteral("/app/challenge"),
                                 QStringLiteral("dispatch_request"), 5000, false, true));
        resp = exchange(loopServer.port(), optionsRequest("/turnstile", "http://127.0.0.1:4567"));
        QVERIFY(resp.startsWith("HTTP/1.1 204"));
        QVERIFY(resp.contains("Access-Control-Allow-Origin: http://127.0.0.1:4567\r\n"));
        loopServer.cancel();
        QVERIFY(!loopServer.isActive());
    }
};

QTEST_MAIN(WriteClientTests)
#include "test_write_client.moc"
