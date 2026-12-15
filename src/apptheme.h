#pragma once
#include <QFileSystemWatcher>
#include <QList>
#include <QObject>
#include <QPair>
#include <QTimer>
#include <QVariantMap>

// The hex colors in an Omarchy colors.toml in file order, as written, quoted
// or bare, with or without a trailing note.
QList<QPair<QString, QString>> readThemeColors(const QString &path);

class AppTheme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    Q_PROPERTY(int rounding READ rounding NOTIFY changed)
    // Chrome tokens from the [app] section of Omarchy's staged shell.toml: the
    // corners, border and shadow every Omarchy Qt app draws its panels, cards,
    // dialogs and buttons with. Without the section they fall back to Hyprland's
    // rounding, no border, and a shadow, which is how Hype drew before.
    Q_PROPERTY(int appRadius READ appRadius NOTIFY changed)
    Q_PROPERTY(int appBorderWidth READ appBorderWidth NOTIFY changed)
    Q_PROPERTY(bool appShadow READ appShadow NOTIFY changed)
  public:
    explicit AppTheme(QObject *parent = nullptr);
    explicit AppTheme(const QString &currentDirectory, QObject *parent = nullptr);
    QVariantMap colors() const { return m_colors; }
    int rounding() const { return m_rounding; }
    int appRadius() const { return m_appRadius; }
    int appBorderWidth() const { return m_appBorderWidth; }
    bool appShadow() const { return m_appShadow; }
  signals:
    void changed();

  private:
    void reload();
    void readAppChrome(const QString &shellConfig);
    QString m_currentDirectory;
    QVariantMap m_colors;
    int m_rounding = 0;
    int m_appRadius = 0;
    int m_appBorderWidth = 0;
    bool m_appShadow = true;
    QFileSystemWatcher m_watcher;
    QTimer m_reload;
};
