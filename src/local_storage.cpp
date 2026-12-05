#include "local_storage.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QUuid>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace {
constexpr int kDirectoryFlags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
constexpr int kReadFlags = O_RDONLY | O_NOFOLLOW | O_CLOEXEC;
constexpr int kTempFlags = O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC;

class DirFd final {
public:
    DirFd() = default;
    explicit DirFd(int fd) : m_fd(fd) {}
    ~DirFd() { reset(); }
    DirFd(const DirFd &) = delete;
    DirFd &operator=(const DirFd &) = delete;
    DirFd(DirFd &&other) noexcept : m_fd(other.m_fd) { other.m_fd = -1; }
    DirFd &operator=(DirFd &&other) noexcept {
        if (this != &other) {
            reset();
            m_fd = other.m_fd;
            other.m_fd = -1;
        }
        return *this;
    }
    int get() const { return m_fd; }
    bool valid() const { return m_fd >= 0; }
    int release() {
        const int fd = m_fd;
        m_fd = -1;
        return fd;
    }
    void reset(int fd = -1) {
        if (m_fd >= 0) ::close(m_fd);
        m_fd = fd;
    }

private:
    int m_fd = -1;
};

void setError(QString *error, const QString &message) {
    if (error) *error = message;
}

QString errnoMessage(const QString &what) {
    return what + QStringLiteral(": ") + QString::fromLocal8Bit(std::strerror(errno));
}

bool splitPath(const QString &path, QString &parent, QString &name, QString *error) {
    QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (!clean.startsWith(QLatin1Char('/'))) {
        setError(error, QStringLiteral("path is not absolute"));
        return false;
    }
    const int slash = clean.lastIndexOf(QLatin1Char('/'));
    parent = slash <= 0 ? QStringLiteral("/") : clean.left(slash);
    name = clean.mid(slash + 1);
    if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..")) {
        setError(error, QStringLiteral("invalid target filename"));
        return false;
    }
    return true;
}

bool openParent(const QString &path, bool create, DirFd &parentFd,
                QString &name, QString *error) {
    QString parent;
    if (!splitPath(path, parent, name, error)) return false;

    DirFd current(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!current.valid()) {
        setError(error, errnoMessage(QStringLiteral("open root")));
        return false;
    }

    const QStringList parts = parent.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (int i = 0; i < parts.size(); ++i) {
        const QByteArray component = QFile::encodeName(parts.at(i));
        const bool finalComponent = i == parts.size() - 1;
        int next = ::openat(current.get(), component.constData(), kDirectoryFlags);
        bool created = false;
        if (next < 0 && errno == ENOENT && create) {
            if (::mkdirat(current.get(), component.constData(), 0700) < 0
                && errno != EEXIST) {
                setError(error, errnoMessage(QStringLiteral("mkdirat %1").arg(parts.at(i))));
                return false;
            }
            next = ::openat(current.get(), component.constData(), kDirectoryFlags);
            created = next >= 0;
        }
        if (next < 0) {
            setError(error, errnoMessage(QStringLiteral("openat %1").arg(parts.at(i))));
            return false;
        }

        struct stat st {};
        if (::fstat(next, &st) != 0 || !S_ISDIR(st.st_mode)) {
            const int saved = errno;
            ::close(next);
            errno = saved;
            setError(error, errnoMessage(QStringLiteral("fstat directory %1").arg(parts.at(i))));
            return false;
        }
        if ((created || finalComponent) && st.st_uid != ::geteuid()) {
            ::close(next);
            setError(error, QStringLiteral("directory is not owned by the current user"));
            return false;
        }
        if (created || finalComponent) {
            if (::fchmod(next, 0700) != 0) {
                const int saved = errno;
                ::close(next);
                errno = saved;
                setError(error, errnoMessage(QStringLiteral("fchmod directory %1").arg(parts.at(i))));
                return false;
            }
        }
        current.reset(next);
    }

    parentFd = std::move(current);
    return true;
}

bool rejectUnsafeTarget(int dirfd, const QByteArray &name, QString *error) {
    struct stat st {};
    if (::fstatat(dirfd, name.constData(), &st, AT_SYMLINK_NOFOLLOW) == 0) {
        if (S_ISLNK(st.st_mode)) {
            setError(error, QStringLiteral("target may not be a symlink"));
            return false;
        }
        if (!S_ISREG(st.st_mode)) {
            setError(error, QStringLiteral("target is not a regular file"));
            return false;
        }
        return true;
    }
    if (errno == ENOENT) return true;
    setError(error, errnoMessage(QStringLiteral("fstatat target")));
    return false;
}

