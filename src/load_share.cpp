#include "load_share.h"

#include <QRegularExpression>

namespace {
constexpr int kMaxField = 120;
constexpr int kMaxRateNote = 80;

const QRegularExpression &controlExpression() {
    static const QRegularExpression expression(QStringLiteral("[\\x{0000}-\\x{001F}\\x{007F}]+"));
    return expression;
}

const QRegularExpression &whitespaceExpression() {
    static const QRegularExpression expression(QStringLiteral("\\s+"));
    return expression;
}

const QRegularExpression &prohibitedExpression() {
    static const QRegularExpression expression(
        QStringLiteral(
            "(?i)\\bllc\\b|l\\.l\\.c\\.|\\bbroker(?:s|age|ed|ing)?\\b|"
            "\\bpromis(?:e|es|ed|ing)\\b|\\bguarante(?:e|es|ed|ing)\\b|"
            "\\bescrow[\\s-]+(?:is[\\s-]+)?live\\b|\\blive[\\s-]+escrow\\b|"
            "\\bfunds[\\s-]+held\\b|\\bfirst[\\s-]+load(?:[\\s-]+free)?\\b"));
    return expression;
}
} // namespace

QString LoadShare::oneLine(const QString &value, int maxLength) {
    QString cleaned = value;
    cleaned.replace(controlExpression(), QStringLiteral(" "));
    cleaned.replace(whitespaceExpression(), QStringLiteral(" "));
    cleaned = cleaned.trimmed();
    if (maxLength < 0 || cleaned.size() <= maxLength) return cleaned;
    return cleaned.left(maxLength);
}

bool LoadShare::isProhibited(const QString &value) {
    return prohibitedExpression().match(value).hasMatch();
}

QString LoadShare::safeField(const QString &value, int maxLength, const QString &fallback) {
    const QString cleaned = oneLine(value, maxLength);
    return cleaned.isEmpty() || isProhibited(cleaned) ? fallback : cleaned;
}

QString LoadShare::rateText(const QVariantMap &load) {
    const int rate = load.value(QStringLiteral("rate")).toInt();
    if (rate > 0) return QStringLiteral("$%1 posted").arg(rate);
    const QString cleaned = oneLine(load.value(QStringLiteral("rateNote")).toString(), kMaxRateNote);
    return cleaned.isEmpty() || isProhibited(cleaned)
        ? QStringLiteral("Rate not shown")
        : cleaned;
}

QString LoadShare::text(const QVariantMap &load) {
    QString result;
    result += safeField(
        load.value(QStringLiteral("origin")).toString() + QStringLiteral(" → ")
            + load.value(QStringLiteral("dest")).toString(),
        kMaxField, QStringLiteral("Lane not shown"));
    result += QLatin1Char('\n');
    result += safeField(load.value(QStringLiteral("equip")).toString(), 40,
                        QStringLiteral("Equipment not shown"));

    const QString pickup = safeField(load.value(QStringLiteral("pickup")).toString(), 40, QString());
    if (!pickup.isEmpty()) result += QStringLiteral(" · Pickup ") + pickup;

    const QVariant milesValue = load.value(QStringLiteral("miles"));
    if (!milesValue.isNull()) {
        const int miles = milesValue.toInt();
        if (miles > 0) result += QStringLiteral(" · %1 mi").arg(miles);
    }

    result += QStringLiteral(" · ") + rateText(load);
    return result;
}
