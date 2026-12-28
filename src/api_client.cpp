#include "api_client.h"
#include "server_settings.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>
#include <QVariant>

#include <cmath>

namespace {
constexpr const char *kUserAgent = "TLC-Loads-Desktop/0.4.1";

QString normalizedKey(const QString &key)
{
    QString out;
    out.reserve(key.size());
    for (const QChar c : key) {
        if (c.isLetterOrNumber()) out.append(c.toLower());
    }
    return out;
}

QString trimmedString(const QVariant &value)
{
    if (value.isNull() || !value.isValid()) return {};
    if (value.typeId() == QMetaType::QString) return value.toString().trimmed();
    if (value.typeId() == QMetaType::Double || value.typeId() == QMetaType::Int
        || value.typeId() == QMetaType::LongLong || value.typeId() == QMetaType::Float) {
        const double d = value.toDouble();
        if (std::isfinite(d) && d == std::floor(d)) {
            return QString::number(static_cast<qint64>(d));
        }
        return QString::number(d, 'g', 15);
    }
    return value.toString().trimmed();
}

bool parseWholeNumber(const QVariant &value, qint64 &out)
{
    if (value.isNull() || !value.isValid()) return false;
    if (value.typeId() == QMetaType::Bool) return false;
    if (value.typeId() == QMetaType::Int || value.typeId() == QMetaType::LongLong) {
        out = value.toLongLong();
        return true;
    }
    const QString text = trimmedString(value);
    if (text.isEmpty()) return false;
    bool ok = false;
    const double d = text.toDouble(&ok);
    if (!ok || !std::isfinite(d) || d != std::floor(d)) return false;
    if (d < -9.0e15 || d > 9.0e15) return false;
    out = static_cast<qint64>(d);
    return true;
}

bool validPhone(const QString &text)
{
    if (text.isEmpty() || text.size() > 40) return false;
    static const QRegularExpression allowed(QStringLiteral("^[0-9()+.\\-\\s xXextEXT#]+$"));
    if (!allowed.match(text).hasMatch()) return false;
    int digits = 0;
    for (const QChar c : text) if (c.isDigit()) ++digits;
    return digits >= 7;
}

bool validEmail(const QString &text)
{
    if (text.isEmpty() || text.size() > 160) return false;
    static const QRegularExpression re(QStringLiteral("^[^\\s@]+@[^\\s@]+\\.[^\\s@]{2,}$"));
    return re.match(text).hasMatch();
}

bool forbiddenFinancialKey(const QString &key)
{
    static const QRegularExpression re(
        QStringLiteral("(coi|insurance|certificate|factoring|factorlogin|bank|routing|"
                       "accountnumber|account|iban|swift|card|cvv|cvc|ssn|ein|taxid|w9|ach|"
                       "payment|wallet|invoice|escrow|btc|usdc|deposit)"));
    return re.match(normalizedKey(key)).hasMatch();
}

bool allowedPostInputKey(const QString &key)
{
    static const QStringList allowed = {
        QStringLiteral("origin"), QStringLiteral("dest"), QStringLiteral("equipment"),
        QStringLiteral("trucklength"), QStringLiteral("rate"), QStringLiteral("weight"),
        QStringLiteral("miles"), QStringLiteral("pickupwindow"), QStringLiteral("commodity"),
        QStringLiteral("company"), QStringLiteral("brokerphone"), QStringLiteral("phone"),
        QStringLiteral("brokeremail"), QStringLiteral("email"), QStringLiteral("sourceref"),
        QStringLiteral("notes"), QStringLiteral("terms"), QStringLiteral("turnstiletoken"),
        QStringLiteral("length")
    };
    return allowed.contains(normalizedKey(key));
}

bool allowedDispatchInputKey(const QString &key)
{
    static const QStringList allowed = {
        QStringLiteral("loadid"), QStringLiteral("carriername"), QStringLiteral("contact"),
        QStringLiteral("mcdot"), QStringLiteral("equipment"), QStringLiteral("notes"),
        QStringLiteral("turnstiletoken")
    };
    return allowed.contains(normalizedKey(key));
}

void addDetail(ApiClient::Validation &result, const QString &field, const QString &message)
{
    result.errors.append(message);
    QVariantMap detail;
    detail.insert(QStringLiteral("field"), field);
    detail.insert(QStringLiteral("message"), message);
    result.details.append(detail);
}

QString fieldCopy(const QString &field)
{
    const QString key = normalizedKey(field);
    if (key == QLatin1String("origin")) return QStringLiteral("Pickup city is required.");
    if (key == QLatin1String("dest")) return QStringLiteral("Delivery city is required.");
    if (key == QLatin1String("rate")) return QStringLiteral("Enter a whole-dollar rate of at least $100.");
    if (key == QLatin1String("pickupwindow") || key == QLatin1String("pickup"))
        return QStringLiteral("Pickup window is required.");
    if (key == QLatin1String("miles")) return QStringLiteral("Miles must be a whole number between 1 and 99999.");
    if (key == QLatin1String("brokerphone") || key == QLatin1String("phone"))
        return QStringLiteral("Phone number does not look right.");
    if (key == QLatin1String("brokeremail") || key == QLatin1String("email"))
        return QStringLiteral("Email address does not look right.");
    return QStringLiteral("Check the highlighted fields.");
}

QString canonicalField(const QString &field)
{
    const QString key = normalizedKey(field);
    if (key == QLatin1String("phone") || key == QLatin1String("brokerphone"))
        return QStringLiteral("broker_phone");
    if (key == QLatin1String("email") || key == QLatin1String("brokeremail"))
        return QStringLiteral("broker_email");
    if (key == QLatin1String("pickup") || key == QLatin1String("pickupwindow"))
        return QStringLiteral("pickup_window");
    if (key == QLatin1String("trucklength") || key == QLatin1String("length"))
        return QStringLiteral("truck_length");
    if (key == QLatin1String("loadid")) return QStringLiteral("load_id");
    if (key == QLatin1String("carriername")) return QStringLiteral("carrier_name");
    if (key == QLatin1String("mcdot"))
        return QStringLiteral("mc_dot");
    if (key == QLatin1String("sourceref")) return QStringLiteral("source_ref");
    return key;
}
} // namespace

