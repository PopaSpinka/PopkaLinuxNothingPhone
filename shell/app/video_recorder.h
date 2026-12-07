// Запись видео (docs/CAMERA.md, «Запись видео»): кадры камеры → аппаратный кодировщик телефона (V4L2, «Iris
// Encoder», H.264) → файл MP4 (libavformat). Звука нет.
// Кадр камеры приходит цветным (XRGB, 4 байта на точку), лёжа и крупнее, чем нужно для видео. push() за один
// проход прореживает его, поворачивает как надо и переводит в NV12 прямо в память кодировщика — без промежуточных
// копий. Сжатые кадры забирает свой поток и пишет в файл; заголовок MP4 дописывается в stop().
// Размер видео кратен 16 по обеим сторонам (края кадра чуть обрезаются): иначе кодировщик дополняет кадр до
// кратного сам и внизу остаётся зелёная полоска.
#pragma once

#include <QSize>
#include <QString>

#include <memory>

class VideoRecorder
{
public:
    struct Source {
        int width = 0, height = 0, stride = 0;   // кадр камеры
        bool rgbx = false;                       // байты в памяти R,G,B,X (иначе B,G,R,X)
        int thin = 1;                            // брать каждую thin-ю точку
        int rotation = 0;                        // повернуть по часовой: 0, 90, 180, 270
    };
    struct Result {
        bool ok = false;
        int frames = 0;        // записано в файл
        int dropped = 0;       // кадров камеры пропущено: кодировщик не успел
        qint64 ms = 0;         // длительность
        qint64 bytes = 0;      // сжатых данных
        double convertMs = 0;  // в среднем на перевод одного кадра в NV12
    };

    VideoRecorder();
    ~VideoRecorder();

    bool start(const QString &path, const Source &src, QString *why);
    void push(const uchar *data, qint64 timeUs);   // из потока камеры; не ждёт
    Result stop();
    QSize size() const;                            // размер видео

private:
    struct P;
    std::unique_ptr<P> p;
};
