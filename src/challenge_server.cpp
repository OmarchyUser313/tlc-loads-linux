#include "challenge_server.h"
#include "server_settings.h"

#include <QDesktopServices>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QUrlQuery>

#include <algorithm>

namespace {
constexpr int kMaxRequestBytes = 32 * 1024;
constexpr int kSocketReadTimeoutMs = 5000;

QByteArray headerValue(const QByteArray &request, const QByteArray &name)
{
    const QList<QByteArray> lines = request.split('\n');
    const QByteArray prefix = name.toLower() + ':';
    for (const QByteArray &raw : lines) {
        const QByteArray line = raw.trimmed();
        if (line.toLower().startsWith(prefix)) {
            return line.mid(prefix.size()).trimmed();
        }
    }
    return {};
}

QByteArray reasonPhrase(int status)
{
    switch (status) {
    case 200: return "OK";
    case 204: return "No Content";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 413: return "Payload Too Large";
    default: return "Error";
    }
}
} // namespace

ChallengeServer::ChallengeServer(QObject *parent) : QObject(parent)
{
    m_server.setParent(this);
    m_timer.setParent(this);
    m_timer.setSingleShot(true);
    connect(&m_server, &QTcpServer::newConnection, this, &ChallengeServer::onNewConnection);
    connect(&m_timer, &QTimer::timeout, this, &ChallengeServer::onTimeout);
}

bool ChallengeServer::isValidAction(const QString &action)
{
    return action == QLatin1String("post_load") || action == QLatin1String("dispatch_request");
}

bool ChallengeServer::isValidOrigin(const QString &origin, bool allowLoopbackTestOrigin)
{
    const QString clean = ServerSettings::normalize(origin, allowLoopbackTestOrigin);
    if (clean.isEmpty()) return false;
    if (clean == QLatin1String("https://tlcloads.com") || clean == QLatin1String("https://www.tlcloads.com")) {
        return true;
    }
    if (allowLoopbackTestOrigin) {
        const QUrl url(clean);
        return url.scheme() == QLatin1String("http") && url.host() == QLatin1String("127.0.0.1");
    }
    return false;
}

bool ChallengeServer::isValidChallengePath(const QString &path)
{
    if (path.isEmpty() || path.size() > 256) return false;
    if (!path.startsWith(QLatin1Char('/'))) return false;
    if (path.startsWith(QLatin1String("//")) || path.contains(QLatin1String(".."))) return false;
    if (path.contains(QLatin1Char('?')) || path.contains(QLatin1Char('#'))) return false;
    if (path.contains(QLatin1Char('\\')) || path.contains(QLatin1Char(' '))) return false;
    return true;
}

bool ChallengeServer::start(const QString &serverOrigin, const QString &challengePath,
                            const QString &action, int timeoutMs, bool openBrowser,
                            bool allowLoopbackTestOrigin)
{
    cancel();
    m_allowLoopbackTestOrigin = allowLoopbackTestOrigin;
    if (!isValidAction(action)) {
        emit failed(QStringLiteral("Human check unavailable. Try again later."));
        return false;
    }
    if (!isValidOrigin(serverOrigin, allowLoopbackTestOrigin)) {
        emit failed(QStringLiteral("Human check unavailable. Try again later."));
        return false;
    }
    const QString origin = ServerSettings::normalize(serverOrigin, allowLoopbackTestOrigin);
    const QString path = isValidChallengePath(challengePath) ? challengePath
                                                              : QStringLiteral("/app/challenge");

    if (!m_server.listen(QHostAddress::LocalHost, 0)) {
        emit failed(QStringLiteral("Human check unavailable. Try again later."));
        return false;
    }
    const quint16 boundPort = m_server.serverPort();
    if (boundPort < MinPort || boundPort > MaxPort) {
        m_server.close();
        emit failed(QStringLiteral("Human check unavailable. Try again later."));
        return false;
    }

    QByteArray randomBytes(16, Qt::Uninitialized);
    for (int i = 0; i < randomBytes.size(); i += 8) {
        const quint64 value = QRandomGenerator::system()->generate64();
        for (int j = 0; j < 8 && i + j < randomBytes.size(); ++j) {
            randomBytes[i + j] = static_cast<char>((value >> (j * 8)) & 0xff);
        }
    }
    m_state = QString::fromLatin1(randomBytes.toHex());
    m_action = action;
    m_origin = origin;
    m_challengePath = path;
    m_port = boundPort;
    m_callbackUrl = QStringLiteral("http://127.0.0.1:%1/turnstile").arg(m_port);

    QUrl url(origin + path);
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("action"), m_action);
    query.addQueryItem(QStringLiteral("state"), m_state);
    query.addQueryItem(QStringLiteral("callback"), m_callbackUrl);
    url.setQuery(query);
    m_challengeUrl = url.toString();
    m_tokenEmitted = false;
    m_active = true;
    const int boundedTimeout = timeoutMs > 0 ? std::min(timeoutMs, DefaultTimeoutMs * 10) : DefaultTimeoutMs;
    m_timer.start(boundedTimeout);
    emit challengeChanged();
    emit activeChanged();
    if (openBrowser) {
        QDesktopServices::openUrl(url);
    }
    emit challengeOpened(url);
    return true;
}

void ChallengeServer::cancel()
{
    if (!m_active && !m_server.isListening() && !m_timer.isActive()) {
        return;
    }
    stop();
}

