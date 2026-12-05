#include "local_storage.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringList>

#include <windows.h>

#include <vector>

namespace {

void setError(QString *error, const QString &message) {
    if (error) *error = message;
}

QString win32Error(const QString &what, DWORD code) {
    return QStringLiteral("%1 (Win32 error %2)").arg(what).arg(static_cast<qulonglong>(code));
}

bool isMissingError(DWORD code) {
    return code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND;
}

QString finalPathForHandle(HANDLE handle, QString *error) {
    std::vector<wchar_t> buffer(32768);
    const DWORD length = GetFinalPathNameByHandleW(
        handle, buffer.data(), static_cast<DWORD>(buffer.size()),
        FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (length == 0 || length >= buffer.size()) {
        const DWORD code = GetLastError();
        setError(error, win32Error(QStringLiteral("GetFinalPathNameByHandleW"), code));
        return {};
    }
    QString final = QString::fromWCharArray(buffer.data(), static_cast<int>(length));
    if (final.startsWith(QStringLiteral("\\\\?\\UNC\\"))) {
        final = QStringLiteral("\\\\") + final.mid(8);
    } else if (final.startsWith(QStringLiteral("\\\\?\\"))) {
        final = final.mid(4);
    }
    return QDir::cleanPath(final);
}

enum class ComponentState { Ok, Missing, Failed };

/**
 * Opens one path component with FILE_FLAG_OPEN_REPARSE_POINT and validates it
 * by handle. INVALID_FILE_ATTRIBUTES is only tolerated when GetLastError() is
 * a genuine file/path-not-found result; access denied and all other errors are
 * hard failures.
 */
ComponentState checkComponent(const QString &path, bool directory, QString *error) {
    const QString native = QDir::toNativeSeparators(path);
    const DWORD attributes = GetFileAttributesW(
        reinterpret_cast<LPCWSTR>(native.utf16()));
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD code = GetLastError();
        if (isMissingError(code)) return ComponentState::Missing;
        setError(error, win32Error(QStringLiteral("GetFileAttributesW %1").arg(path), code));
        return ComponentState::Failed;
    }
    if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        setError(error, QStringLiteral("path contains a reparse point: %1").arg(path));
        return ComponentState::Failed;
    }

    HANDLE handle = CreateFileW(
        reinterpret_cast<LPCWSTR>(native.utf16()), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        if (isMissingError(code)) return ComponentState::Missing;
        setError(error, win32Error(QStringLiteral("CreateFileW %1").arg(path), code));
        return ComponentState::Failed;
    }

