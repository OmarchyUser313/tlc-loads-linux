#pragma once

#include <QString>

/** Strict allowlist for the one external funding link. */
namespace ApprovedLinks {
inline constexpr const char *kFactoringHost = "app.calocapital.io";
inline constexpr const char *kFactoringFragment = "/funding";

QString factoring(const QString &url);
bool factoringAllowed(const QString &url);
} // namespace ApprovedLinks