QString nextTempName() {
    static std::atomic<quint64> counter{0};
    return QStringLiteral(".tlc-tmp-%1-%2-%3")
        .arg(static_cast<qulonglong>(::getpid()))
        .arg(counter.fetch_add(1, std::memory_order_relaxed))
        .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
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

    DirFd parent;
    QString name;
    if (!openParent(path, false, parent, name, error)) {
        // A missing parent is a normal cache/saved-file miss, not corruption.
        if (error && error->contains(QStringLiteral("No such file"))) error->clear();
        return false;
    }

    const QByteArray encodedName = QFile::encodeName(name);
    const int fd = ::openat(parent.get(), encodedName.constData(), kReadFlags);
    if (fd < 0) {
        if (errno == ENOENT) {
            if (exists) *exists = false;
            return true;
        }
        setError(error, errnoMessage(QStringLiteral("openat target")));
        return false;
    }
    if (exists) *exists = true;

    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        const int saved = errno;
        ::close(fd);
        errno = saved;
        setError(error, errnoMessage(QStringLiteral("fstat target")));
        return false;
    }
    if (st.st_size > maxBytes) {
        ::close(fd);
        setError(error, QStringLiteral("file exceeds size cap"));
        return false;
    }

    QByteArray buffer;
    buffer.reserve(static_cast<int>(qMin<qint64>(st.st_size, maxBytes)));
    qint64 total = 0;
    while (total < maxBytes) {
        const qint64 remaining = maxBytes + 1 - total;
        char chunk[64 * 1024];
        const ssize_t got = ::read(fd, chunk, static_cast<size_t>(qMin<qint64>(remaining, sizeof(chunk))));
        if (got < 0) {
            if (errno == EINTR) continue;
            const int saved = errno;
            ::close(fd);
            errno = saved;
            setError(error, errnoMessage(QStringLiteral("read target")));
            return false;
        }
        if (got == 0) break;
        if (total + got > maxBytes) {
            ::close(fd);
            setError(error, QStringLiteral("file exceeds size cap"));
            return false;
        }
        buffer.append(chunk, static_cast<int>(got));
        total += got;
    }
    ::close(fd);
    out = buffer;
    return true;
}

bool LocalStorage::writeFileAtomic(const QString &path, const QByteArray &bytes,
                                   QString *error, TempObserver tempObserver) {
    DirFd parent;
    QString name;
    if (!openParent(path, true, parent, name, error)) return false;

    const QByteArray encodedName = QFile::encodeName(name);
    if (!rejectUnsafeTarget(parent.get(), encodedName, error)) return false;

    const QString tempName = nextTempName();
    const QByteArray encodedTemp = QFile::encodeName(tempName);
    int fd = ::openat(parent.get(), encodedTemp.constData(), kTempFlags, 0600);
    if (fd < 0) {
        setError(error, errnoMessage(QStringLiteral("openat temp")));
        return false;
    }

    bool success = false;
    auto cleanup = [&]() {
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
        ::unlinkat(parent.get(), encodedTemp.constData(), 0);
    };

    if (::fchmod(fd, 0600) != 0) {
        setError(error, errnoMessage(QStringLiteral("fchmod temp")));
        cleanup();
        return false;
    }

    qint64 written = 0;
    while (written < bytes.size()) {
        const ssize_t n = ::write(fd, bytes.constData() + written,
                                  static_cast<size_t>(bytes.size() - written));
        if (n < 0) {
            if (errno == EINTR) continue;
            setError(error, errnoMessage(QStringLiteral("write temp")));
            cleanup();
            return false;
        }
        if (n == 0) {
            setError(error, QStringLiteral("short write to temp file"));
            cleanup();
            return false;
        }
        written += n;
    }
    if (::fsync(fd) != 0) {
        setError(error, errnoMessage(QStringLiteral("fsync temp")));
        cleanup();
        return false;
    }
    if (::close(fd) != 0) {
        fd = -1;
        setError(error, errnoMessage(QStringLiteral("close temp")));
        cleanup();
        return false;
    }
    fd = -1;

    if (tempObserver) {
        tempObserver(QFileInfo(path).absolutePath() + QLatin1Char('/') + tempName);
    }

    if (!rejectUnsafeTarget(parent.get(), encodedName, error)) {
        cleanup();
        return false;
    }
    if (::renameat(parent.get(), encodedTemp.constData(),
                   parent.get(), encodedName.constData()) != 0) {
        setError(error, errnoMessage(QStringLiteral("renameat target")));
        cleanup();
        return false;
    }
    success = true;
    if (::fsync(parent.get()) != 0) {
        setError(error, errnoMessage(QStringLiteral("fsync parent")));
        success = false;
    }
    return success;
}
