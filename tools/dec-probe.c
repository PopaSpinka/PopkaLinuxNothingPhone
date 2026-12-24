// Проба аппаратного раскодировщика (qcom-iris-decoder) по шагам. docs/CAMERA.md, «Видео».
// Вход — поток H.264 / HEVC в виде Annex-B, где каждый кадр начинается с метки AUD, или VP9 в контейнере IVF (-c vp9):
//   ffmpeg -f lavfi -i testsrc2=size=1280x720:rate=30 -frames 60 -c:v libx264 -bf 0
//          -bsf:v h264_metadata=aud=insert -f h264 t720.h264
// Как и enc-probe, пишет шаг в журнал на диске ДО действия (fsync).
//   ffmpeg -f lavfi -i testsrc2=size=1280x720:rate=30 -frames 60 -c:v libvpx-vp9 -b:v 2M -f ivf t720.ivf
//   dec-probe [-d /dev/video0] [-c h264|hevc|vp9] [-w 1280] [-h 720] [-s стоп_после_шага] [-l журнал] [-o кадры.nv12]
//             [-P байт] [-k кадров:o|c|x|d] файл
//   -k — остановить посреди раскодирования, когда получено столько кадров: o — STREAMOFF входа, потом выхода;
//        c — выхода, потом входа; x — просто закрыть; d — STOP декодеру и не ждать (docs/WEB.md, «Видеоблок падает»);
//        f — перемотка посреди потока, как делает GStreamer: STREAMOFF обеих очередей, STREAMON обеих, поток сначала
//   -r раз:f|s — после последнего кадра начать поток заново столько раз: f — STREAMOFF и STREAMON обеих очередей
//        (перемотка после конца, GStreamer), s — START декодеру без остановки очередей (Chromium)
// Собрать на телефоне: gcc -O2 -o dec-probe dec-probe.c
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int logfd = -1, step_no = 0, stop_after = 999;

static void say(const char *fmt, ...)
{
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b - 1, fmt, ap);
    va_end(ap);
    b[n++] = '\n';
    write(1, b, n);
    if (logfd >= 0) { write(logfd, b, n); fsync(logfd); }
}

static void step(const char *what)
{
    if (step_no >= stop_after) { say("стоп по -s после шага %d", step_no); exit(0); }
    usleep(300000);
    say("шаг %d: %s", ++step_no, what);
    usleep(300000);
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

struct buf { void *p; size_t len; };
static unsigned char *data;
static size_t dlen, dpos;
static int is_hevc, is_vp9, pad_to, kill_at, repeat; static char kill_mode, repeat_mode = 'f';   // pad_to: дополнить кадр нулями до стольких байт (драйвер поднимет частоту блока)

// следующий кадр: от метки AUD до следующей метки AUD
static size_t next_au(size_t from)
{
    for (size_t i = from + 4; i + 5 < dlen; i++) {
        if (data[i] || data[i + 1] || data[i + 2] != 1) continue;
        int t = is_hevc ? (data[i + 3] >> 1) & 63 : data[i + 3] & 31;
        if (t == (is_hevc ? 35 : 9))
            return (i > 0 && data[i - 1] == 0) ? i - 1 : i;
    }
    return dlen;
}

static int qcap(int fd, int i)
{
    struct v4l2_plane pl = {0};
    struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, .memory = V4L2_MEMORY_MMAP, .index = i, .m.planes = &pl, .length = 1 };
    return ioctl(fd, VIDIOC_QBUF, &b);
}

