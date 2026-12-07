#include "video_recorder.h"

#include <QElapsedTimer>
#include <QFile>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <mutex>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

namespace {
const int kBitrate = 12'000'000;   // бит/с: около 2,5 Мп, 24 кадра/с
const int kFps = 24;               // для расчёта потока в кодировщике; время кадров в файле — настоящее
const int kOutBufs = 6, kCapBufs = 6;

// Кодировщик среди /dev/video*: драйвер iris, в названии — Encoder
int openEncoder()
{
    for (int i = 0; i < 64; ++i) {
        const QByteArray name = "/dev/video" + QByteArray::number(i);
        const int fd = ::open(name.constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            continue;
        v4l2_capability cap {};
        if (ioctl(fd, VIDIOC_QUERYCAP, &cap) == 0 && (cap.device_caps & V4L2_CAP_VIDEO_M2M_MPLANE)
            && strstr(reinterpret_cast<const char *>(cap.card), "ncoder"))
            return fd;
        ::close(fd);
    }
    return -1;
}

// Где в пакете кончаются заголовки потока (SPS, PPS) и начинается сам кадр; есть ли в нём опорный кадр (IDR)
void scanNals(const uchar *d, int n, int *headerEnd, bool *key)
{
    *headerEnd = 0;
    *key = false;
    bool inHeader = true;
    for (int i = 0; i + 3 < n; ++i) {
        if (d[i] != 0 || d[i + 1] != 0)
            continue;
        int sc = 0;
        if (d[i + 2] == 1) sc = 3;
        else if (d[i + 2] == 0 && i + 4 < n && d[i + 3] == 1) sc = 4;
        if (!sc)
            continue;
        const int type = d[i + sc] & 0x1f;
        if (type == 5)
            *key = true;
        if (inHeader && type != 7 && type != 8 && type != 9 && type != 6) {
            *headerEnd = i;
            inHeader = false;
        }
        if (type == 1 || type == 5)
            return;
        i += sc;
    }
}
}

struct VideoRecorder::P {
    int fd = -1;
    Source src;
    int cw = 0, ch = 0, x0 = 0, y0 = 0;   // вырезаемая часть прореженного кадра (до поворота)
    int outW = 0, outH = 0;               // размер видео
    int stride = 0, lines = 0;            // раскладка NV12 в памяти кодировщика
    size_t frameBytes = 0;

    struct Buf { void *ptr = MAP_FAILED; size_t len = 0; };
    std::vector<Buf> out, cap;
    std::mutex freeMutex;
    std::vector<int> freeOut;

    std::thread writer;
    std::atomic<bool> quit { false };
    std::atomic<int> queued { 0 }, written { 0 }, dropped { 0 };
    std::atomic<qint64> bytes { 0 };
    qint64 firstUs = -1, lastUs = 0;
    double convertNs = 0;

    AVFormatContext *mux = nullptr;
    AVStream *stream = nullptr;
    bool header = false, failed = false;
    qint64 lastPts = -1;
    QByteArray path;

