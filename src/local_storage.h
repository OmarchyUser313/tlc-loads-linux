#pragma once

#include <QByteArray>
#include <QString>

#include <functional>

/**
 * Local storage: POSIX directory-fd hardening on Linux; Win32
 * reparse-point rejection + QSaveFile atomic replace on Windows.
 *
 * Every path component is opened with O_NOFOLLOW and checked as an owned
 * directory. Reads use openat(O_NOFOLLOW) + fstat(S_ISREG). Writes use an
 * O_EXCL temp file created 0600, fchmod before writing, fsync, renameat, and
 * directory fsync. There is no post-rename chmod.
 *
 * This is same-user hardening: it closes symlink swaps between the old
 * check-then-open steps, but a same-uid process with write access to the
 * directory can still create files there.
 */
namespace LocalStorage {
using TempObserver = std::function<void(const QString &tempPath)>;

bool readFile(const QString &path, qint64 maxBytes, QByteArray &out,
              bool *exists = nullptr, QString *error = nullptr);

bool writeFileAtomic(const QString &path, const QByteArray &bytes,
                     QString *error = nullptr, TempObserver tempObserver = {});
} // namespace LocalStorage
