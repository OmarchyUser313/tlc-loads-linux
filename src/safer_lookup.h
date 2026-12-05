#pragma once

#include <QString>
#include <QUrl>
#include <QVariantMap>

/** Builds the site's SAFER query URL; never scrapes or calls an API. */
namespace SaferLookup {
inline constexpr const char *kGeneric = "https://safer.fmcsa.dot.gov/CompanySnapshot.aspx";
inline constexpr const char *kHost = "safer.fmcsa.dot.gov";

QString url(const QVariantMap &load);
QString cleanName(const QString &value);
bool allowed(const QUrl &url);
} // namespace SaferLookup