int main(int argc, char **argv)
{
    const char *dev = "/dev/video0", *logp = "dec-probe.log", *out = NULL, *codec = "h264";
    int w = 1280, h = 720, o;
    while ((o = getopt(argc, argv, "d:w:h:c:s:l:o:P:k:r:")) != -1) {
        switch (o) {
        case 'd': dev = optarg; break;
        case 'w': w = atoi(optarg); break;
        case 'h': h = atoi(optarg); break;
        case 'c': codec = optarg; break;
        case 's': stop_after = atoi(optarg); break;
        case 'l': logp = optarg; break;
        case 'o': out = optarg; break;
        case 'P': pad_to = atoi(optarg); break;
        case 'r': repeat = atoi(optarg); if (strchr(optarg, ':')) repeat_mode = strchr(optarg, ':')[1]; break;
        case 'k': kill_at = atoi(optarg); kill_mode = strchr(optarg, ':') ? strchr(optarg, ':')[1] : 'x'; break;
        }
    }
    if (optind >= argc) { fprintf(stderr, "нужен файл\n"); return 1; }
    is_hevc = !strcmp(codec, "hevc");
    is_vp9 = !strcmp(codec, "vp9");
    logfd = open(logp, O_WRONLY | O_CREAT | O_APPEND, 0644);
    int in = open(argv[optind], O_RDONLY);
    struct stat st;
    if (in < 0 || fstat(in, &st) < 0) { perror("файл"); return 1; }
    dlen = st.st_size;
    data = mmap(NULL, dlen, PROT_READ, MAP_PRIVATE, in, 0);
    say("==== dec-probe %s, %zu байт, %s", argv[optind], dlen, codec);

    step("открыть устройство");
    int fd = open(dev, O_RDWR | O_NONBLOCK);
    if (fd < 0) { say("   open: %s", strerror(errno)); return 1; }

    step("формат сжатого входа (OUTPUT) и подписка на события");
    struct v4l2_format fo = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE };
    fo.fmt.pix_mp.width = w; fo.fmt.pix_mp.height = h;
    fo.fmt.pix_mp.pixelformat = is_vp9 ? V4L2_PIX_FMT_VP9 : is_hevc ? V4L2_PIX_FMT_HEVC : V4L2_PIX_FMT_H264;
    fo.fmt.pix_mp.num_planes = 1;
    if (ioctl(fd, VIDIOC_S_FMT, &fo) < 0) { say("   S_FMT: %s", strerror(errno)); return 1; }
    say("   буфер входа %u байт", fo.fmt.pix_mp.plane_fmt[0].sizeimage);
    struct v4l2_event_subscription es = { .type = V4L2_EVENT_SOURCE_CHANGE };
    if (ioctl(fd, VIDIOC_SUBSCRIBE_EVENT, &es) < 0) say("   SUBSCRIBE: %s", strerror(errno));
    es.type = V4L2_EVENT_EOS; ioctl(fd, VIDIOC_SUBSCRIBE_EVENT, &es);

    step("REQBUFS входа и mmap");
    struct v4l2_requestbuffers rb = { .count = 4, .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, .memory = V4L2_MEMORY_MMAP };
    if (ioctl(fd, VIDIOC_REQBUFS, &rb) < 0) { say("   REQBUFS: %s", strerror(errno)); return 1; }
    int nout = rb.count;
    struct buf bo[32], bc[64];
    for (int i = 0; i < nout; i++) {
        struct v4l2_plane pl = {0};
        struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, .memory = V4L2_MEMORY_MMAP, .index = i, .m.planes = &pl, .length = 1 };
        if (ioctl(fd, VIDIOC_QUERYBUF, &b) < 0) { say("   QUERYBUF: %s", strerror(errno)); return 1; }
        bo[i].len = pl.length;
        bo[i].p = mmap(NULL, pl.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, pl.m.mem_offset);
    }
    say("   ок: %d × %zu", nout, bo[0].len);

    step("STREAMON входа");
    int t = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    if (ioctl(fd, VIDIOC_STREAMON, &t) < 0) { say("   STREAMON: %s", strerror(errno)); return 1; }
    say("   ок");

    step("первый сжатый кадр на вход, ждём «размер известен»");
    int free_out[32], nfree = 0, sent = 0, got = 0, cap_on = 0, ncap = 0, eos_sent = 0;
    for (int i = nout - 1; i >= 0; i--) free_out[nfree++] = i;
    int of = out ? open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1;
    double t0 = 0, tlast = 0;
    long outbytes = 0;
    int last_seen, last_index = -1, pass = 0;