ApiClient::ApiClient(QObject *parent) : QObject(parent)
{
    connect(&m_challenge, &ChallengeServer::tokenReceived,
            this, &ApiClient::onChallengeToken);
    connect(&m_challenge, &ChallengeServer::failed,
            this, &ApiClient::onChallengeFailed);
    connect(&m_challenge, &ChallengeServer::activeChanged,
            this, &ApiClient::challengeActiveChanged);
}

bool ApiClient::isForbiddenKey(const QString &key)
{
    return forbiddenFinancialKey(key);
}

bool ApiClient::isAllowedEndpointPath(const QString &path, const QString &method)
{
    const QString m = method.trimmed().toUpper();
    if (path.contains(QLatin1String("://")) || path.contains(QLatin1String(".."))
        || path.contains(QLatin1Char('\\')) || path.contains(QLatin1Char(' '))) {
        return false;
    }
    static const QRegularExpression forbidden(
        QStringLiteral("^/api/(escrow|btc|deposit|usdc|ads|agent|admin|report|carriers|funnel|podcast)(/|$)"));
    if (forbidden.match(path).hasMatch()) return false;
    if (path == QLatin1String("/api/posts")) return m == QLatin1String("POST");
    if (path == QLatin1String("/api/dispatch-requests")) return m == QLatin1String("POST");
    static const QRegularExpression dispatchId(QStringLiteral("^/api/dispatch-requests/[1-9][0-9]*$"));
    if (dispatchId.match(path).hasMatch()) return m == QLatin1String("GET");
    if (path == QLatin1String("/api/config")) return m == QLatin1String("GET");
    return false;
}

QUrl ApiClient::buildEndpointUrl(const QString &serverOrigin, const QString &path,
                                 bool allowCleartext)
{
    if (!isAllowedEndpointPath(path, QStringLiteral("GET"))
        && !isAllowedEndpointPath(path, QStringLiteral("POST"))) {
        return {};
    }
    const QString origin = ServerSettings::normalize(serverOrigin, allowCleartext);
    if (origin.isEmpty()) return {};
    const QUrl url(origin + path);
    if (!url.isValid()) return {};
    if (url.scheme() == QLatin1String("http")) {
        if (!allowCleartext || url.host() != QLatin1String("127.0.0.1")) return {};
    } else if (url.scheme() != QLatin1String("https")) {
        return {};
    }
    return url;
}

QString ApiClient::serverOrigin() const
{
    if (!m_serverOriginOverride.isEmpty()) return m_serverOriginOverride;
    return ServerSettings::load();
}

void ApiClient::setServerOverride(const QString &origin, bool allowCleartext)
{
    m_allowCleartext = allowCleartext;
    m_serverOriginOverride = origin.isEmpty()
        ? QString()
        : ServerSettings::normalize(origin, allowCleartext);
}

void ApiClient::setChallengeTestMode(bool openBrowser, bool allowLoopbackTestOrigin)
{
    m_testNoBrowser = !openBrowser;
    m_testAllowLoopbackOrigin = allowLoopbackTestOrigin;
}

void ApiClient::setTestConfig(bool loaded, bool turnstileRequired,
                              const QString &challengeUrl, bool misconfigured,
                              bool escrowReady)
{
    m_configLoaded = loaded;
    m_turnstileRequired = turnstileRequired;
    m_turnstileMisconfigured = misconfigured;
    m_escrowReady = escrowReady;
    m_challengeUrl = ChallengeServer::isValidChallengePath(challengeUrl)
        ? challengeUrl : QStringLiteral("/app/challenge");
    emit configChanged();
}