    bool setup(QString *why);
    void convert(const uchar *data, uchar *dst) const;
    void run();
    void packet(const uchar *d, int n, qint64 us);
    void shut();
};

VideoRecorder::VideoRecorder() : p(new P) {}

VideoRecorder::~VideoRecorder()
{
    if (p->fd >= 0)
        stop();
}

QSize VideoRecorder::size() const { return QSize(p->outW, p->outH); }

bool VideoRecorder::P::setup(QString *why)
{
    auto fail = [&](const char *what) {
        *why = QString::fromUtf8(what) + ": " + QString::fromLocal8Bit(strerror(errno));
        return false;
    };
    fd = openEncoder();
    if (fd < 0)
        return fail("кодировщик не найден");

    v4l2_format fc {};
    fc.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    fc.fmt.pix_mp.width = outW;
    fc.fmt.pix_mp.height = outH;
    fc.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_H264;
    fc.fmt.pix_mp.num_planes = 1;
    if (ioctl(fd, VIDIOC_S_FMT, &fc) < 0)
        return fail("формат сжатого потока");

    v4l2_format fo {};
    fo.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    fo.fmt.pix_mp.width = outW;
    fo.fmt.pix_mp.height = outH;
    fo.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV12;
    fo.fmt.pix_mp.num_planes = 1;
    fo.fmt.pix_mp.colorspace = V4L2_COLORSPACE_SMPTE170M;
    if (ioctl(fd, VIDIOC_S_FMT, &fo) < 0)
        return fail("формат кадра");
    // драйвер отвечает раскладкой: строка кратна 128, число строк яркости кратно 32; цвет лежит сразу за ними
    stride = int(fo.fmt.pix_mp.plane_fmt[0].bytesperline);
    lines = int(fo.fmt.pix_mp.height);
    frameBytes = fo.fmt.pix_mp.plane_fmt[0].sizeimage;
    if (stride < outW || lines < outH || frameBytes < size_t(stride) * lines * 3 / 2) {
        errno = EINVAL;
        return fail("раскладка кадра");
    }
    v4l2_selection sel {};
    sel.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
    sel.target = V4L2_SEL_TGT_CROP;
    sel.r.width = outW;
    sel.r.height = outH;
    ioctl(fd, VIDIOC_S_SELECTION, &sel);   // не примет — не беда: размер потока задан выше

    v4l2_streamparm sp {};
    sp.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    sp.parm.output.timeperframe.numerator = 1;
    sp.parm.output.timeperframe.denominator = kFps;
    ioctl(fd, VIDIOC_S_PARM, &sp);
    // частоту кадров для расчёта потока драйвер берёт со сжатой стороны (со стороны входа — только «рабочую»)
    sp = {};
    sp.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    sp.parm.capture.timeperframe.numerator = 1;
    sp.parm.capture.timeperframe.denominator = kFps;
    ioctl(fd, VIDIOC_S_PARM, &sp);
    v4l2_control c { V4L2_CID_MPEG_VIDEO_BITRATE, kBitrate };
    ioctl(fd, VIDIOC_S_CTRL, &c);
    c = { V4L2_CID_MPEG_VIDEO_H264_LEVEL, V4L2_MPEG_VIDEO_H264_LEVEL_5_0 };
    ioctl(fd, VIDIOC_S_CTRL, &c);

    auto request = [&](unsigned type, int count, std::vector<Buf> &list) {
        v4l2_requestbuffers rb {};
        rb.count = count;
        rb.type = type;
        rb.memory = V4L2_MEMORY_MMAP;
        if (ioctl(fd, VIDIOC_REQBUFS, &rb) < 0 || rb.count == 0)
            return false;
        list.resize(rb.count);
        for (unsigned i = 0; i < rb.count; ++i) {
            v4l2_plane pl {};
            v4l2_buffer b {};
            b.type = type;
            b.memory = V4L2_MEMORY_MMAP;
            b.index = i;
            b.m.planes = &pl;
            b.length = 1;
            if (ioctl(fd, VIDIOC_QUERYBUF, &b) < 0)
                return false;
            list[i].len = pl.length;
            list[i].ptr = mmap(nullptr, pl.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, pl.m.mem_offset);
            if (list[i].ptr == MAP_FAILED)
                return false;
        }
        return true;
    };
    if (!request(V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, kOutBufs, out))
        return fail("память под кадры");
    if (!request(V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, kCapBufs, cap))
        return fail("память под сжатые кадры");
    // поля вокруг картинки (до кратности 128 × 32) — серые, один раз: кодировщик их не показывает
    for (Buf &b : out) {
        memset(b.ptr, 16, size_t(stride) * lines);
        memset(static_cast<uchar *>(b.ptr) + size_t(stride) * lines, 128, b.len - size_t(stride) * lines);
    }

    int t = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    if (ioctl(fd, VIDIOC_STREAMON, &t) < 0)
        return fail("запуск входа кодировщика");
    t = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if (ioctl(fd, VIDIOC_STREAMON, &t) < 0)
        return fail("запуск выхода кодировщика");
    for (unsigned i = 0; i < cap.size(); ++i) {
        v4l2_plane pl {};
        v4l2_buffer b {};
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        b.memory = V4L2_MEMORY_MMAP;
        b.index = i;
        b.m.planes = &pl;
        b.length = 1;
        if (ioctl(fd, VIDIOC_QBUF, &b) < 0)
            return fail("очередь сжатых кадров");
    }
    for (int i = 0; i < int(out.size()); ++i)
        freeOut.push_back(i);
    return true;
}

bool VideoRecorder::start(const QString &path, const Source &src, QString *why)
{
    P &d = *p;
    d.src = src;
    const int w = src.width / src.thin, h = src.height / src.thin;
    d.cw = w & ~15;
    d.ch = h & ~15;
    d.x0 = (w - d.cw) / 2;
    d.y0 = (h - d.ch) / 2;
    const bool turned = src.rotation == 90 || src.rotation == 270;
    d.outW = turned ? d.ch : d.cw;
    d.outH = turned ? d.cw : d.ch;
    d.path = QFile::encodeName(path);
    if (d.cw < 64 || d.ch < 64) {
        *why = QStringLiteral("кадр слишком мал");
        return false;
    }
    if (!d.setup(why)) {
        d.shut();
        return false;
    }
    if (avformat_alloc_output_context2(&d.mux, nullptr, "mp4", d.path.constData()) < 0 || !d.mux
        || avio_open(&d.mux->pb, d.path.constData(), AVIO_FLAG_WRITE) < 0) {
        *why = QStringLiteral("файл не открылся");
        d.shut();
        return false;
    }
    d.quit = false;
    d.writer = std::thread([&d] { d.run(); });
    return true;
}

// Кадр камеры → NV12 в памяти кодировщика. Идём по строкам кадра камеры (читаем подряд), а пишем туда, куда точка
// попадает после поворота: для каждой строки это прямая в кадре видео — начало (base) и шаг (step).
// Яркость и цвет — BT.601, узкий диапазон (16–235); цвет берётся с каждой второй точки каждой второй строки.
void VideoRecorder::P::convert(const uchar *data, uchar *dst) const
{
    uchar *Y = dst, *UV = dst + size_t(stride) * lines;
    const int thin = src.thin, rot = src.rotation;
    const int rs = src.rgbx ? 0 : 16, bs = src.rgbx ? 16 : 0;
    for (int y = 0; y < ch; ++y) {
        const quint32 *row = reinterpret_cast<const quint32 *>(data + size_t(y0 + y) * thin * src.stride) + x0 * thin;
        ptrdiff_t base, step, cbase, cstep;
        switch (rot) {
        case 90:  base = ch - 1 - y; step = stride;
                  cbase = (ch - 1 - y) & ~1; cstep = stride; break;
        case 180: base = ptrdiff_t(ch - 1 - y) * stride + cw - 1; step = -1;
                  cbase = ptrdiff_t((ch - 1 - y) >> 1) * stride + ((cw - 1) & ~1); cstep = -2; break;
        case 270: base = ptrdiff_t(cw - 1) * stride + y; step = -stride;
                  cbase = ptrdiff_t((cw - 1) >> 1) * stride + (y & ~1); cstep = -stride; break;
        default:  base = ptrdiff_t(y) * stride; step = 1;
                  cbase = ptrdiff_t(y >> 1) * stride; cstep = 2; break;
        }
        uchar *yp = Y + base;
        if (y & 1) {
            for (int x = 0; x < cw; ++x, yp += step) {
                const quint32 px = row[x * thin];
                const int r = (px >> rs) & 255, g = (px >> 8) & 255, b = (px >> bs) & 255;
                *yp = uchar((66 * r + 129 * g + 25 * b + 4224) >> 8);
            }
        } else {
            uchar *cp = UV + cbase;
            for (int x = 0; x < cw; x += 2, yp += 2 * step, cp += cstep) {
                quint32 px = row[x * thin];
                const int r = (px >> rs) & 255, g = (px >> 8) & 255, b = (px >> bs) & 255;
                yp[0] = uchar((66 * r + 129 * g + 25 * b + 4224) >> 8);
                cp[0] = uchar((-38 * r - 74 * g + 112 * b + 32896) >> 8);
                cp[1] = uchar((112 * r - 94 * g - 18 * b + 32896) >> 8);
                px = row[(x + 1) * thin];
                const int r2 = (px >> rs) & 255, g2 = (px >> 8) & 255, b2 = (px >> bs) & 255;
                yp[step] = uchar((66 * r2 + 129 * g2 + 25 * b2 + 4224) >> 8);
            }
        }
    }
}

void VideoRecorder::push(const uchar *data, qint64 timeUs)
{
    P &d = *p;
    if (d.fd < 0 || d.quit)
        return;
    int index = -1;
    {
        std::lock_guard<std::mutex> lock(d.freeMutex);
        if (!d.freeOut.empty()) {
            index = d.freeOut.back();
            d.freeOut.pop_back();
        }
    }
    if (index < 0) {   // кодировщик не успел вернуть ни одного буфера — кадр пропускаем
        ++d.dropped;
        return;
    }
    QElapsedTimer t;
    t.start();
    d.convert(data, static_cast<uchar *>(d.out[index].ptr));
    d.convertNs += double(t.nsecsElapsed());

    if (d.firstUs < 0)
        d.firstUs = timeUs;
    const qint64 us = std::max<qint64>(timeUs - d.firstUs, d.lastUs + (d.queued ? 1000 : 0));
    d.lastUs = us;
    v4l2_plane pl {};
    pl.bytesused = unsigned(size_t(d.stride) * d.lines * 3 / 2);
    pl.length = unsigned(d.out[index].len);
    v4l2_buffer b {};
    b.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    b.memory = V4L2_MEMORY_MMAP;
    b.index = index;
    b.m.planes = &pl;
    b.length = 1;
    b.timestamp.tv_sec = us / 1000000;
    b.timestamp.tv_usec = us % 1000000;
    if (ioctl(d.fd, VIDIOC_QBUF, &b) < 0) {
        qWarning("naomi: видео: кадр не принят кодировщиком: %s", strerror(errno));
        std::lock_guard<std::mutex> lock(d.freeMutex);
        d.freeOut.push_back(index);
        ++d.dropped;
        return;
    }
    ++d.queued;
}

// Сжатый кадр → файл. Заголовок MP4 пишется с первым кадром: в нём кодировщик отдаёт SPS и PPS, без них
// описание потока в файле не составить.
void VideoRecorder::P::packet(const uchar *d, int n, qint64 us)
{
    if (failed || n <= 0)
        return;
    int headerEnd = 0;
    bool key = false;
    scanNals(d, n, &headerEnd, &key);
    if (!header) {
        if (headerEnd <= 0) {
            qWarning("naomi: видео: в первом кадре нет заголовков потока");
            failed = true;
            return;
        }
        stream = avformat_new_stream(mux, nullptr);
        AVCodecParameters *par = stream->codecpar;
        par->codec_type = AVMEDIA_TYPE_VIDEO;
        par->codec_id = AV_CODEC_ID_H264;
        par->width = outW;
        par->height = outH;
        par->format = AV_PIX_FMT_YUV420P;
        par->bit_rate = kBitrate;
        par->extradata = static_cast<uint8_t *>(av_mallocz(headerEnd + AV_INPUT_BUFFER_PADDING_SIZE));
        memcpy(par->extradata, d, headerEnd);
        par->extradata_size = headerEnd;
        stream->time_base = AVRational { 1, 90000 };
        stream->avg_frame_rate = AVRational { kFps, 1 };
        if (avformat_write_header(mux, nullptr) < 0) {
            qWarning("naomi: видео: заголовок файла не записан");
            failed = true;
            return;
        }
        header = true;
    }
    AVPacket *pkt = av_packet_alloc();
    if (av_new_packet(pkt, n) < 0) {
        av_packet_free(&pkt);
        failed = true;
        return;
    }
    memcpy(pkt->data, d, n);
    qint64 pts = av_rescale_q(us, AVRational { 1, 1000000 }, stream->time_base);
    if (pts <= lastPts)
        pts = lastPts + 1;
    lastPts = pts;
    pkt->pts = pkt->dts = pts;
    pkt->stream_index = stream->index;
    if (key)
        pkt->flags |= AV_PKT_FLAG_KEY;
    if (av_interleaved_write_frame(mux, pkt) < 0) {
        qWarning("naomi: видео: кадр не записан в файл");
        failed = true;
    } else {
        ++written;
        bytes += n;
    }
    av_packet_free(&pkt);
}

void VideoRecorder::P::run()
{
    while (!quit) {
        pollfd pf { fd, POLLIN | POLLOUT | POLLERR, 0 };
        // POLLOUT горит всегда, пока есть что забрать на входе; чтобы не крутиться впустую, после пустого круга спим
        if (poll(&pf, 1, 100) <= 0)
            continue;
        bool any = false;
        for (;;) {
            v4l2_plane pl {};
            v4l2_buffer b {};
            b.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
            b.memory = V4L2_MEMORY_MMAP;
            b.m.planes = &pl;
            b.length = 1;
            if (ioctl(fd, VIDIOC_DQBUF, &b) < 0)
                break;
            std::lock_guard<std::mutex> lock(freeMutex);
            freeOut.push_back(int(b.index));
            any = true;
        }
        for (;;) {
            v4l2_plane pl {};
            v4l2_buffer b {};
            b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
            b.memory = V4L2_MEMORY_MMAP;
            b.m.planes = &pl;
            b.length = 1;
            if (ioctl(fd, VIDIOC_DQBUF, &b) < 0)
                break;
            any = true;
            if (pl.bytesused)
                packet(static_cast<const uchar *>(cap[b.index].ptr), int(pl.bytesused),
                       qint64(b.timestamp.tv_sec) * 1000000 + b.timestamp.tv_usec);
            if (ioctl(fd, VIDIOC_QBUF, &b) < 0)
                qWarning("naomi: видео: буфер не вернулся кодировщику: %s", strerror(errno));
        }
        if (!any)
            usleep(3000);
    }
}

void VideoRecorder::P::shut()
{
    if (fd >= 0) {
        int t = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        ioctl(fd, VIDIOC_STREAMOFF, &t);
        t = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        ioctl(fd, VIDIOC_STREAMOFF, &t);
    }
    for (std::vector<Buf> *list : { &out, &cap }) {
        for (Buf &b : *list)
            if (b.ptr != MAP_FAILED)
                munmap(b.ptr, b.len);
        list->clear();
    }
    if (fd >= 0)
        ::close(fd);
    fd = -1;
    if (mux) {
        if (mux->pb)
            avio_closep(&mux->pb);
        avformat_free_context(mux);
        mux = nullptr;
    }
}

VideoRecorder::Result VideoRecorder::stop()
{
    P &d = *p;
    Result r;
    if (d.fd < 0)
        return r;
    // дождаться, пока кодировщик отдаст всё, что ему дали (до 2 с)
    QElapsedTimer t;
    t.start();
    while (d.written < d.queued && !d.failed && t.elapsed() < 2000)
        usleep(10000);
    d.quit = true;
    if (d.writer.joinable())
        d.writer.join();
    if (d.header && av_write_trailer(d.mux) < 0)
        d.failed = true;
    r.frames = d.written;
    r.dropped = d.dropped;
    r.bytes = d.bytes;
    r.ms = d.lastUs / 1000;
    r.convertMs = d.queued ? d.convertNs / d.queued / 1e6 : 0;
    r.ok = d.header && !d.failed && d.written > 0;
    const QByteArray path = d.path;
    d.shut();
    if (!r.ok)
        ::unlink(path.constData());
    return r;
}