again:
    last_seen = 0;
    for (;;) {
        while (nfree > 0 && dpos < dlen) {
            size_t start = dpos, e, n;
            if (is_vp9) {                        // IVF: заголовок файла 32 байта, у кадра — 4 байта длины и 8 — время
                if (dpos == 0) dpos = 32;
                if (dpos + 12 > dlen) { dpos = dlen; break; }
                n = data[dpos] | data[dpos + 1] << 8 | data[dpos + 2] << 16 | (size_t)data[dpos + 3] << 24;
                start = dpos + 12;
                e = start + n > dlen ? dlen : start + n;
                n = e - start;
            } else {
                e = next_au(dpos);
                n = e - dpos;
            }
            int i = free_out[--nfree];
            if (n > bo[i].len) { say("   кадр %zu больше буфера", n); return 1; }
            memcpy(bo[i].p, data + start, n);
            size_t used = n;
            if (pad_to > (int)n && (size_t)pad_to <= bo[i].len) { memset((char *)bo[i].p + n, 0, pad_to - n); used = pad_to; }
            struct v4l2_plane pl = { .bytesused = used, .length = bo[i].len };
            struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, .memory = V4L2_MEMORY_MMAP, .index = i, .m.planes = &pl, .length = 1 };
            b.timestamp.tv_sec = sent / 30; b.timestamp.tv_usec = (sent % 30) * 33333;
            if (ioctl(fd, VIDIOC_QBUF, &b) < 0) { say("   QBUF вход: %s", strerror(errno)); return 1; }
            if (sent == 0) say("   первый кадр отдан (%zu байт)", n);
            sent++; dpos = e;
            if (!cap_on) break;                 // до события размера — по одному
        }
        if (dpos >= dlen && !eos_sent && cap_on) {
            struct v4l2_decoder_cmd dc = { .cmd = V4L2_DEC_CMD_STOP };
            ioctl(fd, VIDIOC_DECODER_CMD, &dc);
            eos_sent = 1;
        }
        struct pollfd pf = { .fd = fd, .events = POLLIN | POLLOUT | POLLPRI };
        int pr = poll(&pf, 1, 3000);
        if (pr == 0) { say("   3 с тишины: отдано %d, получено %d", sent, got); break; }
        if (pf.revents & POLLERR && !(pf.revents & (POLLPRI | POLLOUT))) { say("   POLLERR"); break; }
        static int errs;                        // POLLERR вместе с POLLOUT без конца — сеанс сломан, не крутиться впустую
        if (pf.revents & POLLERR) { if (++errs > 500) { say("   POLLERR без конца: отдано %d, получено %d", sent, got); break; } usleep(2000); }
        else errs = 0;
        if (pf.revents & POLLPRI) {
            struct v4l2_event ev;
            while (ioctl(fd, VIDIOC_DQEVENT, &ev) == 0) {
                if (ev.type == V4L2_EVENT_EOS) say("   событие: конец потока");
                if (ev.type != V4L2_EVENT_SOURCE_CHANGE || cap_on) continue;
                say("   событие: размер известен");
                if (ncap) goto cap_start;       // перемотка способом w: буферы выхода уже есть, только запустить
                step("формат выхода (CAPTURE), REQBUFS, mmap");
                struct v4l2_format fc = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE };
                ioctl(fd, VIDIOC_G_FMT, &fc);
                char *f = (char *)&fc.fmt.pix_mp.pixelformat;
                say("   выход %ux%u %c%c%c%c, буфер %u", fc.fmt.pix_mp.width, fc.fmt.pix_mp.height, f[0], f[1], f[2], f[3],
                    fc.fmt.pix_mp.plane_fmt[0].sizeimage);
                struct v4l2_control mc = { .id = V4L2_CID_MIN_BUFFERS_FOR_CAPTURE };
                ioctl(fd, VIDIOC_G_CTRL, &mc);
                struct v4l2_requestbuffers rc = { .count = mc.value + 4, .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, .memory = V4L2_MEMORY_MMAP };
                if (ioctl(fd, VIDIOC_REQBUFS, &rc) < 0) { say("   REQBUFS выход: %s", strerror(errno)); return 1; }
                ncap = rc.count;
                for (int i = 0; i < ncap; i++) {
                    struct v4l2_plane pl = {0};
                    struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, .memory = V4L2_MEMORY_MMAP, .index = i, .m.planes = &pl, .length = 1 };
                    ioctl(fd, VIDIOC_QUERYBUF, &b);
                    bc[i].len = pl.length;
                    bc[i].p = mmap(NULL, pl.length, PROT_READ, MAP_SHARED, fd, pl.m.mem_offset);
                }
                say("   ок: %d буферов (минимум %d)", ncap, mc.value);