void ChallengeServer::stop()
{
    m_timer.stop();
    if (m_server.isListening()) m_server.close();
    const bool wasActive = m_active;
    m_active = false;
    if (wasActive) emit activeChanged();
}

void ChallengeServer::onTimeout()
{
    if (!m_active) return;
    stop();
    emit failed(QStringLiteral("Human check unavailable. Try again later."));
}

void ChallengeServer::onNewConnection()
{
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        socket->setParent(this);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
            if (socket->property("tlcHandled").toBool()) return;
            if (socket->bytesAvailable() > kMaxRequestBytes) {
                socket->setProperty("tlcHandled", true);
                respond(socket, 413, "Payload Too Large", QByteArrayLiteral("{\"ok\":false}"));
                return;
            }
            const QByteArray request = socket->peek(kMaxRequestBytes);
            const int headerEnd = request.indexOf("\r\n\r\n");
            if (headerEnd < 0) return;
            const QByteArray head = request.left(headerEnd);
            const int contentLength = headerValue(head, "content-length").toInt();
            if (contentLength < 0 || contentLength > kMaxRequestBytes - headerEnd - 4) {
                socket->setProperty("tlcHandled", true);
                respond(socket, 413, "Payload Too Large", QByteArrayLiteral("{\"ok\":false}"));
                return;
            }
            if (request.size() < headerEnd + 4 + contentLength) return;
            socket->read(headerEnd + 4 + contentLength);
            socket->setProperty("tlcHandled", true);
            handleSocket(socket, request.left(headerEnd + 4 + contentLength), headerEnd, contentLength);
        });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        QTimer::singleShot(kSocketReadTimeoutMs, socket, [socket]() {
            if (!socket->property("tlcHandled").toBool()) {
                socket->disconnectFromHost();
            }
        });
    }
}

void ChallengeServer::respond(QTcpSocket *socket, int status, const QByteArray &reason,
                              const QByteArray &body, const QByteArray &extraHeaders)
{
    QByteArray response = "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n";
    response += extraHeaders;
    response += "Content-Type: application/json\r\n";
    response += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    response += "Cache-Control: no-store\r\n";
    response += "Connection: close\r\n\r\n";
    response += body;
    socket->write(response);
    socket->flush();
    socket->disconnectFromHost();
}

void ChallengeServer::handleSocket(QTcpSocket *socket, const QByteArray &request,
                                   int headerEnd, int contentLength)
{
    if (!m_active) {
        respond(socket, 404, "Not Found", QByteArrayLiteral("{\"ok\":false}"));
        return;
    }
    const QByteArray head = request.left(headerEnd);
    const QList<QByteArray> lines = head.split('\n');
    if (lines.isEmpty()) {
        respond(socket, 400, "Bad Request", QByteArrayLiteral("{\"ok\":false}"));
        return;
    }
    const QList<QByteArray> requestLine = lines.first().trimmed().split(' ');
    if (requestLine.size() < 3) {
        respond(socket, 400, "Bad Request", QByteArrayLiteral("{\"ok\":false}"));
        return;
    }
    const QByteArray method = requestLine.at(0).toUpper();
    const QByteArray target = requestLine.at(1);
    if (target != "/turnstile") {
        respond(socket, 404, "Not Found", QByteArrayLiteral("{\"ok\":false}"));
        return;
    }
    const QByteArray originHeader = headerValue(head, "origin");
    QByteArray cors = "Access-Control-Allow-Origin: " + m_origin.toLatin1() + "\r\n";
    cors += "Vary: Origin\r\n";
    if (originHeader != m_origin.toLatin1()) {
        respond(socket, 403, "Forbidden", QByteArrayLiteral("{\"ok\":false}"));
        return;
    }

    if (method == "OPTIONS") {
        QByteArray headers = cors;
        headers += "Access-Control-Allow-Methods: POST, OPTIONS\r\n";
        headers += "Access-Control-Allow-Headers: content-type\r\n";
        if (headerValue(head, "access-control-request-private-network").toLower() == "true") {
            headers += "Access-Control-Allow-Private-Network: true\r\n";
        }
        respond(socket, 204, "No Content", QByteArray(), headers);
        return;
    }
    if (method != "POST") {
        respond(socket, 405, "Method Not Allowed", QByteArrayLiteral("{\"ok\":false}"), cors);
        return;
    }
    const QByteArray body = request.mid(headerEnd + 4, contentLength);
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        respond(socket, 400, "Bad Request", QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_json\"}"), cors);
        return;
    }
    const QJsonObject object = document.object();
    const QString token = object.value(QStringLiteral("token")).toString();
    const QString state = object.value(QStringLiteral("state")).toString();
    const QString action = object.value(QStringLiteral("action")).toString();
    if (token.isEmpty() || state != m_state || action != m_action) {
        respond(socket, 400, "Bad Request", QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_challenge\"}"), cors);
        return;
    }
    if (m_tokenEmitted) {
        respond(socket, 409, "Conflict", QByteArrayLiteral("{\"ok\":false}"), cors);
        return;
    }
    m_tokenEmitted = true;
    // One-shot: stop listening before emitting so a second token cannot arrive.
    m_timer.stop();
    if (m_server.isListening()) m_server.close();
    respond(socket, 200, "OK", QByteArrayLiteral("{\"ok\":true}"), cors);
    const bool wasActive = m_active;
    m_active = false;
    if (wasActive) emit activeChanged();
    emit tokenReceived(token);
}