void ApiClient::setTestTurnstileToken(const QString &action, const QString &token)
{
    m_freshToken = token;
    m_freshTokenAction = action;
    m_freshTokenUsed = false;
    setChallengeState(token.isEmpty() ? QStringLiteral("failed") : QStringLiteral("ready"));
    m_challengeAction = action;
    emit challengeActionChanged();
    if (!token.isEmpty()) emit tokenReady(action);
}

void ApiClient::setBusy(bool busy)
{
    if (m_busy == busy) return;
    m_busy = busy;
    emit busyChanged();
}

void ApiClient::setChallengeState(const QString &state)
{
    if (m_challengeState == state) return;
    m_challengeState = state;
    emit challengeStateChanged();
}

void ApiClient::clearErrorInternal()
{
    m_lastError.clear();
    m_lastErrorCode.clear();
    m_errorDetails.clear();
}

void ApiClient::clearErrors()
{
    clearErrorInternal();
    emit lastErrorChanged();
}

void ApiClient::setError(const QString &message, const QString &code,
                         const QVariantList &details)
{
    m_lastError = message;
    m_lastErrorCode = code;
    m_errorDetails = details;
    emit lastErrorChanged();
}

void ApiClient::emitOperation(bool ok)
{
    emit operationFinished(ok);
}

QString ApiClient::errorFor(const QString &field) const
{
    const QString wanted = canonicalField(field);
    for (const QVariant &entry : m_errorDetails) {
        const QVariantMap map = entry.toMap();
        if (canonicalField(map.value(QStringLiteral("field")).toString()) == wanted) {
            return map.value(QStringLiteral("message")).toString();
        }
    }
    return {};
}

bool ApiClient::hasFreshToken(const QString &action) const
{
    if (m_freshToken.isEmpty() || m_freshTokenUsed) return false;
    if (action.isEmpty()) return true;
    return m_freshTokenAction == action;
}

// ---- Validation / payload parity -----------------------------------------

