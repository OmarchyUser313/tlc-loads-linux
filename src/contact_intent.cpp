#include "contact_intent.h"

#include <QRegularExpression>

QString ContactIntent::telUri(const QString &phone) {
    QString digits;
    for (const QChar ch : phone) {
        if (ch.isDigit()) digits.append(ch);
        else if (!ch.isSpace() && ch != QLatin1Char('-') && ch != QLatin1Char('.')
                 && ch != QLatin1Char('(') && ch != QLatin1Char(')')
                 && ch != QLatin1Char('+')) {
            return {};
        }
    }
    if (digits.size() < 7 || digits.size() > 15) return {};
    return QStringLiteral("tel:") + digits;
}

QString ContactIntent::mailtoUri(const QString &email) {
    const QString value = email.trimmed();
    if (value.isEmpty() || value.size() > 254) return {};
    static const QRegularExpression pattern(
        QStringLiteral("^[A-Za-z0-9.!#$%&'*+/=?^_`{|}~-]+@"
                       "[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?"
                       "(?:\\.[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?)+$"));
    if (!pattern.match(value).hasMatch()) return {};
    return QStringLiteral("mailto:") + value;
}
