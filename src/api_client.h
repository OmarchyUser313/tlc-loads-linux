#pragma once

#include "challenge_server.h"

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QNetworkReply;

// Native write client for the public anonymous posting + dispatch-request API.
// No embedded browser engine, no cookies/auth, no wallet/escrow endpoints, no retries.
class ApiClient final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString challengeState READ challengeState NOTIFY challengeStateChanged)
    Q_PROPERTY(QString challengeAction READ challengeAction NOTIFY challengeActionChanged)
    Q_PROPERTY(bool challengeActive READ challengeActive NOTIFY challengeActiveChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString lastErrorCode READ lastErrorCode NOTIFY lastErrorChanged)
    Q_PROPERTY(QVariantList errorDetails READ errorDetails NOTIFY lastErrorChanged)
    Q_PROPERTY(bool configLoaded READ configLoaded NOTIFY configChanged)
    Q_PROPERTY(bool turnstileRequired READ turnstileRequired NOTIFY configChanged)
    Q_PROPERTY(bool turnstileMisconfigured READ turnstileMisconfigured NOTIFY configChanged)
    Q_PROPERTY(bool escrowReady READ escrowReady NOTIFY configChanged)
    Q_PROPERTY(QString challengeUrl READ challengeUrl NOTIFY configChanged)
    Q_PROPERTY(int lastPostId READ lastPostId NOTIFY postResultChanged)
    Q_PROPERTY(QString lastManageUrl READ lastManageUrl NOTIFY postResultChanged)
    Q_PROPERTY(QString lastManageToken READ lastManageToken NOTIFY postResultChanged)
    Q_PROPERTY(bool lastPostSucceeded READ lastPostSucceeded NOTIFY postResultChanged)
    Q_PROPERTY(int lastDispatchId READ lastDispatchId NOTIFY dispatchResultChanged)
    Q_PROPERTY(QString lastRequiredApprover READ lastRequiredApprover NOTIFY dispatchResultChanged)
    Q_PROPERTY(QString lastRequestToken READ lastRequestToken NOTIFY dispatchResultChanged)
    Q_PROPERTY(QString lastDispatchStatus READ lastDispatchStatus NOTIFY dispatchResultChanged)
    Q_PROPERTY(bool lastDispatchSucceeded READ lastDispatchSucceeded NOTIFY dispatchResultChanged)
    Q_PROPERTY(QString serverOrigin READ serverOrigin CONSTANT)

public:
    struct Validation {
        bool ok = false;
        QVariantMap payload;
        QVariantList details;
        QStringList errors;
    };

    explicit ApiClient(QObject *parent = nullptr);

    // Static allowlist / validation helpers (also unit tested directly).
    static bool isForbiddenKey(const QString &key);
    static bool isAllowedEndpointPath(const QString &path, const QString &method);
    static QUrl buildEndpointUrl(const QString &serverOrigin, const QString &path,
                                 bool allowCleartext = false);
    static Validation validatePost(const QVariantMap &fields);
    static Validation validateDispatch(const QVariantMap &fields);

    // Test / offscreen harness configuration only.
    void setServerOverride(const QString &origin, bool allowCleartext = false);
    void setChallengeTestMode(bool openBrowser, bool allowLoopbackTestOrigin);
    void setTestConfig(bool loaded, bool turnstileRequired,
                       const QString &challengeUrl = QStringLiteral("/app/challenge"),
                       bool misconfigured = false, bool escrowReady = false);
    void setTestTurnstileToken(const QString &action, const QString &token);

    bool busy() const { return m_busy; }
    QString challengeState() const { return m_challengeState; }
    QString challengeAction() const { return m_challengeAction; }
    bool challengeActive() const { return m_challenge.isActive(); }
    QString lastError() const { return m_lastError; }
    QString lastErrorCode() const { return m_lastErrorCode; }
    QVariantList errorDetails() const { return m_errorDetails; }
    bool configLoaded() const { return m_configLoaded; }
    bool turnstileRequired() const { return m_turnstileRequired; }
    bool turnstileMisconfigured() const { return m_turnstileMisconfigured; }
    bool escrowReady() const { return m_escrowReady; }
    QString challengeUrl() const { return m_challengeUrl; }
    int lastPostId() const { return m_lastPostId; }
    QString lastManageUrl() const { return m_lastManageUrl; }
    QString lastManageToken() const { return m_lastManageToken; }
    bool lastPostSucceeded() const { return m_lastPostSucceeded; }
    int lastDispatchId() const { return m_lastDispatchId; }
    QString lastRequiredApprover() const { return m_lastRequiredApprover; }
    QString lastRequestToken() const { return m_lastRequestToken; }
    QString lastDispatchStatus() const { return m_lastDispatchStatus; }
    bool lastDispatchSucceeded() const { return m_lastDispatchSucceeded; }
    QString serverOrigin() const;

    Q_INVOKABLE void loadConfig();
    Q_INVOKABLE void beginChallenge(const QString &action);
    Q_INVOKABLE void cancelChallenge();
    Q_INVOKABLE void clearErrors();
    Q_INVOKABLE void postLoad(const QVariantMap &fields);
    Q_INVOKABLE void requestDispatch(const QVariantMap &fields);
    Q_INVOKABLE void checkDispatchStatus(int id, const QString &requestToken);
    Q_INVOKABLE bool hasFreshToken(const QString &action) const;
    Q_INVOKABLE QString errorFor(const QString &field) const;

