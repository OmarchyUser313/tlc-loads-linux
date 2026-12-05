#pragma once

#include <QString>

/** A9 desktop intent validation: exactly tel:<digits> or mailto:<email>. */
class ContactIntent final {
public:
    static QString telUri(const QString &phone);
    static QString mailtoUri(const QString &email);
};
