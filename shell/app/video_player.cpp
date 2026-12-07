#include "video_player.h"

#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QFile>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <functional>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

namespace {
const int kMaxSide = 1080;   // короткая сторона картинки на экране: больше панель не покажет

// Открытый файл с раскодировщиком первой видеодорожки
struct Reader {
    AVFormatContext *fmt = nullptr;
    AVCodecContext *dec = nullptr;
    AVStream *st = nullptr;
    AVPacket *pkt = nullptr;
    AVFrame *frame = nullptr;
    SwsContext *sws = nullptr;
    QSize out;
    int turn = 0;        // поворот из файла (чужие ролики): по часовой, градусы
    bool eof = false;

    ~Reader()
    {
        if (sws) sws_freeContext(sws);
        if (frame) av_frame_free(&frame);
        if (pkt) av_packet_free(&pkt);
        if (dec) avcodec_free_context(&dec);
        if (fmt) avformat_close_input(&fmt);
    }

    bool open(const QString &path, int side)
    {
        if (avformat_open_input(&fmt, QFile::encodeName(path).constData(), nullptr, nullptr) < 0)
            return false;
        if (avformat_find_stream_info(fmt, nullptr) < 0)
            return false;
        const AVCodec *codec = nullptr;
        const int index = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
        if (index < 0 || !codec)
            return false;
        st = fmt->streams[index];
        dec = avcodec_alloc_context3(codec);
        if (!dec || avcodec_parameters_to_context(dec, st->codecpar) < 0)
            return false;
        dec->thread_count = 4;
        if (avcodec_open2(dec, codec, nullptr) < 0)
            return false;
        pkt = av_packet_alloc();
        frame = av_frame_alloc();
        const int w = st->codecpar->width, h = st->codecpar->height;
        if (w <= 0 || h <= 0)
            return false;
        const double k = std::min(1.0, double(side) / std::min(w, h));
        out = QSize(std::max(2, int(w * k) & ~1), std::max(2, int(h * k) & ~1));
        if (const AVPacketSideData *sd = av_packet_side_data_get(st->codecpar->coded_side_data,
                                                                 st->codecpar->nb_coded_side_data,
                                                                 AV_PKT_DATA_DISPLAYMATRIX)) {
            const double a = av_display_rotation_get(reinterpret_cast<const int32_t *>(sd->data));
            turn = ((int(std::lround(-a)) % 360) + 360) % 360 / 90 * 90;
        }
        return true;
    }

    qint64 durationMs() const
    {
        if (st->duration > 0)
            return av_rescale_q(st->duration, st->time_base, AVRational { 1, 1000 });
        return fmt->duration > 0 ? fmt->duration / 1000 : 0;
    }

    qint64 frameMs() const
    {
        const qint64 pts = frame->best_effort_timestamp;
        if (pts == AV_NOPTS_VALUE)
            return 0;
        const qint64 start = st->start_time == AV_NOPTS_VALUE ? 0 : st->start_time;
        return av_rescale_q(pts - start, st->time_base, AVRational { 1, 1000 });
    }

    // следующий раскодированный кадр → frame; false — конец файла или ошибка
    bool next()
    {
        for (;;) {
            const int r = avcodec_receive_frame(dec, frame);
            if (r == 0)
                return true;
            if (r != AVERROR(EAGAIN))
                return false;
            if (eof)
                return false;
            for (;;) {
                const int rr = av_read_frame(fmt, pkt);
                if (rr < 0) {
                    eof = true;
                    avcodec_send_packet(dec, nullptr);
                    break;
                }
                if (pkt->stream_index == st->index) {
                    avcodec_send_packet(dec, pkt);
                    av_packet_unref(pkt);
                    break;
                }
                av_packet_unref(pkt);
            }
        }
    }

