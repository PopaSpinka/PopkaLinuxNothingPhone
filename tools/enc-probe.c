// Проба аппаратного кодировщика (qcom-iris-encoder) по шагам. docs/CAMERA.md, «Видео».
// После каждого шага пишет строку в журнал на диске и сбрасывает её (fsync): если телефон
// перезагрузится, последняя строка покажет, на каком шаге.
//   enc-probe [-d /dev/video1] [-w 1280] [-h 720] [-c h264|hevc] [-n кадров] [-s стоп_после_шага]
//             [-o файл.bin] [-l журнал] [-b бит/с] [-f кадров/с] [-p пауза_мс]
// Собрать на телефоне: gcc -O2 -o enc-probe enc-probe.c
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
#include <time.h>
#include <unistd.h>

static int logfd = -1, step_no = 0, stop_after = 999, pause_ms = 300;

static void say(const char *fmt, ...)
{
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b - 1, fmt, ap);
    va_end(ap);
    b[n++] = '\n';
    write(1, b, n);
    if (logfd >= 0) {
        write(logfd, b, n);
        fsync(logfd);
    }
}

// объявить шаг ДО ioctl: если на нём упадём, в журнале останется «шаг N: …»
static void step(const char *what)
{
    if (step_no >= stop_after) {
        say("стоп по -s после шага %d", step_no);
        exit(0);
    }
    usleep(pause_ms * 1000);
    say("шаг %d: %s", ++step_no, what);
    usleep(pause_ms * 1000);
}