signals:
    void busyChanged();
    void challengeStateChanged();
    void challengeActionChanged();
    void challengeActiveChanged();
    void lastErrorChanged();
    void configChanged();
    void postResultChanged();
    void dispatchResultChanged();
    void tokenReady(const QString &action);
    void challengeFailed(const QString &message);
    void postSucceeded(int id, const QString &manageUrl);
    void dispatchSucceeded(int id, const QString &requiredApprover);
    void dispatchStatusFetched(const QString &status);
    void operationFinished(bool ok);

private slots:
    void onConfigReply();
    void onWriteReply();
    void onStatusReply();
    void onChallengeToken(const QString &token);
    void onChallengeFailed(const QString &message);

private:
    enum class PendingAfterConfig { None, Challenge };
    enum class Operation { None, PostLoad, Dispatch };
    enum class ErrorKind { Post, Dispatch };

    void setBusy(bool busy);
    void setChallengeState(const QString &state);
    void clearErrorInternal();
    void setError(const QString &message, const QString &code,
                  const QVariantList &details = {});
    void startChallenge(const QString &action);
    bool configReadyForWrite(ErrorKind kind);
    bool tokenReadyFor(const QString &action, ErrorKind kind, QVariantMap &payload);
    QString copyForField(const QString &field) const;
    void sendPostRequest(const QVariantMap &payload);
    void sendDispatchRequest(const QVariantMap &payload);
    void handleWriteError(int status, const QByteArray &body, bool networkError,
                          ErrorKind kind);
    void emitOperation(bool ok);

    QNetworkAccessManager m_network;
    ChallengeServer m_challenge;
    QPointer<QNetworkReply> m_configReply;
    QPointer<QNetworkReply> m_writeReply;
    QPointer<QNetworkReply> m_statusReply;
    Operation m_operation = Operation::None;
    ErrorKind m_errorKind = ErrorKind::Post;
    PendingAfterConfig m_afterConfig = PendingAfterConfig::None;
    QString m_pendingChallengeAction;

    QString m_serverOriginOverride;
    bool m_allowCleartext = false;
    bool m_testNoBrowser = false;
    bool m_testAllowLoopbackOrigin = false;

    bool m_busy = false;
    bool m_configLoaded = false;
    bool m_turnstileRequired = true;
    bool m_turnstileMisconfigured = false;
    bool m_escrowReady = false;
    QString m_challengeUrl = QStringLiteral("/app/challenge");
    QString m_challengeState = QStringLiteral("idle");
    QString m_challengeAction;
    QString m_freshToken;
    QString m_freshTokenAction;
    bool m_freshTokenUsed = false;
    QString m_lastError;
    QString m_lastErrorCode;
    QVariantList m_errorDetails;

    int m_lastPostId = 0;
    QString m_lastManageUrl;
    QString m_lastManageToken;
    bool m_lastPostSucceeded = false;
    int m_lastDispatchId = 0;
    QString m_lastRequiredApprover;
    QString m_lastRequestToken;
    QString m_lastDispatchStatus;
    bool m_lastDispatchSucceeded = false;
    int m_lastStatusRequestId = 0;
};