ApiClient::Validation ApiClient::validatePost(const QVariantMap &fields)
{
    Validation result;
    const QStringList forbiddenList = {
        QStringLiteral("origin"), QStringLiteral("dest"), QStringLiteral("equipment"),
        QStringLiteral("truck_length"), QStringLiteral("rate"), QStringLiteral("weight"),
        QStringLiteral("miles"), QStringLiteral("pickup_window"), QStringLiteral("commodity"),
        QStringLiteral("company"), QStringLiteral("broker_phone"), QStringLiteral("broker_email"),
        QStringLiteral("source_ref"), QStringLiteral("notes"), QStringLiteral("terms"),
        QStringLiteral("turnstileToken"), QStringLiteral("phone"), QStringLiteral("email"),
        QStringLiteral("length")
    };
    Q_UNUSED(forbiddenList);

    for (auto it = fields.constBegin(); it != fields.constEnd(); ++it) {
        const QString key = it.key();
        if (isForbiddenKey(key) || !allowedPostInputKey(key)) {
            addDetail(result, canonicalField(key), QStringLiteral("Check the highlighted fields."));
        }
    }

    QString origin, dest, pickupWindow, equipment, weight, truckLength, commodity, company;
    QString phone, email, sourceRef, notes, token;
    for (auto it = fields.constBegin(); it != fields.constEnd(); ++it) {
        const QString k = normalizedKey(it.key());
        const QString v = trimmedString(it.value());
        if (k == QLatin1String("origin")) origin = v;
        else if (k == QLatin1String("dest")) dest = v;
        else if (k == QLatin1String("equipment")) equipment = v;
        else if (k == QLatin1String("weight")) weight = v;
        else if (k == QLatin1String("pickupwindow")) pickupWindow = v;
        else if (k == QLatin1String("commodity")) commodity = v;
        else if (k == QLatin1String("company")) company = v;
        else if (k == QLatin1String("brokerphone") || k == QLatin1String("phone")) phone = v;
        else if (k == QLatin1String("brokeremail") || k == QLatin1String("email")) email = v;
        else if (k == QLatin1String("trucklength") || k == QLatin1String("length")) truckLength = v;
        else if (k == QLatin1String("sourceref")) sourceRef = v;
        else if (k == QLatin1String("notes")) notes = v;
        else if (k == QLatin1String("turnstiletoken")) token = v;
    }

    bool hasOriginError = false, hasDestError = false, hasRateError = false;
    bool hasPickupError = false, hasMilesError = false, hasPhoneError = false;
    bool hasEmailError = false;
    if (origin.isEmpty()) { hasOriginError = true; addDetail(result, QStringLiteral("origin"), fieldCopy(QStringLiteral("origin"))); }
    else if (origin.size() > 120) addDetail(result, QStringLiteral("origin"), fieldCopy(QStringLiteral("origin")));
    if (dest.isEmpty()) { hasDestError = true; addDetail(result, QStringLiteral("dest"), fieldCopy(QStringLiteral("dest"))); }
    else if (dest.size() > 120) addDetail(result, QStringLiteral("dest"), fieldCopy(QStringLiteral("dest")));
    else if (dest.contains(QStringLiteral("anywhere"), Qt::CaseInsensitive)) {
        hasDestError = true;
        addDetail(result, QStringLiteral("dest"),
                  QStringLiteral("Destination cannot be “anywhere” — enter the delivery city."));
    }

    qint64 rateValue = 0;
    const bool rateWhole = parseWholeNumber(fields.value(QStringLiteral("rate")), rateValue);
    if (!rateWhole || rateValue < 100) {
        hasRateError = true;
        addDetail(result, QStringLiteral("rate"), fieldCopy(QStringLiteral("rate")));
    }
    if (pickupWindow.isEmpty()) {
        hasPickupError = true;
        addDetail(result, QStringLiteral("pickup_window"), fieldCopy(QStringLiteral("pickup_window")));
    } else if (pickupWindow.size() > 160) {
        addDetail(result, QStringLiteral("pickup_window"), fieldCopy(QStringLiteral("pickup_window")));
    }

    QVariant milesValue;
    bool milesValid = true;
    if (fields.contains(QStringLiteral("miles"))) {
        const QVariant raw = fields.value(QStringLiteral("miles"));
        if (raw.isNull() || trimmedString(raw).isEmpty()) {
            milesValue = QVariant();
        } else {
            qint64 milesInt = 0;
            if (!parseWholeNumber(raw, milesInt) || milesInt < 1 || milesInt > 99999) {
                milesValid = false;
                hasMilesError = true;
                addDetail(result, QStringLiteral("miles"), fieldCopy(QStringLiteral("miles")));
                milesValue = QVariant();
            } else {
                milesValue = static_cast<int>(milesInt);
            }
        }
    } else {
        milesValue = QVariant();
    }
    Q_UNUSED(hasOriginError); Q_UNUSED(hasDestError); Q_UNUSED(hasRateError);
    Q_UNUSED(hasPickupError); Q_UNUSED(hasMilesError);

    if (equipment.size() > 80 || weight.size() > 80 || truckLength.size() > 40
        || commodity.size() > 80 || company.size() > 160 || sourceRef.size() > 60
        || notes.size() > 500) {
        addDetail(result, QStringLiteral("fields"), QStringLiteral("Check the highlighted fields."));
    }
    if (!phone.isEmpty() && !validPhone(phone)) {
        hasPhoneError = true;
        addDetail(result, QStringLiteral("broker_phone"), fieldCopy(QStringLiteral("broker_phone")));
    }
    if (!email.isEmpty() && !validEmail(email)) {
        hasEmailError = true;
        addDetail(result, QStringLiteral("broker_email"), fieldCopy(QStringLiteral("broker_email")));
    }
    Q_UNUSED(hasPhoneError); Q_UNUSED(hasEmailError);

    result.ok = result.errors.isEmpty();
    if (result.ok) {
        QVariantMap payload;
        payload.insert(QStringLiteral("origin"), origin);
        payload.insert(QStringLiteral("dest"), dest);
        payload.insert(QStringLiteral("equipment"), equipment);
        payload.insert(QStringLiteral("truck_length"), truckLength);
        payload.insert(QStringLiteral("rate"), static_cast<int>(rateValue));
        payload.insert(QStringLiteral("weight"), weight);
        payload.insert(QStringLiteral("miles"), milesValue);
        payload.insert(QStringLiteral("pickup_window"), pickupWindow);
        payload.insert(QStringLiteral("commodity"), commodity);
        payload.insert(QStringLiteral("company"), company);
        payload.insert(QStringLiteral("broker_phone"), phone);
        payload.insert(QStringLiteral("broker_email"), email);
        payload.insert(QStringLiteral("source_ref"), sourceRef);
        payload.insert(QStringLiteral("notes"), notes);
        payload.insert(QStringLiteral("terms"), QStringLiteral("net30"));
        payload.insert(QStringLiteral("turnstileToken"), token);
        result.payload = payload;
    }
    return result;
}

