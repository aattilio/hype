#include "apptheme.h"
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <cmath>

static QColor mix(const QColor &base, const QColor &ink, double amount) {
    return QColor::fromRgbF(base.redF() + (ink.redF() - base.redF()) * amount,
                            base.greenF() + (ink.greenF() - base.greenF()) * amount,
                            base.blueF() + (ink.blueF() - base.blueF()) * amount);
}
static QColor contrastInk(const QColor &color) {
    auto linear = [](double value) {
        return value <= .04045 ? value / 12.92 : std::pow((value + .055) / 1.055, 2.4);
    };
    const double luminance = .2126 * linear(color.redF()) + .7152 * linear(color.greenF()) +
                             .0722 * linear(color.blueF());
    return luminance > .179 ? QColor("#111111") : QColor("#ffffff");
}
QList<QPair<QString, QString>> readThemeColors(const QString &path) {
    QList<QPair<QString, QString>> colors;
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly))
        return colors;
    // Quoted or bare hex with an optional note. Quotes must pair; comments need no gap.
    static const QRegularExpression entry(
        R"re(^\s*([a-z_]+)\s*=\s*(["']?)(#[0-9a-fA-F]{6})\2\s*(?:#.*)?\s*$)re");
    while (!file.atEnd()) {
        const auto match = entry.match(QString::fromUtf8(file.readLine()));
        if (match.hasMatch())
            colors.append({match.captured(1), match.captured(3)});
    }
    return colors;
}
AppTheme::AppTheme(QObject *parent)
    : AppTheme(qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + "/.local/state") +
                   "/omarchy/current",
               parent) {}
AppTheme::AppTheme(const QString &currentDirectory, QObject *parent)
    : QObject(parent), m_currentDirectory(currentDirectory) {
    m_reload.setSingleShot(true);
    m_reload.setInterval(100);
    connect(&m_reload, &QTimer::timeout, this, &AppTheme::reload);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_reload.start(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_reload.start(); });
    reload();
}
void AppTheme::reload() {
    const QString theme = m_currentDirectory + "/theme", path = theme + "/colors.toml";
    QMap<QString, QColor> values;
    for (const auto &[key, value] : readThemeColors(path))
        values[key] = QColor(value);
    const QColor bg = values.value("background", QColor("#1a1b26"));
    const QColor fg = values.value("foreground", QColor("#c0caf5"));
    const QColor accent = values.value("accent", QColor("#7aa2f7"));
    const QColor selection = values.value("selection", mix(bg, accent, .3));
    const QColor border = mix(bg, fg, .22);
    const QColor inactiveSelection = mix(border, accent, .7);
    const QVariantMap colors{{"background", bg},
                             {"foreground", fg},
                             {"accent", accent},
                             {"panel", mix(bg, fg, .025)},
                             {"button", values.value("lighter_background", mix(bg, fg, .08))},
                             {"hover", mix(bg, accent, .22)},
                             {"border", border},
                             {"muted", mix(bg, fg, .62)},
                             {"selection", selection},
                             {"selectionText", contrastInk(selection)},
                             {"inactiveSelection", inactiveSelection},
                             {"inactiveSelectionText", contrastInk(inactiveSelection)},
                             {"accentText", contrastInk(accent)},
                             {"accentHover", mix(accent, fg, .15)},
                             {"windowBorder", values.value("active_border_color", accent)},
                             {"error", values.value("red", QColor("#d94b4b"))}};
    // Popups take the desktop's window corners: square unless the theme rounds them.
    int rounding = 0;
    QStringList windowFiles;
    for (const auto &name : {"/hyprland.lua", "/hyprland.conf"}) {
        QFile window(theme + name);
        if (!window.open(QIODevice::ReadOnly))
            continue;
        windowFiles.append(theme + name);
        const QRegularExpression entry(R"re(^\s*rounding\s*=\s*(\d+))re");
        while (!window.atEnd()) {
            const auto match = entry.match(QString::fromUtf8(window.readLine()));
            if (match.hasMatch())
                rounding = match.captured(1).toInt();
        }
    }
    if (colors != m_colors || rounding != m_rounding) {
        m_colors = colors;
        m_rounding = rounding;
        emit changed();
    }
    readAppChrome(theme + "/shell.toml");
    // Theme switching replaces symlinks; atomic saves replace file inodes.
    // Watch their parents as well, and re-arm after every change.
    const QStringList watched = m_watcher.files() + m_watcher.directories();
    if (!watched.isEmpty())
        m_watcher.removePaths(watched);
    QStringList paths{m_currentDirectory, theme, path, theme + "/shell.toml"};
    paths.append(windowFiles);
    QString ancestor = QFileInfo(m_currentDirectory).absolutePath();
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    paths.append(ancestor);
    paths.removeDuplicates();
    for (const auto &entry : paths)
        if (QFileInfo::exists(entry))
            m_watcher.addPath(entry);
}

// The [app] section of Omarchy's staged shell.toml: the chrome tokens its Qt
// apps share. Values may be quoted and may carry a trailing note. Without the
// section the chrome keeps Hyprland's rounding, no border, and a shadow.
void AppTheme::readAppChrome(const QString &shellConfig) {
    bool section = false;
    int chromeRadius = -1, chromeBorder = -1;
    bool chromeShadow = true;
    QFile shell(shellConfig);
    if (shell.open(QIODevice::ReadOnly)) {
        while (!shell.atEnd()) {
            QString line = QString::fromUtf8(shell.readLine());
            if (const qsizetype comment = line.indexOf('#'); comment >= 0)
                line.truncate(comment);
            line = line.trimmed();
            if (line.isEmpty())
                continue;
            if (line.startsWith('[')) {
                section |= line.compare(QLatin1String("[app]"), Qt::CaseInsensitive) == 0;
                continue;
            }
            if (!section)
                continue;
            const qsizetype equals = line.indexOf('=');
            if (equals < 0)
                continue;
            const QString key = line.left(equals).trimmed();
            QString value = line.mid(equals + 1).trimmed();
            if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"')
                                      || (value.front() == '\'' && value.back() == '\'')))
                value = value.mid(1, value.size() - 2);
            bool ok = false;
            if (key == QLatin1String("radius")) {
                const int number = value.toInt(&ok);
                if (ok && number >= 0)
                    chromeRadius = number;
            } else if (key == QLatin1String("border-width")) {
                const int number = value.toInt(&ok);
                if (ok && number >= 0)
                    chromeBorder = number;
            } else if (key == QLatin1String("shadow")) {
                if (value == QLatin1String("false"))
                    chromeShadow = false;
                else if (value == QLatin1String("true"))
                    chromeShadow = true;
            }
        }
    }
    const int appRadius = section && chromeRadius >= 0 ? chromeRadius : m_rounding;
    const int appBorderWidth = section && chromeBorder >= 0 ? chromeBorder : 0;
    const bool appShadow = section ? chromeShadow : true;
    if (appRadius != m_appRadius || appBorderWidth != m_appBorderWidth || appShadow != m_appShadow) {
        m_appRadius = appRadius;
        m_appBorderWidth = appBorderWidth;
        m_appShadow = appShadow;
        emit changed();
    }
}
