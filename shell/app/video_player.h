// Показ видео в «Галерее» (docs/GALLERY.md, «Видео»): элемент QML VideoView. Первый шаг — только картинка, без
// звука: файл читает и раскодирует ffmpeg (libavformat, libavcodec) в своём потоке, кадр переводится в RGB и
// рисуется текстурой, как видоискатель камеры. Раскодирование программное (процессором) — аппаратный
// раскодировщик телефона сюда ещё не подключён.
// Задан source — открывается файл и показывается первый кадр; playing — идёт показ по времени кадров из файла;
// seek(мс) — перейти к месту (и на паузе тоже: покажется кадр этого места). Дошло до конца — playing гаснет.
#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickItem>
#include <QUrl>
#include <QWaitCondition>

#include <atomic>
#include <thread>

// Первый кадр видео для плитки «Галереи»; короткая сторона — не меньше side (если само видео не меньше)
QImage videoFirstFrame(const QString &path, int side);

class VideoView : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    Q_PROPERTY(int position READ position NOTIFY positionChanged)   // мс
    Q_PROPERTY(int duration READ duration NOTIFY durationChanged)   // мс; 0 — файл ещё не открыт
    Q_PROPERTY(bool failed READ failed NOTIFY failedChanged)        // файл не открылся
    Q_PROPERTY(QSize videoSize READ videoSize NOTIFY durationChanged)

public:
    explicit VideoView(QQuickItem *parent = nullptr);
    ~VideoView() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl &u);
    bool playing() const { return m_playing; }
    void setPlaying(bool on);
    int position() const { return m_position; }
    int duration() const { return m_duration; }
    bool failed() const { return m_failed; }
    QSize videoSize() const { return m_videoSize; }

    Q_INVOKABLE void seek(int ms);

signals:
    void sourceChanged();
    void playingChanged();
    void positionChanged();
    void durationChanged();
    void failedChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;

private:
    void stopThread();
    void run(QString path);

    QUrl m_source;
    bool m_playing = false;
    int m_position = 0;
    int m_duration = 0;
    bool m_failed = false;
    QSize m_videoSize;

    std::thread m_thread;
    QMutex m_mutex;                 // всё ниже
    QWaitCondition m_wake;
    bool m_quit = false;
    bool m_wantPlay = false;
    int m_seekTo = -1;              // мс; −1 — не просили
    QImage m_frame;
    quint64 m_serial = 0;
    quint64 m_shown = 0;
};
