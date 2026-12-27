#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QTcpServer>
#include <QUrl>

class QTcpSocket;

// One-shot localhost loopback receiver for the existing /app/challenge page.
// Binds QHostAddress::LocalHost only on an ephemeral port, accepts only
// /turnstile, verifies state/action/token, emits once and shuts down.
class ChallengeServer final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(QString state READ state NOTIFY challengeChanged)
    Q_PROPERTY(QString action READ action NOTIFY challengeChanged)
    Q_PROPERTY(quint16 port READ port NOTIFY challengeChanged)
    Q_PROPERTY(QString challengeUrl READ challengeUrl NOTIFY challengeChanged)
    Q_PROPERTY(QString callbackUrl READ callbackUrl NOTIFY challengeChanged)

public:
    static constexpr int DefaultTimeoutMs = 180000;
    static constexpr int MinPort = 1024;
    static constexpr int MaxPort = 65535;

    explicit ChallengeServer(QObject *parent = nullptr);

    bool start(const QString &serverOrigin, const QString &challengePath,
               const QString &action, int timeoutMs = DefaultTimeoutMs,
               bool openBrowser = true, bool allowLoopbackTestOrigin = false);
    void cancel();

    bool isActive() const { return m_active; }
    QString state() const { return m_state; }
    QString action() const { return m_action; }
    quint16 port() const { return m_port; }
    QString challengeUrl() const { return m_challengeUrl; }
    QString callbackUrl() const { return m_callbackUrl; }

    static bool isValidAction(const QString &action);
    static bool isValidOrigin(const QString &origin, bool allowLoopbackTestOrigin);
    static bool isValidChallengePath(const QString &path);

signals:
    void tokenReceived(const QString &token);
    void failed(const QString &message);
    void challengeOpened(const QUrl &url);
    void activeChanged();
    void challengeChanged();

private slots:
    void onNewConnection();
    void onTimeout();

private:
    void handleSocket(QTcpSocket *socket, const QByteArray &request,
                      int headerEnd, int contentLength);
    void respond(QTcpSocket *socket, int status, const QByteArray &reason,
                 const QByteArray &body, const QByteArray &extraHeaders = {});
    void stop();

    QTcpServer m_server;
    QTimer m_timer;
    bool m_active = false;
    bool m_tokenEmitted = false;
    bool m_allowLoopbackTestOrigin = false;
    QString m_origin;
    QString m_action;
    QString m_state;
    QString m_challengePath = QStringLiteral("/app/challenge");
    QString m_challengeUrl;
    QString m_callbackUrl;
    quint16 m_port = 0;
};
