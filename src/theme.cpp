#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

Theme::Theme(QObject *parent)
    : QObject(parent) {
#ifdef Q_OS_WIN
    // Windows uses the deterministic fallback palette; Omarchy's TOML is Linux-only.
    applyPalette(fallbackPalette());
    return;
#endif
    const QString stateHome = qEnvironmentVariable("XDG_STATE_HOME");
    const QString base = stateHome.isEmpty()
        ? QDir::homePath() + QStringLiteral("/.local/state")
        : stateHome;
    m_themePath = QDir(base).filePath(QStringLiteral("omarchy/current/theme/colors.toml"));
    m_themeDir = QFileInfo(m_themePath).absolutePath();
    m_currentDir = QFileInfo(m_themeDir).absolutePath();

    applyPalette(fallbackPalette());
    reload();
    connect(&m_watcher, &QFileSystemWatcher::fileChanged,
            this, [this](const QString &) { reload(); rebuildWatcher(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
            this, [this](const QString &) { reload(); rebuildWatcher(); });
    rebuildWatcher();
}

void Theme::rebuildWatcher() {
    if (!m_watcher.files().isEmpty() || !m_watcher.directories().isEmpty()) {
        const QStringList files = m_watcher.files();
        if (!files.isEmpty()) m_watcher.removePaths(files);
        const QStringList dirs = m_watcher.directories();
        if (!dirs.isEmpty()) m_watcher.removePaths(dirs);
    }
    if (QFileInfo::exists(m_themePath)) m_watcher.addPath(m_themePath);
    if (QFileInfo::exists(m_themeDir)) m_watcher.addPath(m_themeDir);
    if (QFileInfo::exists(m_currentDir)) m_watcher.addPath(m_currentDir);
}

QMap<QString, QColor> Theme::fallbackPalette() {
    return {
        {QStringLiteral("background"), QColor(QStringLiteral("#0b0f12"))},
        {QStringLiteral("foreground"), QColor(QStringLiteral("#e6edf3"))},
        {QStringLiteral("accent"), QColor(QStringLiteral("#f7931a"))},
        {QStringLiteral("muted"), QColor(QStringLiteral("#8b98a5"))},
        {QStringLiteral("surface"), QColor(QStringLiteral("#141a1f"))},
        {QStringLiteral("surfaceAlt"), QColor(QStringLiteral("#0f1418"))},
        {QStringLiteral("border"), QColor(QStringLiteral("#2a3540"))},
        {QStringLiteral("danger"), QColor(QStringLiteral("#ff6b6b"))},
        {QStringLiteral("warning"), QColor(QStringLiteral("#f7c948"))},
        {QStringLiteral("success"), QColor(QStringLiteral("#5cff8a"))},
    };
}

QMap<QString, QColor> Theme::parseToml(const QString &text) {
    QMap<QString, QColor> colors;
    static const QRegularExpression line(
        QStringLiteral("^\\s*([A-Za-z0-9_]+)\\s*=\\s*\"([^\"]+)\"\\s*$"));
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const auto match = line.match(raw.trimmed());
        if (!match.hasMatch()) continue;
        const QColor color(match.captured(2).trimmed());
        if (color.isValid()) colors.insert(match.captured(1).toLower(), color);
    }
    return colors;
}

void Theme::reload() {
    QFile file(m_themePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        applyPalette(fallbackPalette());
        return;
    }
    const QByteArray bytes = file.readAll();
    file.close();
    if (bytes.isEmpty() || bytes.size() > 64 * 1024) {
        applyPalette(fallbackPalette());
        return;
    }

    QMap<QString, QColor> parsed = parseToml(QString::fromUtf8(bytes));
    QMap<QString, QColor> palette = fallbackPalette();
    auto choose = [&](const QString &key, const QString &fallbackKey) {
        if (parsed.contains(key)) palette.insert(fallbackKey, parsed.value(key));
    };
    choose(QStringLiteral("background"), QStringLiteral("background"));
    choose(QStringLiteral("foreground"), QStringLiteral("foreground"));
    choose(QStringLiteral("accent"), QStringLiteral("accent"));
    choose(QStringLiteral("muted"), QStringLiteral("muted"));
    choose(QStringLiteral("lighter_background"), QStringLiteral("surface"));
    choose(QStringLiteral("dark_background"), QStringLiteral("surfaceAlt"));
    choose(QStringLiteral("selection"), QStringLiteral("border"));
    choose(QStringLiteral("red"), QStringLiteral("danger"));
    choose(QStringLiteral("yellow"), QStringLiteral("warning"));
    choose(QStringLiteral("green"), QStringLiteral("success"));

    if (parsed.contains(QStringLiteral("mode"))) {
        // mode is a string rather than a color; parse it separately below.
    }
    static const QRegularExpression modeExpression(
        QStringLiteral("^\\s*mode\\s*=\\s*\"([^\"]+)\""));
    for (const QString &line : QString::fromUtf8(bytes).split(QLatin1Char('\n'))) {
        const auto match = modeExpression.match(line.trimmed());
        if (match.hasMatch()) {
            m_mode = match.captured(1).toLower();
            break;
        }
    }

    applyPalette(palette);
}

void Theme::applyPalette(const QMap<QString, QColor> &palette) {
    m_background = palette.value(QStringLiteral("background"), QColor(QStringLiteral("#0b0f12")));
    m_foreground = palette.value(QStringLiteral("foreground"), QColor(QStringLiteral("#e6edf3")));
    m_accent = palette.value(QStringLiteral("accent"), QColor(QStringLiteral("#f7931a")));
    m_muted = palette.value(QStringLiteral("muted"), QColor(QStringLiteral("#8b98a5")));
    m_surface = palette.value(QStringLiteral("surface"), QColor(QStringLiteral("#141a1f")));
    m_surfaceAlt = palette.value(QStringLiteral("surfaceAlt"), QColor(QStringLiteral("#0f1418")));
    m_border = palette.value(QStringLiteral("border"), QColor(QStringLiteral("#2a3540")));
    m_danger = palette.value(QStringLiteral("danger"), QColor(QStringLiteral("#ff6b6b")));
    m_warning = palette.value(QStringLiteral("warning"), QColor(QStringLiteral("#f7c948")));
    m_success = palette.value(QStringLiteral("success"), QColor(QStringLiteral("#5cff8a")));
    emit paletteChanged();
}
