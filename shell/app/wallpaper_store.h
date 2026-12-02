// Обои главного экрана («Настройки» → «Темы» → «Обои», docs/SETTINGS.md «Обои»). В QML — naomiWallpaper.
// Исходные картинки лежат в ~/.local/share/naomi/wallpapers/ (любого размера и веса; их кладёт tools/phone build из
// assets/wallpapers/). На экран идёт не исходник, а вырезка: apply() вырезает из исходника ровно ту часть, что
// владелец выставил в редакторе (середина cx, cy в долях картинки и увеличение scale), приводит к размеру панели
// (не больше, чем есть в самом исходнике) и сохраняет JPEG 95 в ~/.local/share/naomi/wallpaper/home-<время>.jpg.
// Работа идёт в фоновом потоке; оболочка показывает готовый файл как есть, без пересчёта на каждом кадре.
// Выбор помнится в ~/.config/naomi/wallpaper.ini.
#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>

class WallpaperStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList pictures READ pictures NOTIFY picturesChanged)   // имена исходников
    Q_PROPERTY(QString base READ base CONSTANT)                              // file:///…/wallpapers/
    Q_PROPERTY(QUrl current READ current NOTIFY changed)                     // вырезка для главного; пусто — обоев нет
    Q_PROPERTY(QString file READ file NOTIFY changed)                        // из какого исходника она
    Q_PROPERTY(double cx READ cx NOTIFY changed)
    Q_PROPERTY(double cy READ cy NOTIFY changed)
    Q_PROPERTY(double scale READ scale NOTIFY changed)
    Q_PROPERTY(QString info READ info NOTIFY changed)                        // «1080 × 2400 · 310 КБ»
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    explicit WallpaperStore(QObject *parent = nullptr);
    QStringList pictures() const { return m_pictures; }
    QString base() const;
    QUrl current() const;
    QString file() const { return m_file; }
    double cx() const { return m_cx; }
    double cy() const { return m_cy; }
    double scale() const { return m_scale; }
    QString info() const { return m_info; }
    bool busy() const { return m_busy; }

    Q_INVOKABLE void rescan();
    // вырезать и поставить: screenW × screenH — размер панели в пикселях
    Q_INVOKABLE void apply(const QString &file, double cx, double cy, double scale, int screenW, int screenH);
    Q_INVOKABLE void clear();

signals:
    void picturesChanged();
    void changed();
    void busyChanged();
    void applied(bool ok);

private:
    void done(const QString &crop, const QString &file, double cx, double cy, double scale, const QString &info);
    void save();

    QStringList m_pictures;
    QString m_crop;       // имя файла вырезки
    QString m_file;
    double m_cx = 0.5, m_cy = 0.5, m_scale = 1;
    QString m_info;
    bool m_busy = false;
};