ApiClient::Validation ApiClient::validateDispatch(const QVariantMap &fields)
{
    Validation result;
    for (auto it = fields.constBegin(); it != fields.constEnd(); ++it) {
        if (isForbiddenKey(it.key()) || !allowedDispatchInputKey(it.key())) {
            addDetail(result, canonicalField(it.key()), QStringLiteral("Check the highlighted fields."));
        }
    }
    qint64 loadId = 0;
    bool loadIdOk = false;
    for (auto it = fields.constBegin(); it != fields.constEnd(); ++it) {
        const QString k = normalizedKey(it.key());
        if (k == QLatin1String("loadid")) {
            loadIdOk = parseWholeNumber(it.value(), loadId) && loadId >= 1;
        }
    }
    if (!loadIdOk) {
        addDetail(result, QStringLiteral("load_id"), QStringLiteral("Check the highlighted fields."));
    }
    QString carrierName, contact, mcDot, equipment, notes, token;
    for (auto it = fields.constBegin(); it != fields.constEnd(); ++it) {
        const QString k = normalizedKey(it.key());
        const QString v = trimmedString(it.value());
        if (k == QLatin1String("carriername")) carrierName = v;
        else if (k == QLatin1String("contact")) contact = v;
        else if (k == QLatin1String("mcdot")) mcDot = v;
        else if (k == QLatin1String("equipment")) equipment = v;
        else if (k == QLatin1String("notes")) notes = v;
        else if (k == QLatin1String("turnstiletoken")) token = v;
    }
    if (carrierName.isEmpty() || carrierName.size() > 160) {
        addDetail(result, QStringLiteral("carrier_name"), QStringLiteral("Check the highlighted fields."));
    }
    if (contact.isEmpty() || contact.size() > 160) {
        addDetail(result, QStringLiteral("contact"), QStringLiteral("Check the highlighted fields."));
    }
    if (mcDot.size() > 40 || equipment.size() > 80 || notes.size() > 500) {
        addDetail(result, QStringLiteral("fields"), QStringLiteral("Check the highlighted fields."));
    }
    result.ok = result.errors.isEmpty();
    if (result.ok) {
        QVariantMap payload;
        payload.insert(QStringLiteral("load_id"), static_cast<int>(loadId));
        payload.insert(QStringLiteral("carrier_name"), carrierName);
        payload.insert(QStringLiteral("contact"), contact);
        payload.insert(QStringLiteral("mc_dot"), mcDot);
        payload.insert(QStringLiteral("equipment"), equipment);
        payload.insert(QStringLiteral("notes"), notes);
        payload.insert(QStringLiteral("turnstileToken"), token);
        result.payload = payload;
    }
    return result;
}

// ---- Config + challenge ---------------------------------------------------

void ApiClient::loadConfig()
{
    if (m_configReply) return;
    clearErrorInternal();
    emit lastErrorChanged();
    const QUrl url = buildEndpointUrl(serverOrigin(), QStringLiteral("/api/config"), m_allowCleartext);
    if (url.isEmpty()) {
        m_configLoaded = false;
        m_turnstileRequired = true;
        emit configChanged();
        if (m_afterConfig == PendingAfterConfig::Challenge) {
            m_afterConfig = PendingAfterConfig::None;
            setChallengeState(QStringLiteral("failed"));
            emit challengeFailed(QStringLiteral("Human check unavailable. Try again later."));
        }
        return;
    }
    setBusy(true);
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    m_configReply = m_network.get(request);
    connect(m_configReply, &QNetworkReply::finished, this, &ApiClient::onConfigReply);
}

void ApiClient::onConfigReply()
{
    QNetworkReply *reply = m_configReply;
    m_configReply = nullptr;
    if (!reply) return;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray bytes = reply->readAll();
    const bool networkError = reply->error() != QNetworkReply::NoError && status == 0;
    reply->deleteLater();
    setBusy(false);

    bool ok = false;
    QJsonObject object;
    if (!networkError && status == 200) {
        QJsonParseError parseError{};
        const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
        if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
            object = doc.object();
            ok = object.value(QStringLiteral("ok")).toBool(false);
        }
    }
    m_configLoaded = ok;
    if (ok) {
        m_turnstileRequired = object.value(QStringLiteral("turnstileRequired")).isBool()
            ? object.value(QStringLiteral("turnstileRequired")).toBool() : true;
        m_turnstileMisconfigured = object.value(QStringLiteral("turnstileMisconfigured")).toBool(false);
        m_escrowReady = object.value(QStringLiteral("escrowReady")).isBool()
            && object.value(QStringLiteral("escrowReady")).toBool();
        const QString path = object.value(QStringLiteral("challengeUrl")).toString();
        m_challengeUrl = ChallengeServer::isValidChallengePath(path)
            ? path : QStringLiteral("/app/challenge");
    } else {
        m_turnstileRequired = true;
        m_turnstileMisconfigured = false;
        m_escrowReady = false;
    }
    emit configChanged();
    if (m_afterConfig == PendingAfterConfig::Challenge) {
        m_afterConfig = PendingAfterConfig::None;
        if (ok) {
            startChallenge(m_pendingChallengeAction);
        } else {
            setChallengeState(QStringLiteral("failed"));
            emit challengeFailed(QStringLiteral("Human check unavailable. Try again later."));
        }
    }
}