    BY_HANDLE_FILE_INFORMATION information{};
    if (!GetFileInformationByHandle(handle, &information)) {
        const DWORD code = GetLastError();
        CloseHandle(handle);
        setError(error, win32Error(QStringLiteral("GetFileInformationByHandle %1").arg(path), code));
        return ComponentState::Failed;
    }
    const bool isDirectory = (information.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if ((information.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        CloseHandle(handle);
        setError(error, QStringLiteral("path handle is a reparse point: %1").arg(path));
        return ComponentState::Failed;
    }
    if (directory != isDirectory) {
        CloseHandle(handle);
        setError(error, QStringLiteral("unexpected file type at %1").arg(path));
        return ComponentState::Failed;
    }

    const QString finalPath = finalPathForHandle(handle, error);
    CloseHandle(handle);
    if (finalPath.isEmpty()) return ComponentState::Failed;
    const QString expected = QDir::cleanPath(path);
    if (finalPath.compare(expected, Qt::CaseInsensitive) != 0) {
        setError(error, QStringLiteral("path changed while checking: %1 resolved to %2")
                            .arg(expected, finalPath));
        return ComponentState::Failed;
    }
    return ComponentState::Ok;
}

bool deriveRootPrefix(const QString &clean, QString &root, QString *error) {
    root.clear();
    if (clean.startsWith(QStringLiteral("//?/")) || clean.startsWith(QStringLiteral("//./"))) {
        setError(error, QStringLiteral("extended-length or device path is not supported"));
        return false;
    }
    if (clean.size() >= 3 && clean.at(0).isLetter()
        && clean.at(1) == QLatin1Char(':')
        && (clean.at(2) == QLatin1Char('/') || clean.at(2) == QLatin1Char('\\'))) {
        root = clean.left(3);
        root[2] = QLatin1Char('/');
        return true;
    }
    if (clean.startsWith(QStringLiteral("//"))) {
        const int shareEnd = clean.indexOf(QLatin1Char('/'), 2);
        if (shareEnd <= 2) {
            setError(error, QStringLiteral("cannot derive UNC share root"));
            return false;
        }
        const int next = clean.indexOf(QLatin1Char('/'), shareEnd + 1);
        root = next < 0 ? clean + QLatin1Char('/') : clean.left(next + 1);
        return true;
    }
    setError(error, QStringLiteral("cannot derive an absolute Windows root"));
    return false;
}

bool hasReparsePoint(const QString &path, QString *error) {
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (clean.isEmpty() || !QDir::isAbsolutePath(clean)) {
        setError(error, QStringLiteral("path is not absolute"));
        return true;
    }
    QString root;
    if (!deriveRootPrefix(clean, root, error)) return true;
    if (root.isEmpty() || !clean.startsWith(root, Qt::CaseInsensitive)) {
        setError(error, QStringLiteral("path does not start with its derived root"));
        return true;
    }
    const QStringList parts = clean.mid(root.size()).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QString current = root;
    if (parts.isEmpty()) {
        if (checkComponent(current, true, error) == ComponentState::Failed) return true;
        return false;
    }
    if (checkComponent(current, true, error) == ComponentState::Failed) return true;

    for (int i = 0; i < parts.size(); ++i) {
        current = QDir(current).filePath(parts.at(i));
        const bool directory = i < parts.size() - 1;
        const ComponentState state = checkComponent(current, directory, error);
        if (state == ComponentState::Failed) return true;
        if (state == ComponentState::Missing) return false;
    }
    return false;
}

} // namespace

bool LocalStorage::readFile(const QString &path, qint64 maxBytes, QByteArray &out,
                            bool *exists, QString *error) {
    if (exists) *exists = false;
    out.clear();
    if (maxBytes < 0) {
        setError(error, QStringLiteral("invalid byte cap"));
        return false;
    }
    if (hasReparsePoint(path, error)) return false;

    QFile file(path);
    if (!file.exists()) {
        if (exists) *exists = false;
        return true;
    }
    if (exists) *exists = true;
    if (file.size() > maxBytes) {
        setError(error, QStringLiteral("file exceeds size cap"));
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("open failed: %1").arg(file.errorString()));
        return false;
    }
    out = file.read(maxBytes + 1);
    if (out.size() > maxBytes) {
        out.clear();
        setError(error, QStringLiteral("file exceeds size cap"));
        return false;
    }
    return true;
}

bool LocalStorage::writeFileAtomic(const QString &path, const QByteArray &bytes,
                                   QString *error, TempObserver tempObserver) {
    if (hasReparsePoint(path, error)) return false;
    const QFileInfo target(path);
    if (!QDir().mkpath(target.absolutePath())) {
        setError(error, QStringLiteral("cannot create parent directory"));
        return false;
    }
    // Re-check after mkpath as well as immediately before QSaveFile opens the
    // target; the handle-based component checks close TOCTOU windows as far as
    // the Windows APIs allow without replacing QSaveFile's atomic commit.
    if (hasReparsePoint(path, error)) return false;

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("open failed: %1").arg(file.errorString()));
        return false;
    }
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (tempObserver) tempObserver(file.fileName());
    if (file.write(bytes) != bytes.size()) {
        setError(error, QStringLiteral("write failed: %1").arg(file.errorString()));
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        setError(error, QStringLiteral("commit failed: %1").arg(file.errorString()));
        return false;
    }
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}
