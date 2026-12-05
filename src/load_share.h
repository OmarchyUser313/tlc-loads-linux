#pragma once

#include <QVariantMap>
#include <QString>

/**
 * Plain factual load summary. No company, contact, notes, or rate promise.
 * Mirrors the Android v0.2.2 LoadShare formatter.
 */
class LoadShare final {
public:
    static QString text(const QVariantMap &load);
    static QString rateText(const QVariantMap &load);
    static bool isProhibited(const QString &value);
    static QString oneLine(const QString &value, int maxLength);

private:
    static QString safeField(const QString &value, int maxLength, const QString &fallback);
};