    void seek(qint64 ms)
    {
        const qint64 start = st->start_time == AV_NOPTS_VALUE ? 0 : st->start_time;
        const qint64 ts = start + av_rescale_q(ms, AVRational { 1, 1000 }, st->time_base);
        av_seek_frame(fmt, st->index, ts, AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(dec);
        eof = false;
    }

    QImage image()
    {
        sws = sws_getCachedContext(sws, frame->width, frame->height, AVPixelFormat(frame->format),
                                   out.width(), out.height(), AV_PIX_FMT_BGRA, SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
        if (!sws)
            return {};
        QImage img(out, QImage::Format_RGB32);
        uint8_t *dst[4] = { img.bits(), nullptr, nullptr, nullptr };
        int lines[4] = { int(img.bytesPerLine()), 0, 0, 0 };
        sws_scale(sws, frame->data, frame->linesize, 0, frame->height, dst, lines);
        if (turn)
            img = img.transformed(QTransform().rotate(turn));
        return img;
    }
};
}

QImage videoFirstFrame(const QString &path, int side)
{
    Reader r;
    if (!r.open(path, side) || !r.next())
        return {};
    return r.image();
}

VideoView::VideoView(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

VideoView::~VideoView()
{
    stopThread();
}

void VideoView::stopThread()
{
    if (!m_thread.joinable())
        return;
    {
        QMutexLocker lock(&m_mutex);
        m_quit = true;
        m_wake.wakeAll();
    }
    m_thread.join();
    m_quit = false;
}

void VideoView::setSource(const QUrl &u)
{
    if (u == m_source)
        return;
    stopThread();
    m_source = u;
    {
        QMutexLocker lock(&m_mutex);
        m_frame = QImage();
        ++m_serial;
        m_wantPlay = false;
        m_seekTo = -1;
    }
    if (m_playing) { m_playing = false; emit playingChanged(); }
    if (m_position) { m_position = 0; emit positionChanged(); }
    if (m_duration) { m_duration = 0; m_videoSize = QSize(); emit durationChanged(); }
    if (m_failed) { m_failed = false; emit failedChanged(); }
    emit sourceChanged();
    update();
    if (u.isLocalFile())
        m_thread = std::thread([this, path = u.toLocalFile()] { run(path); });
}

void VideoView::setPlaying(bool on)
{
    if (on == m_playing || (on && (m_failed || !m_thread.joinable())))
        return;
    m_playing = on;
    {
        QMutexLocker lock(&m_mutex);
        // с конца — снова с начала
        if (on && m_duration > 0 && m_position >= m_duration - 50 && m_seekTo < 0)
            m_seekTo = 0;
        m_wantPlay = on;
        m_wake.wakeAll();
    }
    emit playingChanged();
}

void VideoView::seek(int ms)
{
    if (!m_thread.joinable() || m_duration <= 0)
        return;
    ms = std::clamp(ms, 0, m_duration);
    {
        QMutexLocker lock(&m_mutex);
        m_seekTo = ms;
        m_wake.wakeAll();
    }
    if (m_position != ms) { m_position = ms; emit positionChanged(); }
}

// Поток файла: открыть, показать первый кадр, дальше — по просьбам (пуск, пауза, переход).
void VideoView::run(QString path)
{
    Reader r;
    auto ui = [this](std::function<void()> f) { QMetaObject::invokeMethod(this, std::move(f), Qt::QueuedConnection); };
    auto show = [this, &r, &ui](bool tell) {
        QImage img = r.image();
        const int ms = int(r.frameMs());
        {
            QMutexLocker lock(&m_mutex);
            m_frame = img;
            ++m_serial;
        }
        ui([this, ms, tell] {
            if (tell && m_position != ms) { m_position = ms; emit positionChanged(); }
            update();
        });
    };
    if (!r.open(path, kMaxSide) || !r.next()) {
        ui([this] { m_failed = true; emit failedChanged(); });
        return;
    }
    {
        const int dur = int(r.durationMs());
        const QSize size = r.turn % 180 ? r.out.transposed() : r.out;
        ui([this, dur, size] { m_duration = dur; m_videoSize = size; emit durationChanged(); });
    }
    show(true);

    QElapsedTimer clock;
    qint64 base = 0;        // время кадра, с которого идёт показ (мс)
    bool running = false;
    for (;;) {
        int seekTo = -1;
        bool play;
        {
            QMutexLocker lock(&m_mutex);
            while (!m_quit && !m_wantPlay && m_seekTo < 0) {
                running = false;
                m_wake.wait(&m_mutex);
            }
            if (m_quit)
                return;
            seekTo = m_seekTo;
            m_seekTo = -1;
            play = m_wantPlay;
        }
        if (seekTo >= 0) {
            r.seek(seekTo);
            // от опорного кадра до нужного места кадры раскодируются, но не показываются
            bool got = false;
            while (r.next()) {
                got = true;
                if (r.frameMs() >= seekTo - 20)
                    break;
                QMutexLocker lock(&m_mutex);
                if (m_quit)
                    return;
                if (m_seekTo >= 0)     // уже просят другое место (палец ведёт по полосе) — это не доделываем
                    break;
            }
            if (got)
                show(!play);
            running = false;
            if (!play)
                continue;
            base = r.frameMs();
            clock.start();
            running = true;
        }
        if (!running) {
            base = r.frameMs();
            clock.start();
            running = true;
        }
        if (!r.next()) {
            // конец файла
            {
                QMutexLocker lock(&m_mutex);
                m_wantPlay = false;
            }
            ui([this] {
                if (m_playing) { m_playing = false; emit playingChanged(); }
                if (m_position != m_duration) { m_position = m_duration; emit positionChanged(); }
            });
            running = false;
            continue;
        }
        const qint64 due = r.frameMs() - base;
        {
            QMutexLocker lock(&m_mutex);
            const qint64 wait = due - clock.elapsed();
            if (wait > 1 && !m_quit && m_seekTo < 0 && m_wantPlay)
                m_wake.wait(&m_mutex, QDeadlineTimer(std::min<qint64>(wait, 500)));
            if (m_quit)
                return;
            if (m_seekTo >= 0 || !m_wantPlay) {
                running = false;
                continue;
            }
        }
        show(true);
    }
}

QSGNode *VideoView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    QImage img;
    quint64 serial;
    {
        QMutexLocker lock(&m_mutex);
        img = m_frame;
        serial = m_serial;
    }
    if (img.isNull()) {
        delete node;
        m_shown = serial;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        m_shown = serial - 1;
    }
    if (serial != m_shown) {
        node->setTexture(window()->createTextureFromImage(img, QQuickWindow::TextureIsOpaque));
        m_shown = serial;
    }
    // картинка целиком, с полями
    const QSizeF fit = QSizeF(img.size()).scaled(size(), Qt::KeepAspectRatio);
    node->setRect(QRectF((width() - fit.width()) / 2, (height() - fit.height()) / 2, fit.width(), fit.height()));
    return node;
}
