#include "saved_store.h"

#include "local_storage.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QStandardPaths>

#include <cmath>
#include <limits>

namespace {
constexpr qint64 kMaxSavedFileBytes = 1024 * 1024;
}

SavedStore::SavedStore(const QString &path)
    : m_path(path.isEmpty() ? defaultPath() : path) {
}

QString SavedStore::defaultPath() {
    const QString override = qEnvironmentVariable("TLC_STATE_DIR");
    if (!override.isEmpty()) {
        return QDir(override).filePath(QStringLiteral("saved.json"));
    }
#ifdef Q_OS_WIN
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/AppData/Local/tlc-loads");
#else
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation);
    }
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/.local/state");
#endif
#ifdef Q_OS_WIN
    return QDir(base).filePath(QStringLiteral("saved.json"));
#else
    return QDir(base).filePath(QStringLiteral("tlc-loads/saved.json"));
#endif
}

QList<int> SavedStore::bounded(const QList<int> &ids) {
    QList<int> out;
    out.reserve(qMin(ids.size(), MaxSaved));
    for (int id : ids) {
        if (id <= 0 || out.contains(id)) continue;
        out.append(id);
        while (out.size() > MaxSaved) out.removeFirst();
    }
    return out;
}

QList<int> SavedStore::idsFromJson(const QJsonArray &array) {
    QList<int> ids;
    for (const QJsonValue &value : array) {
        if (!value.isDouble()) continue;
        const double number = value.toDouble();
        if (!std::isfinite(number) || std::floor(number) != number) continue;
        if (number < 1.0 || number > static_cast<double>(std::numeric_limits<int>::max())) {
            continue;
        }
        const int id = static_cast<int>(number);
        if (!ids.contains(id)) ids.append(id);
    }
    return bounded(ids);
}

bool SavedStore::load(QList<int> &ids) const {
    ids.clear();
    QByteArray bytes;
    bool exists = false;
    QString error;
    if (!LocalStorage::readFile(m_path, kMaxSavedFileBytes, bytes, &exists, &error)) {
        // No parent directory yet is a normal first-run miss.
        return error.isEmpty();
    }
    if (!exists) return true;
    if (bytes.isEmpty() || bytes.size() > kMaxSavedFileBytes) return false;

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) return false;
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("version")).toInt() != 1) return false;
    ids = idsFromJson(root.value(QStringLiteral("ids")).toArray());
    return true;
}

bool SavedStore::save(const QList<int> &ids) const {
    const QList<int> boundedIds = bounded(ids);
    QJsonArray array;
    for (int id : boundedIds) array.append(id);

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("ids"), array);

    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    return LocalStorage::writeFileAtomic(m_path, bytes);
}

bool SavedStore::add(int id, QList<int> &ids) const {
    if (id <= 0) return false;
    QList<int> next = bounded(ids);
    if (!next.contains(id)) next.append(id);
    next = bounded(next);
    if (!save(next)) return false;
    ids = next;
    return true;
}

bool SavedStore::remove(int id, QList<int> &ids) const {
    QList<int> next = bounded(ids);
    next.removeAll(id);
    if (!save(next)) return false;
    ids = next;
    return true;
}
