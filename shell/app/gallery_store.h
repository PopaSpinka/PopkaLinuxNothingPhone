// Галерея (docs/GALLERY.md): список фото и видео телефона и их уменьшенные копии для плиток. В QML — naomiGallery.
// Берётся всё из папок «Изображения» и «Видео» владельца (~/Pictures, ~/Videos) вместе с вложенными папками:
// фото — JPEG, PNG, GIF (что Qt на телефоне умеет читать), видео — MP4, MOV, MKV, WebM, 3GP (плитка — первый
// кадр, показ — VideoView, video_player.h). Порядок — новые сверху; время фото — дата съёмки из самого файла (EXIF),
// нет её — время изменения файла. Папки читаются в фоновом потоке по rescan(); список сменился — revision растёт.
// Плитка — «image://gallery/…» (адрес отдаёт thumb(i)): квадрат 384 × 384 из середины кадра, делается в фоне
// один раз и лежит в ~/.cache/naomi/thumbs/ — дальше читается с диска за пару миллисекунд.
#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

class QQmlImageProviderBase;

class GalleryStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int photos READ photos NOTIFY changed)
    Q_PROPERTY(int videos READ videos NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)   // растёт с каждой сменой списка
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    struct Entry {
        QString path;
        qint64 time = 0;    // мс: съёмка или изменение файла
        qint64 mtime = 0;   // мс: изменение файла — в адресе плитки (файл заменили — плитка новая)
        bool video = false;
        bool operator==(const Entry &o) const { return path == o.path && mtime == o.mtime; }
    };

    explicit GalleryStore(QObject *parent = nullptr);
    int count() const { return m_items.size(); }
    int photos() const { return m_items.size() - m_videos; }
    int videos() const { return m_videos; }
    int revision() const { return m_revision; }
    bool busy() const { return m_busy; }

    Q_INVOKABLE void rescan();
    Q_INVOKABLE QString thumb(int i) const;   // адрес плитки; у видео — первый кадр
    Q_INVOKABLE QUrl url(int i) const;        // сам файл
    Q_INVOKABLE bool video(int i) const;
    Q_INVOKABLE double time(int i) const;     // мс с 1970 года — для new Date()
    Q_INVOKABLE QString name(int i) const;    // имя файла
    Q_INVOKABLE bool remove(int i);           // стереть файл навсегда (не в корзину) вместе с его плиткой

    static QQmlImageProviderBase *thumbProvider();   // engine.addImageProvider("gallery", …); хозяин — движок

signals:
    void changed();
    void busyChanged();

private:
    QVector<Entry> m_items;
    int m_videos = 0;
    int m_revision = 0;
    bool m_busy = false;
};
