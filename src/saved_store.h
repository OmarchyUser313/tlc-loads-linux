#pragma once

#include <QJsonArray>
#include <QList>
#include <QString>

/** Local-only saved load IDs, ordered oldest to newest with a 100-ID cap. */
class SavedStore final {
public:
    static constexpr int MaxSaved = 100;

    explicit SavedStore(const QString &path = QString());

    QString path() const { return m_path; }
    bool load(QList<int> &ids) const;
    bool save(const QList<int> &ids) const;
    bool add(int id, QList<int> &ids) const;
    bool remove(int id, QList<int> &ids) const;

    static QString defaultPath();
    static QList<int> bounded(const QList<int> &ids);

private:
    static QList<int> idsFromJson(const QJsonArray &array);

    QString m_path;
};