void ApiClient::beginChallenge(const QString &action)
{
    if (!ChallengeServer::isValidAction(action)) {
        setChallengeState(QStringLiteral("failed"));
        emit challengeFailed(QStringLiteral("Human check unavailable. Try again later."));
        return;
    }
    m_pendingChallengeAction = action;
    m_challengeAction = action;
    emit challengeActionChanged();
    if (m_configLoaded) {
        startChallenge(action);
        return;
    }
    m_afterConfig = PendingAfterConfig::Challenge;
    loadConfig();
}

void ApiClient::startChallenge(const QString &action)
{
    if (m_turnstileMisconfigured) {
        setChallengeState(QStringLiteral("failed"));
        emit challengeFailed(QStringLiteral("Human check unavailable. Try again later."));
        return;
    }
    if (!m_turnstileRequired) {
        setChallengeState(QStringLiteral("not_required"));
        return;
    }
    m_challengeAction = action;
    emit challengeActionChanged();
    setChallengeState(QStringLiteral("waiting"));
    const bool started = m_challenge.start(serverOrigin(), m_challengeUrl, action,
                                           ChallengeServer::DefaultTimeoutMs,
                                           !m_testNoBrowser, m_testAllowLoopbackOrigin);
    if (!started) {
        setChallengeState(QStringLiteral("failed"));
    }
}

void ApiClient::cancelChallenge()
{
    m_afterConfig = PendingAfterConfig::None;
    m_challenge.cancel();
    setChallengeState(QStringLiteral("idle"));
}

void ApiClient::onChallengeToken(const QString &token)
{
    if (token.isEmpty()) {
        setChallengeState(QStringLiteral("failed"));
        return;
    }
    m_freshToken = token;
    m_freshTokenAction = m_challenge.action();
    m_freshTokenUsed = false;
    setChallengeState(QStringLiteral("ready"));
    emit tokenReady(m_freshTokenAction);
}

void ApiClient::onChallengeFailed(const QString &message)
{
    setChallengeState(QStringLiteral("failed"));
    setError(message.isEmpty() ? QStringLiteral("Human check unavailable. Try again later.") : message,
             QStringLiteral("human_check_unavailable"));
    emit challengeFailed(lastError());
}

// ---- Write operations -----------------------------------------------------

bool ApiClient::configReadyForWrite(ErrorKind kind)
{
    if (!m_configLoaded || m_turnstileMisconfigured) {
        setError(QStringLiteral("Human check unavailable. Try again later."),
                 QStringLiteral("config_unknown"));
        emitOperation(false);
        return false;
    }
    if (m_turnstileRequired && !hasFreshToken(m_operation == Operation::PostLoad ? QStringLiteral("post_load") : QStringLiteral("dispatch_request"))) {
        setError(QStringLiteral("Human check failed. Try again."), QStringLiteral("human_check_failed"));
        emitOperation(false);
        return false;
    }
    Q_UNUSED(kind);
    return true;
}

bool ApiClient::tokenReadyFor(const QString &action, ErrorKind kind, QVariantMap &payload)
{
    if (m_turnstileRequired) {
        if (!hasFreshToken(action)) {
            setError(QStringLiteral("Human check failed. Try again."), QStringLiteral("human_check_failed"));
            Q_UNUSED(kind);
            return false;
        }
        payload.insert(QStringLiteral("turnstileToken"), m_freshToken);
        m_freshTokenUsed = true;
    }
    return true;
}

void ApiClient::postLoad(const QVariantMap &fields)
{
    clearErrorInternal();
    const Validation validation = validatePost(fields);
    if (!validation.ok) {
        m_lastError = QStringLiteral("Check the highlighted fields.");
        m_lastErrorCode = QStringLiteral("invalid_input");
        m_errorDetails = validation.details;
        emit lastErrorChanged();
        emitOperation(false);
        return;
    }
    m_operation = Operation::PostLoad;
    m_errorKind = ErrorKind::Post;
    m_lastPostSucceeded = false;
    emit postResultChanged();
    if (!configReadyForWrite(ErrorKind::Post)) return;
    QVariantMap payload = validation.payload;
    if (!tokenReadyFor(QStringLiteral("post_load"), ErrorKind::Post, payload)) {
        emit lastErrorChanged();
        emitOperation(false);
        return;
    }
    emit lastErrorChanged();
    sendPostRequest(payload);
}

void ApiClient::requestDispatch(const QVariantMap &fields)
{
    clearErrorInternal();
    const Validation validation = validateDispatch(fields);
    if (!validation.ok) {
        m_lastError = QStringLiteral("Check the highlighted fields.");
        m_lastErrorCode = QStringLiteral("invalid_input");
        m_errorDetails = validation.details;
        emit lastErrorChanged();
        emitOperation(false);
        return;
    }
    m_operation = Operation::Dispatch;
    m_errorKind = ErrorKind::Dispatch;
    m_lastDispatchSucceeded = false;
    emit dispatchResultChanged();
    if (!configReadyForWrite(ErrorKind::Dispatch)) return;
    QVariantMap payload = validation.payload;
    if (!tokenReadyFor(QStringLiteral("dispatch_request"), ErrorKind::Dispatch, payload)) {
        emit lastErrorChanged();
        emitOperation(false);
        return;
    }
    emit lastErrorChanged();
    sendDispatchRequest(payload);
}

