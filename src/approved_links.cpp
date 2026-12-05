#include "approved_links.h"

#include <QUrl>

namespace ApprovedLinks {

QString factoring(const QString &url) {
    const QString raw = url.trimmed();
    if (raw.isEmpty()) return {};
    const QUrl parsed(raw, QUrl::StrictMode);
    if (!parsed.isValid()) return {};
    if (parsed.scheme() != QLatin1String("https")) return {};
    if (parsed.host() != QLatin1String(kFactoringHost)) return {};
    if (!parsed.userInfo().isEmpty()) return {};
    if (parsed.port() != -1) return {};
    if (!parsed.query().isEmpty()) return {};
    if (parsed.path() != QString() && parsed.path() != QLatin1String("/")) return {};
    if (parsed.fragment() != QLatin1String(kFactoringFragment)) return {};
    return raw;
}

bool factoringAllowed(const QString &url) {
    return !factoring(url).isEmpty();
}

} // namespace ApprovedLinks
