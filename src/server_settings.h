#pragma once

#include <QRegularExpression>
#include <QSettings>
#include <QString>
#include <QUrl>

/**
 * Origin-only server settings shared by every Linux network request.
 *
 * The default is the official HTTPS service. Cleartext is accepted only when
 * the caller explicitly enables it (tests/local debug), and only for loopback.
 */
namespace ServerSettings {
inline constexpr const char *kDefault = "https://tlcloads.com";
inline constexpr const char *kKey = "server/baseUrl";

inline QString normalize(const QString &raw, bool allowCleartext = false)
{
    const QString input = raw.trimmed();
    if (input.isEmpty() || input.size() > 2048) return {};
    for (const QChar c : input) {
        if (c.isSpace() || c.category() == QChar::Other_Control) return {};
    }

    // QUrl normalises a zero-padded port; reject it before parsing.
    static const QRegularExpression zeroPort(QStringLiteral("://(?:\\[[^]]+\\]|[^/?#:]+):0[0-9]"));
    if (zeroPort.match(input).hasMatch()) return {};

    const QUrl url(input, QUrl::StrictMode);
    if (!url.isValid()) return {};
    const QString scheme = url.scheme().toLower();
    QString host = url.host().toLower();
    if (host.startsWith('[') && host.endsWith(']'))
        host = host.mid(1, host.size() - 2);
    if (host.isEmpty() || host.startsWith('.') || host.endsWith('.') || host.contains(".."))
        return {};
    if (!url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment()) return {};
    const QString path = url.path();
    if (!path.isEmpty() && path != QStringLiteral("/")) return {};

    const int port = url.port();
    if (port != -1 && (port < 1 || port > 65535)) return {};
    if (!host.contains(':')) {
        const QString authority = url.authority();
        const int colon = authority.lastIndexOf(':');
        if (colon >= 0) {
            const QString portText = authority.mid(colon + 1);
            if (portText.isEmpty() || !portText.toUInt()) return {};
            if (portText.startsWith('0')) return {};
        }
    }

    const bool localHttp = (host == "localhost" || host == "127.0.0.1" || host == "::1");
    if (scheme == "https") {
        // accepted
    } else if (scheme == "http" && allowCleartext && localHttp) {
        // debug/local only
    } else {
        return {};
    }

    const QString hostOut = host.contains(':') ? QStringLiteral("[%1]").arg(host) : host;
    const int defaultPort = scheme == "https" ? 443 : 80;
    const QString portOut = (port == -1 || port == defaultPort)
                                ? QString()
                                : QStringLiteral(":%1").arg(port);
    return scheme + QStringLiteral("://") + hostOut + portOut;
}

inline bool isValid(const QString &raw, bool allowCleartext = false)
{
    return !normalize(raw, allowCleartext).isEmpty();
}

inline QString load()
{
    QSettings settings;
    const QString raw = settings.value(QString::fromLatin1(kKey), QString::fromLatin1(kDefault)).toString();
    const QString clean = normalize(raw, false);
    return clean.isEmpty() ? QString::fromLatin1(kDefault) : clean;
}

inline bool save(const QString &raw)
{
    const QString clean = normalize(raw, false);
    if (clean.isEmpty()) return false;
    QSettings settings;
    settings.setValue(QString::fromLatin1(kKey), clean);
    return true;
}

inline void reset()
{
    QSettings settings;
    settings.remove(QString::fromLatin1(kKey));
}

inline QString versionUrl(const QString &raw, bool allowCleartext = false)
{
    const QString clean = normalize(raw, allowCleartext);
    return clean.isEmpty() ? QString() : clean + QStringLiteral("/app/version.json");
}
} // namespace ServerSettings