cap_start:
                step("STREAMON выхода и QBUF его буферов");
                t = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
                if (ioctl(fd, VIDIOC_STREAMON, &t) < 0) { say("   STREAMON выход: %s", strerror(errno)); return 1; }
                for (int i = 0; i < ncap; i++)
                    if (qcap(fd, i) < 0) { say("   QBUF выход %d: %s", i, strerror(errno)); return 1; }
                say("   ок");
                cap_on = 1; t0 = now();
                step("ждём раскодированные кадры");
            }
        }
        if (pf.revents & POLLOUT) {
            struct v4l2_plane pl = {0};
            struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, .memory = V4L2_MEMORY_MMAP, .m.planes = &pl, .length = 1 };
            if (ioctl(fd, VIDIOC_DQBUF, &b) == 0) free_out[nfree++] = b.index;
        }
        if (cap_on && (pf.revents & POLLIN)) {
            struct v4l2_plane pl = {0};
            struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, .memory = V4L2_MEMORY_MMAP, .m.planes = &pl, .length = 1 };
            if (ioctl(fd, VIDIOC_DQBUF, &b) == 0) {
                if (pl.bytesused) {
                    if (got == 0) say("   первый кадр: %u байт", pl.bytesused);
                    got++; outbytes += pl.bytesused; tlast = now();
                    if (kill_at && got == kill_at && strchr("fwpg", kill_mode)) {
                        say("   перемотка посреди потока (%d кадров)", got);
                        kill_at = 0; last_index = -1;
                        goto restart;
                    }
                    if (kill_at && got == kill_at) {
                        say("   стоп посреди потока (%d кадров), способ %c", got, kill_mode);
                        int to = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, tc = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
                        double a = now();
                        if (kill_mode == 'o') { ioctl(fd, VIDIOC_STREAMOFF, &to); say("   STREAMOFF входа: %.2f с", now() - a); ioctl(fd, VIDIOC_STREAMOFF, &tc); }
                        if (kill_mode == 'c') { ioctl(fd, VIDIOC_STREAMOFF, &tc); say("   STREAMOFF выхода: %.2f с", now() - a); ioctl(fd, VIDIOC_STREAMOFF, &to); }
                        if (kill_mode == 'd') { struct v4l2_decoder_cmd dc = { .cmd = V4L2_DEC_CMD_STOP }; ioctl(fd, VIDIOC_DECODER_CMD, &dc); }
                        say("   остановлено за %.2f с, закрываю", now() - a);
                        a = now(); close(fd); say("   закрыто за %.2f с", now() - a);
                        return 0;
                    }
                    if (of >= 0 && got <= 3) write(of, bc[b.index].p, pl.bytesused);
                }
                if (b.flags & V4L2_BUF_FLAG_LAST) { say("   последний кадр"); last_seen = 1; last_index = b.index; break; }
                qcap(fd, b.index);
            }
        }
    }
    if (got > 1) say("   раскодировано %d кадров за %.2f с = %.1f к/с", got, tlast - t0, got / (tlast - t0));
    else say("   раскодировано кадров: %d", got);

    if (last_seen && pass < repeat) {
        int r, to, tc;
restart:
        to = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE; tc = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        pass++;
        if (last_index < 0 || repeat_mode == 'f' || repeat_mode == 'g') {
            say("   проход %d: STREAMOFF и STREAMON обеих очередей", pass + 1);
            r = ioctl(fd, VIDIOC_STREAMOFF, &to); say("   STREAMOFF входа: %s", r ? strerror(errno) : "ок");
            r = ioctl(fd, VIDIOC_STREAMOFF, &tc); say("   STREAMOFF выхода: %s", r ? strerror(errno) : "ок");
            if (kill_mode == 'g' || repeat_mode == 'g') {   // порядок GStreamer: сначала выход и его буферы, потом вход
                r = ioctl(fd, VIDIOC_STREAMON, &tc); say("   способ g: STREAMON выхода первым: %s", r ? strerror(errno) : "ок");
                for (int i = 0; i < ncap; i++)
                    if (qcap(fd, i) < 0) { say("   QBUF выход %d: %s", i, strerror(errno)); return 1; }
                r = ioctl(fd, VIDIOC_STREAMON, &to); say("   STREAMON входа: %s", r ? strerror(errno) : "ок");
                if (r) return 1;
                nfree = 0;
                for (int i = nout - 1; i >= 0; i--) free_out[nfree++] = i;
                dpos = 0; eos_sent = 0; got = 0; sent = 0; t0 = now();
                goto again;
            }
            r = ioctl(fd, VIDIOC_STREAMON, &to); say("   STREAMON входа: %s", r ? strerror(errno) : "ок");
            if (kill_mode == 'w') {             // как при первом запуске: кадр на вход, ждать «размер известен», потом выход
                say("   способ w: выход запустим после события размера");
                nfree = 0;
                for (int i = nout - 1; i >= 0; i--) free_out[nfree++] = i;
                cap_on = 0; dpos = 0; eos_sent = 0; got = 0; sent = 0; t0 = now();
                goto again;
            }
            if (kill_mode == 'p') {             // пауза: упадёт ли прошивка ещё до запуска выхода
                struct pollfd pp = { .fd = fd, .events = POLLPRI };
                int q = poll(&pp, 1, 700);
                say("   способ p: 0,7 с после STREAMON входа: poll=%d revents=%#x", q, pp.revents);
            }
            r = ioctl(fd, VIDIOC_STREAMON, &tc); say("   STREAMON выхода: %s", r ? strerror(errno) : "ок");
            nfree = 0;
            for (int i = nout - 1; i >= 0; i--) free_out[nfree++] = i;
            for (int i = 0; i < ncap; i++)
                if (qcap(fd, i) < 0) { say("   QBUF выход %d: %s", i, strerror(errno)); return 1; }
        } else {
            struct v4l2_decoder_cmd dc = { .cmd = V4L2_DEC_CMD_START };
            r = ioctl(fd, VIDIOC_DECODER_CMD, &dc);
            say("   проход %d: START декодеру: %s", pass + 1, r ? strerror(errno) : "ок");
            if (qcap(fd, last_index) < 0) say("   QBUF выход %d: %s", last_index, strerror(errno));
        }
        dpos = 0; eos_sent = 0; got = 0; sent = 0; t0 = now();
        goto again;
    }

    step("STREAMOFF и закрыть");
    t = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE; ioctl(fd, VIDIOC_STREAMOFF, &t);
    t = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE; ioctl(fd, VIDIOC_STREAMOFF, &t);
    close(fd);
    say("конец, всё прошло");
    return 0;
}
