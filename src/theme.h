#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QMap>
#include <QObject>
#include <QString>

class Theme final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor background READ background NOTIFY paletteChanged)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY paletteChanged)
    Q_PROPERTY(QColor accent READ accent NOTIFY paletteChanged)
    Q_PROPERTY(QColor muted READ muted NOTIFY paletteChanged)
    Q_PROPERTY(QColor surface READ surface NOTIFY paletteChanged)
    Q_PROPERTY(QColor surfaceAlt READ surfaceAlt NOTIFY paletteChanged)
    Q_PROPERTY(QColor border READ border NOTIFY paletteChanged)
    Q_PROPERTY(QColor danger READ danger NOTIFY paletteChanged)
    Q_PROPERTY(QColor warning READ warning NOTIFY paletteChanged)
    Q_PROPERTY(QColor success READ success NOTIFY paletteChanged)
    Q_PROPERTY(QString mode READ mode NOTIFY paletteChanged)

public:
    explicit Theme(QObject *parent = nullptr);

    QColor background() const { return m_background; }
    QColor foreground() const { return m_foreground; }
    QColor accent() const { return m_accent; }
    QColor muted() const { return m_muted; }
    QColor surface() const { return m_surface; }
    QColor surfaceAlt() const { return m_surfaceAlt; }
    QColor border() const { return m_border; }
    QColor danger() const { return m_danger; }
    QColor warning() const { return m_warning; }
    QColor success() const { return m_success; }
    QString mode() const { return m_mode; }

    Q_INVOKABLE void reload();

    static QMap<QString, QColor> parseToml(const QString &text);
    static QMap<QString, QColor> fallbackPalette();

signals:
    void paletteChanged();

private:
    void applyPalette(const QMap<QString, QColor> &palette);
    void rebuildWatcher();

    QFileSystemWatcher m_watcher;
    QString m_themePath;
    QString m_themeDir;
    QString m_currentDir;

    QColor m_background;
    QColor m_foreground;
    QColor m_accent;
    QColor m_muted;
    QColor m_surface;
    QColor m_surfaceAlt;
    QColor m_border;
    QColor m_danger;
    QColor m_warning;
    QColor m_success;
    QString m_mode = QStringLiteral("dark");
};
