#include "safer_lookup.h"

#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

namespace {
QString textValue(const QVariantMap &load, const char *key) {
    return load.value(QString::fromLatin1(key)).toString();
}

QString digits(const QString &value) {
    QString out;
    out.reserve(value.size());
    for (const QChar ch : value) {
        if (ch.isDigit()) out.append(ch);
    }
    return out;
}

QString encode(const QString &value) {
    return QString::fromLatin1(QUrl::toPercentEncoding(value));
}
} // namespace

namespace SaferLookup {

QString url(const QVariantMap &load) {
    const QString dot = digits(textValue(load, "dot").isEmpty()
                                   ? textValue(load, "brokerDot")
                                   : textValue(load, "dot"));
    if (!dot.isEmpty()) {
        return QStringLiteral("https://safer.fmcsa.dot.gov/query.asp"
                              "?searchtype=ANY&query_type=queryCarrierSnapshot"
                              "&query_param=DOT_NBR&query_string=%1").arg(dot);
    }
    const QString mc = digits(textValue(load, "mc").isEmpty()
                                  ? textValue(load, "brokerMc")
                                  : textValue(load, "mc"));
    if (!mc.isEmpty()) {
        return QStringLiteral("https://safer.fmcsa.dot.gov/query.asp"
                              "?searchtype=ANY&query_type=queryCarrierSnapshot"
                              "&query_param=MC_MX&query_string=%1").arg(mc);
    }

    const QStringList candidates{
        textValue(load, "originPoster"),
        textValue(load, "company"),
        textValue(load, "boardPoster"),
    };
    for (const QString &candidate : candidates) {
        const QString cleaned = cleanName(candidate);
        if (!cleaned.isEmpty()) {
            return QStringLiteral("https://safer.fmcsa.dot.gov/query.asp"
                                  "?searchtype=ANY&query_type=queryCarrierSnapshot"
                                  "&query_param=NAME&query_string=%1").arg(encode(cleaned));
        }
    }
    return QString::fromLatin1(kGeneric);
}

QString cleanName(const QString &value) {
    QString cleaned = value;
    cleaned.remove(QRegularExpression(QStringLiteral("\\([^)]*\\)")));
    cleaned.remove(QRegularExpression(
        QStringLiteral("(?i)\\b(?:l\\.?\\s*l\\.?\\s*c\\.?|llc|inc|incorporated|corp|corporation|co|company)\\.?\\s*$")));
    cleaned.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9 &.'-]")), QStringLiteral(" "));
    cleaned.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    return cleaned.trimmed().left(120);
}

bool allowed(const QUrl &url) {
    return url.isValid()
        && url.scheme() == QLatin1String("https")
        && url.host() == QLatin1String(kHost)
        && url.userInfo().isEmpty()
        && url.port() == -1;
}

} // namespace SaferLookup