static int xi(int fd, unsigned long req, void *arg, const char *name)
{
    int r = ioctl(fd, req, arg);
    if (r < 0)
        say("   %s: ошибка %d (%s)", name, errno, strerror(errno));
    else
        say("   %s: ок", name);
    return r;
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

#define NB 8
struct buf { void *p; size_t len; };

int main(int argc, char **argv)
{
    const char *dev = "/dev/video1", *out = NULL, *logp = "enc-probe.log", *codec = "h264";
    int w = 1280, h = 720, frames = 30, bitrate = 8000000, fps = 30, o;
    int crop = 0, level = 0, realts = 0, noise = 0, once = 0, drawn[32] = {0}; unsigned lastsz = 0;
    long dbg = -1;
    const char *extra[16]; int nextra = 0;
    while ((o = getopt(argc, argv, "d:w:h:c:n:s:o:l:b:f:p:x:C:SLTNR")) != -1) {
        switch (o) {
        case 'd': dev = optarg; break;
        case 'w': w = atoi(optarg); break;
        case 'h': h = atoi(optarg); break;
        case 'c': codec = optarg; break;
        case 'n': frames = atoi(optarg); break;
        case 's': stop_after = atoi(optarg); break;
        case 'o': out = optarg; break;
        case 'l': logp = optarg; break;
        case 'b': bitrate = atoi(optarg); break;
        case 'S': crop = 1; break;        // S_SELECTION: обрезка входа до w × h (как делает оболочка)
        case 'R': once = 1; break;        // рисовать каждый буфер входа один раз: мерить кодировщик, а не рисование
        case 'N': noise = 1; break;       // шум в яркости, как у датчика камеры
        case 'L': level = 1; break;       // задать уровень H.264 5.0
        case 'T': realts = 1; break;      // время кадров — настоящее (часы), а не номер / частота
        case 'f': fps = atoi(optarg); break;
        case 'C': if (nextra < 16) extra[nextra++] = optarg; break;   // доп. настройка: имя=значение
        case 'p': pause_ms = atoi(optarg); break;
        case 'x': dbg = strtol(optarg, NULL, 0); break;
        }
    }
    logfd = open(logp, O_WRONLY | O_CREAT | O_APPEND, 0644);
    say("==== enc-probe %dx%d %s, кадров %d, %d бит/с, %d к/с", w, h, codec, frames, bitrate, fps);
    __u32 fourcc = strcmp(codec, "hevc") ? V4L2_PIX_FMT_H264 : V4L2_PIX_FMT_HEVC;

    step("открыть устройство");
    int fd = open(dev, O_RDWR | O_NONBLOCK);
    if (fd < 0) { say("   open: %s", strerror(errno)); return 1; }
    if (dbg >= 0) {
        /* переключатели отладочного ядра (правка 0099): 0x10000 — сбросить */
        struct v4l2_control x = { .id = 0x009818f0, .value = dbg };
        say("   переключатели отладки %#lx", dbg);
        xi(fd, VIDIOC_S_CTRL, &x, "S_CTRL отладка");
    }

    step("формат сжатого выхода (CAPTURE)");
    struct v4l2_format fc = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE };
    fc.fmt.pix_mp.width = w; fc.fmt.pix_mp.height = h;
    fc.fmt.pix_mp.pixelformat = fourcc; fc.fmt.pix_mp.num_planes = 1;
    xi(fd, VIDIOC_S_FMT, &fc, "S_FMT capture");
    say("   получили %ux%u, буфер %u байт", fc.fmt.pix_mp.width, fc.fmt.pix_mp.height,
        fc.fmt.pix_mp.plane_fmt[0].sizeimage);

    step("формат сырого входа (OUTPUT, NV12)");
    struct v4l2_format fo = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE };
    fo.fmt.pix_mp.width = w; fo.fmt.pix_mp.height = h;
    fo.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV12; fo.fmt.pix_mp.num_planes = 1;
    xi(fd, VIDIOC_S_FMT, &fo, "S_FMT output");
    __u32 stride = fo.fmt.pix_mp.plane_fmt[0].bytesperline, ah = fo.fmt.pix_mp.height;
    say("   получили %ux%u, строка %u, буфер %u байт", fo.fmt.pix_mp.width, ah, stride,
        fo.fmt.pix_mp.plane_fmt[0].sizeimage);

    step("частота кадров и поток");
    struct v4l2_streamparm sp = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE };
    sp.parm.output.timeperframe.numerator = 1; sp.parm.output.timeperframe.denominator = fps;
    xi(fd, VIDIOC_S_PARM, &sp, "S_PARM output");
    struct v4l2_streamparm spc = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE };
    spc.parm.capture.timeperframe.numerator = 1; spc.parm.capture.timeperframe.denominator = fps;
    xi(fd, VIDIOC_S_PARM, &spc, "S_PARM capture");
    struct v4l2_control c = { .id = V4L2_CID_MPEG_VIDEO_BITRATE, .value = bitrate };
    xi(fd, VIDIOC_S_CTRL, &c, "S_CTRL bitrate");
    for (int i = 0; i < nextra; i++) {
        /* имена: mode (0 VBR, 1 CBR), minqp, maxqp, peak, rc (0/1), gop, или число — номер настройки */
        static const struct { const char *n; __u32 id; } names[] = {
            { "mode", V4L2_CID_MPEG_VIDEO_BITRATE_MODE }, { "minqp", V4L2_CID_MPEG_VIDEO_H264_MIN_QP },
            { "maxqp", V4L2_CID_MPEG_VIDEO_H264_MAX_QP }, { "peak", V4L2_CID_MPEG_VIDEO_BITRATE_PEAK },
            { "rc", V4L2_CID_MPEG_VIDEO_FRAME_RC_ENABLE }, { "gop", V4L2_CID_MPEG_VIDEO_GOP_SIZE },
            { "l0br", V4L2_CID_MPEG_VIDEO_H264_HIER_CODING_L0_BR },
        };
        const char *eq = strchr(extra[i], '=');
        if (!eq) continue;
        __u32 id = 0;
        for (unsigned k = 0; k < sizeof names / sizeof names[0]; k++)
            if (strlen(names[k].n) == (size_t)(eq - extra[i]) && !strncmp(names[k].n, extra[i], eq - extra[i]))
                id = names[k].id;
        if (!id) id = strtoul(extra[i], NULL, 0);
        struct v4l2_control ec = { .id = id, .value = atoi(eq + 1) };
        say("   настройка %s (%#x)", extra[i], id);
        xi(fd, VIDIOC_S_CTRL, &ec, "S_CTRL доп.");
    }
    if (crop) {
        struct v4l2_selection sel = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT, .target = V4L2_SEL_TGT_CROP };
        sel.r.width = w; sel.r.height = h;
        xi(fd, VIDIOC_S_SELECTION, &sel, "S_SELECTION crop");
    }
    if (level) {
        struct v4l2_control lc = { .id = V4L2_CID_MPEG_VIDEO_H264_LEVEL, .value = V4L2_MPEG_VIDEO_H264_LEVEL_5_0 };
        xi(fd, VIDIOC_S_CTRL, &lc, "S_CTRL level");
    }

    step("REQBUFS входа (OUTPUT)");
    struct v4l2_requestbuffers rb = { .count = NB, .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, .memory = V4L2_MEMORY_MMAP };
    if (xi(fd, VIDIOC_REQBUFS, &rb, "REQBUFS output") < 0) return 1;
    int nout = rb.count; say("   буферов %d", nout);

    step("REQBUFS выхода (CAPTURE)");
    struct v4l2_requestbuffers rc = { .count = NB, .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, .memory = V4L2_MEMORY_MMAP };
    if (xi(fd, VIDIOC_REQBUFS, &rc, "REQBUFS capture") < 0) return 1;
    int ncap = rc.count; say("   буферов %d", ncap);

    step("mmap буферов");
    struct buf bo[32], bc[32];
    for (int i = 0; i < nout; i++) {
        struct v4l2_plane pl = {0};
        struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, .memory = V4L2_MEMORY_MMAP, .index = i, .m.planes = &pl, .length = 1 };
        if (ioctl(fd, VIDIOC_QUERYBUF, &b) < 0) { say("   QUERYBUF out %d: %s", i, strerror(errno)); return 1; }
        bo[i].len = pl.length;
        bo[i].p = mmap(NULL, pl.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, pl.m.mem_offset);
        if (bo[i].p == MAP_FAILED) { say("   mmap out: %s", strerror(errno)); return 1; }
    }
    for (int i = 0; i < ncap; i++) {
        struct v4l2_plane pl = {0};
        struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, .memory = V4L2_MEMORY_MMAP, .index = i, .m.planes = &pl, .length = 1 };
        if (ioctl(fd, VIDIOC_QUERYBUF, &b) < 0) { say("   QUERYBUF cap %d: %s", i, strerror(errno)); return 1; }
        bc[i].len = pl.length;
        bc[i].p = mmap(NULL, pl.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, pl.m.mem_offset);
        if (bc[i].p == MAP_FAILED) { say("   mmap cap: %s", strerror(errno)); return 1; }
    }
    say("   ок: вход %d × %zu, выход %d × %zu", nout, bo[0].len, ncap, bc[0].len);

    step("STREAMON входа (OUTPUT)");
    int t = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    if (xi(fd, VIDIOC_STREAMON, &t, "STREAMON output") < 0) return 1;

    step("STREAMON выхода (CAPTURE)");
    t = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if (xi(fd, VIDIOC_STREAMON, &t, "STREAMON capture") < 0) return 1;

    step("QBUF всех буферов выхода");
    for (int i = 0; i < ncap; i++) {
        struct v4l2_plane pl = {0};
        struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, .memory = V4L2_MEMORY_MMAP, .index = i, .m.planes = &pl, .length = 1 };
        if (ioctl(fd, VIDIOC_QBUF, &b) < 0) { say("   QBUF cap %d: %s", i, strerror(errno)); return 1; }
    }
    say("   ок");

    step("первый кадр на вход (QBUF)");
    int of = out ? open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1;
    int sent = 0, got = 0, free_out[32], nfree = 0;
    long bytes = 0;
    for (int i = nout - 1; i >= 0; i--) free_out[nfree++] = i;
    double t0 = now(), tlast = t0;
    int announced = 0;
    while (got < frames) {
        while (nfree > 0 && sent < frames) {
            int i = free_out[--nfree];
            // движущаяся картинка: наклонные полосы яркости и плывущий цвет
            unsigned char *y = bo[i].p, *uv = y + stride * ah;
            if (!once || !drawn[i])
            for (int r = 0; r < h; r++)
                for (int x = 0; x < w; x++)
                    y[r * stride + x] = (unsigned char)(((x + r + sent * 4) >> 1) ^ (((x >> 6) + (r >> 6)) * 37)) + (noise ? (rand() & 7) : 0);
            if (!once || !drawn[i])
            for (int r = 0; r < h / 2; r++)
                for (int x = 0; x < w; x += 2) {
                    uv[r * stride + x] = (unsigned char)(128 + 60 * ((x + sent * 2) & 255) / 255);
                    uv[r * stride + x + 1] = (unsigned char)(128 + 60 * (r & 255) / 255);
                }
            drawn[i] = 1;
            struct v4l2_plane pl = { .bytesused = stride * ah * 3 / 2, .length = bo[i].len };
            struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, .memory = V4L2_MEMORY_MMAP, .index = i, .m.planes = &pl, .length = 1 };
            b.timestamp.tv_sec = sent / fps; b.timestamp.tv_usec = (sent % fps) * 1000000 / fps;
            if (realts) { double tn = now() - t0; b.timestamp.tv_sec = (long)tn; b.timestamp.tv_usec = (long)((tn - (long)tn) * 1e6); usleep(1000000 / fps); }
            if (ioctl(fd, VIDIOC_QBUF, &b) < 0) { say("   QBUF out: %s", strerror(errno)); return 1; }
            if (sent == 0) say("   первый кадр отдан");
            sent++;
        }
        if (!announced) { announced = 1; step("ждём первый сжатый кадр (poll + DQBUF)"); }
        struct pollfd pf = { .fd = fd, .events = POLLIN | POLLOUT | POLLERR };
        int pr = poll(&pf, 1, 3000);
        if (pr == 0) { say("   3 с тишины: отдано %d, получено %d", sent, got); return 2; }
        if (pf.revents & POLLERR) { say("   POLLERR"); return 2; }
        if (pf.revents & POLLOUT) {
            struct v4l2_plane pl = {0};
            struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, .memory = V4L2_MEMORY_MMAP, .m.planes = &pl, .length = 1 };
            if (ioctl(fd, VIDIOC_DQBUF, &b) == 0) free_out[nfree++] = b.index;
        }
        if (pf.revents & POLLIN) {
            struct v4l2_plane pl = {0};
            struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, .memory = V4L2_MEMORY_MMAP, .m.planes = &pl, .length = 1 };
            if (ioctl(fd, VIDIOC_DQBUF, &b) == 0) {
                if (got == 0) say("   первый сжатый кадр: %u байт", pl.bytesused);
                if (pl.bytesused) { got++; bytes += pl.bytesused; tlast = now(); lastsz = pl.bytesused; }
                if (of >= 0) write(of, bc[b.index].p, pl.bytesused);
                if (ioctl(fd, VIDIOC_QBUF, &b) < 0) { say("   QBUF cap: %s", strerror(errno)); return 1; }
            }
        }
    }
    double dt = tlast - t0;
    say("   сжато %d кадров за %.2f с = %.1f к/с; %ld байт, %.2f Мбит/с при %d к/с", got, dt, got / dt,
        bytes, bytes * 8.0 * fps / got / 1e6, fps);
    say("   последний кадр: %u байт", lastsz);

    step("STREAMOFF обоих");
    t = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE; xi(fd, VIDIOC_STREAMOFF, &t, "STREAMOFF output");
    t = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE; xi(fd, VIDIOC_STREAMOFF, &t, "STREAMOFF capture");
    step("закрыть");
    close(fd);
    say("конец, всё прошло");
    return 0;
}