void ApiClient::sendPostRequest(const QVariantMap &payload)
{
    if (!isAllowedEndpointPath(QStringLiteral("/api/posts"), QStringLiteral("POST"))) {
        setError(QStringLiteral("Could not reach the board. Nothing was saved."), QStringLiteral("endpoint_not_allowed"));
        emitOperation(false);
        return;
    }
    const QUrl url = buildEndpointUrl(serverOrigin(), QStringLiteral("/api/posts"), m_allowCleartext);
    if (url.isEmpty()) {
        setError(QStringLiteral("Could not reach the board. Nothing was saved."), QStringLiteral("endpoint_not_allowed"));
        emitOperation(false);
        return;
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Accept", "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    const QByteArray body = QJsonDocument::fromVariant(payload).toJson(QJsonDocument::Compact);
    setBusy(true);
    m_writeReply = m_network.post(request, body);
    connect(m_writeReply, &QNetworkReply::finished, this, &ApiClient::onWriteReply);
}

void ApiClient::sendDispatchRequest(const QVariantMap &payload)
{
    if (!isAllowedEndpointPath(QStringLiteral("/api/dispatch-requests"), QStringLiteral("POST"))) {
        setError(QStringLiteral("Could not send request. Try again."), QStringLiteral("endpoint_not_allowed"));
        emitOperation(false);
        return;
    }
    const QUrl url = buildEndpointUrl(serverOrigin(), QStringLiteral("/api/dispatch-requests"), m_allowCleartext);
    if (url.isEmpty()) {
        setError(QStringLiteral("Could not send request. Try again."), QStringLiteral("endpoint_not_allowed"));
        emitOperation(false);
        return;
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Accept", "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    const QByteArray body = QJsonDocument::fromVariant(payload).toJson(QJsonDocument::Compact);
    setBusy(true);
    m_writeReply = m_network.post(request, body);
    connect(m_writeReply, &QNetworkReply::finished, this, &ApiClient::onWriteReply);
}

void ApiClient::onWriteReply()
{
    QNetworkReply *reply = m_writeReply;
    m_writeReply = nullptr;
    if (!reply) return;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray bytes = reply->readAll();
    const bool networkError = reply->error() != QNetworkReply::NoError && status == 0;
    reply->deleteLater();
    setBusy(false);
    handleWriteError(status, bytes, networkError, m_errorKind);
}

void ApiClient::handleWriteError(int status, const QByteArray &body, bool networkError,
                                 ErrorKind kind)
{
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseError);
    const bool jsonOk = parseError.error == QJsonParseError::NoError && doc.isObject();
    const QJsonObject object = jsonOk ? doc.object() : QJsonObject();
    const bool success = !networkError && (status == 200 || status == 201) && jsonOk
        && object.value(QStringLiteral("ok")).toBool(false);

    if (success) {
        if (kind == ErrorKind::Post) {
            m_lastPostId = object.value(QStringLiteral("id")).toInt(0);
            m_lastManageToken = object.value(QStringLiteral("manageToken")).toString();
            m_lastManageUrl = object.value(QStringLiteral("manageUrl")).toString();
            if (m_lastPostId < 1 || m_lastManageUrl.isEmpty()) {
                setError(QStringLiteral("Could not save this load. Try again."),
                         QStringLiteral("invalid_response"));
                m_lastPostSucceeded = false;
                emit postResultChanged();
                emitOperation(false);
                return;
            }
            m_lastPostSucceeded = true;
            clearErrorInternal();
            emit lastErrorChanged();
            emit postResultChanged();
            emit postSucceeded(m_lastPostId, m_lastManageUrl);
            emitOperation(true);
            return;
        }
        m_lastDispatchId = object.value(QStringLiteral("id")).toInt(0);
        m_lastRequiredApprover = object.value(QStringLiteral("requiredApprover")).toString();
        m_lastRequestToken = object.value(QStringLiteral("requestToken")).toString();
        m_lastDispatchStatus = object.value(QStringLiteral("status")).toString();
        if (m_lastDispatchStatus.isEmpty()) m_lastDispatchStatus = QStringLiteral("submitted");
        m_lastDispatchSucceeded = true;
        clearErrorInternal();
        emit lastErrorChanged();
        emit dispatchResultChanged();
        emit dispatchSucceeded(m_lastDispatchId, m_lastRequiredApprover);
        emitOperation(true);
        return;
    }

    const QString errCode = object.value(QStringLiteral("error")).toString(
        object.value(QStringLiteral("code")).toString());
    const QString sendFail = kind == ErrorKind::Post
        ? QStringLiteral("Could not reach the board. Nothing was saved.")
        : QStringLiteral("Could not send request. Try again.");
    const QString saveFail = kind == ErrorKind::Post
        ? QStringLiteral("Could not save this load. Try again.")
        : QStringLiteral("Could not send request. Try again.");

    if (networkError) {
        setError(sendFail, QStringLiteral("network_error"));
        emitOperation(false);
        return;
    }
    if (status == 429 || errCode == QLatin1String("rate_limited")) {
        setError(QStringLiteral("Too many attempts. Wait a minute and try again."),
                 QStringLiteral("rate_limited"));
        emitOperation(false);
        return;
    }
    if (status == 409) {
        if (kind == ErrorKind::Post) {
            setError(QStringLiteral("This load is already posted."), QStringLiteral("duplicate_post"));
        } else {
            setError(saveFail, QStringLiteral("conflict"));
        }
        emitOperation(false);
        return;
    }
    if (status == 404) {
        if (kind == ErrorKind::Dispatch) {
            setError(QStringLiteral("This load is no longer open on the board."), QStringLiteral("not_found"));
        } else {
            setError(sendFail, QStringLiteral("not_found"));
        }
        emitOperation(false);
        return;
    }
    if (status == 400) {
        if (errCode == QLatin1String("human_check_failed")) {
            setError(QStringLiteral("Human check failed. Try again."), QStringLiteral("human_check_failed"));
            emitOperation(false);
            return;
        }
        if (errCode == QLatin1String("duplicate_post")) {
            setError(QStringLiteral("This load is already posted."), QStringLiteral("duplicate_post"));
            emitOperation(false);
            return;
        }
        QVariantList details;
        const QJsonArray serverDetails = object.value(QStringLiteral("details")).toArray();
        for (const QJsonValue &value : serverDetails) {
            if (!value.isObject()) continue;
            const QJsonObject detail = value.toObject();
            const QString field = canonicalField(detail.value(QStringLiteral("field")).toString(
                detail.value(QStringLiteral("path")).toString()));
            if (field.isEmpty()) continue;
            QVariantMap mapped;
            mapped.insert(QStringLiteral("field"), field);
            mapped.insert(QStringLiteral("message"), fieldCopy(field));
            details.append(mapped);
        }
        setError(QStringLiteral("Check the highlighted fields."), QStringLiteral("invalid_input"), details);
        emitOperation(false);
        return;
    }
    if (status >= 500) {
        setError(saveFail, QStringLiteral("server_error"));
        emitOperation(false);
        return;
    }
    if (status == 200 || status == 201) {
        setError(saveFail, QStringLiteral("invalid_response"));
        emitOperation(false);
        return;
    }
    setError(sendFail, QStringLiteral("http_error"));
    emitOperation(false);
}

void ApiClient::checkDispatchStatus(int id, const QString &requestToken)
{
    clearErrorInternal();
    emit lastErrorChanged();
    if (id < 1 || requestToken.trimmed().isEmpty()) {
        setError(QStringLiteral("Could not send request. Try again."), QStringLiteral("invalid_request"));
        emitOperation(false);
        return;
    }
    const QString path = QStringLiteral("/api/dispatch-requests/%1").arg(id);
    if (!isAllowedEndpointPath(path, QStringLiteral("GET"))) {
        setError(QStringLiteral("Could not send request. Try again."), QStringLiteral("endpoint_not_allowed"));
        emitOperation(false);
        return;
    }
    const QUrl url = buildEndpointUrl(serverOrigin(), path, m_allowCleartext);
    if (url.isEmpty()) {
        setError(QStringLiteral("Could not send request. Try again."), QStringLiteral("endpoint_not_allowed"));
        emitOperation(false);
        return;
    }
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("x-request-token", requestToken.trimmed().toUtf8());
    request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    m_lastStatusRequestId = id;
    setBusy(true);
    m_statusReply = m_network.get(request);
    connect(m_statusReply, &QNetworkReply::finished, this, &ApiClient::onStatusReply);
}

void ApiClient::onStatusReply()
{
    QNetworkReply *reply = m_statusReply;
    m_statusReply = nullptr;
    if (!reply) return;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray bytes = reply->readAll();
    const bool networkError = reply->error() != QNetworkReply::NoError && status == 0;
    reply->deleteLater();
    setBusy(false);
    if (networkError || status != 200) {
        setError(QStringLiteral("Could not send request. Try again."), QStringLiteral("status_error"));
        emitOperation(false);
        return;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()
        || !doc.object().value(QStringLiteral("ok")).toBool(false)) {
        setError(QStringLiteral("Could not send request. Try again."), QStringLiteral("status_error"));
        emitOperation(false);
        return;
    }
    m_lastDispatchStatus = doc.object().value(QStringLiteral("status")).toString();
    emit dispatchResultChanged();
    emit dispatchStatusFetched(m_lastDispatchStatus);
    emitOperation(true);
}
