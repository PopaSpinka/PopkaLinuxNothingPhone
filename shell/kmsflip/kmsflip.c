// Прослойка между Qt (eglfs_kms) и ядром — docs/SMOOTH.md, раздел 7. Подключается через LD_PRELOAD.
//
// 1. Передача кадра экрану — в нашем потоке. Qt отдаёт кадр ядру с пометкой «не ждать»
//    (DRM_MODE_ATOMIC_NONBLOCK): ядро ставит передачу в общую очередь своих рабочих потоков. У экрана
//    Nothing Phone 1 на передачу есть около миллисекунды после прошлого кадра (он принимает кадр 7,75 мс из
//    8,35), и когда процессор занят программой, очередь эту миллисекунду съедает — кадр выходит на период позже.
//    Здесь пометка снимается: ядро выполняет передачу сразу, в потоке отрисовки оболочки, у которого приоритет
//    (shell/app/thread_boost.h). Вызов возвращается, когда экран принял кадр; Qt всё равно ждал бы этого же.
//    Выключить: NAOMI_KMS_NONBLOCK=1.
// 2. Запись для замеров (только при NAOMI_FRAMESTATS=1): когда кадр отдан ядру и когда ядро сообщило о смене
//    кадра (с номером обновления экрана). По просьбе — файл /tmp/naomi-kms.req — пишет /tmp/naomi-kms.txt.
//    Разбор — device/naomi-frames (tools/phone frames).
// 3. Настоящий такт экрана — программам (docs/SMOOTH.md, раздел 8). Ядро с каждым кадром сообщает момент обновления
//    экрана; по ним здесь ведётся ровная «сетка» (момент и период: у этого экрана около 8,351 мс, и он плавает) и
//    записывается в файл $XDG_RUNTIME_DIR/naomi-vsync. Браузер ведёт по нему такт кадров своего движка
//    (QTWEBENGINE_VSYNC_FILE, device/webengine/0001-display-pacing.patch): иначе его кадры расходятся с экраном.
//    Формат — 24 байта: «VSYN», счётчик (нечётный — идёт запись), момент недавнего обновления и период, нс,
//    CLOCK_MONOTONIC.
// 4. Настоящее время касаний (docs/SMOOTH.md, раздел 8). Qt, читая тачскрин через libinput, время ядра не берёт: на
//    касании оказывается момент, когда до него дошёл поток интерфейса. Здесь запоминается время ядра каждого
//    сообщения тачскрина и момент, когда Qt его прочёл; оболочка по этому моменту находит время ядра
//    (naomi_touch_frame_time, зовёт shell/app/shell_touch.cpp) и ставит его на касание, уходящее программе.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#define RING 16384
struct rec { char kind; int64_t t0, t1, a, b; };
static struct rec *ring;            // есть — запись включена
static unsigned long count;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int nonblock;                // 1 — оставить как у Qt

// такт экрана программам (пункт 3)
struct vsync_file { uint32_t magic; uint32_t seq; int64_t timebase_ns; int64_t period_ns; };
static struct vsync_file *vsync;    // общий файл; нет — не удалось создать
static double vs_base, vs_period;   // сетка: момент последнего обновления и период, нс
static int64_t vs_last;             // прошлый момент от ядра
static int vs_seen;                 // сколько первых пауз просмотрено (выбор начального периода)
#define VS_FIRST 31

static void vsync_open(void)
{
    const char *dir = getenv("XDG_RUNTIME_DIR");
    char path[256];
    if (!dir || snprintf(path, sizeof path, "%s/naomi-vsync", dir) >= (int)sizeof path)
        return;
    const int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0)
        return;
    if (ftruncate(fd, sizeof *vsync) == 0) {
        void *map = mmap(NULL, sizeof *vsync, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (map != MAP_FAILED) {
            vsync = map;
            memset(vsync, 0, sizeof *vsync);
        }
    }
    close(fd);
}

static int cmp_double(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

// момент обновления экрана от ядра (поток, читающий события экрана)
// Не каждая метка ядра лежит на сетке экрана: после пропущенного обновления и после простоя метка бывает позже на
// 0,2–5 мс (ядро отмечает, когда кадр доделан, а не когда экран обновился), а следующая — снова на сетке. Поэтому
// сетку двигают только метки, которые с ней сходятся; переставляют её три метки подряд, сошедшиеся между собой.
static void vsync_note(int64_t t)
{
    static double first[VS_FIRST];   // первые паузы: начальный период — их середина (медиана)
    static int strange;              // сколько меток подряд мимо сетки
    static double cand;              // последняя метка мимо сетки
    static int cand_n;               // сколько таких меток подряд сошлись между собой
    if (!vsync || t <= vs_last)
        return;
    const double dt = (double)(t - vs_last);
    const int first_one = vs_last == 0;
    vs_last = t;
    if (vs_period == 0) {
        if (!first_one && dt > 2e6 && dt < 100e6) {
            first[vs_seen++] = dt;
            if (vs_seen == VS_FIRST) {
                qsort(first, VS_FIRST, sizeof first[0], cmp_double);
                vs_period = first[VS_FIRST / 2];
                vs_base = (double)t;
                strange = cand_n = 0;
            }
        }
        return;
    }
    const double k = round(((double)t - vs_base) / vs_period);
    const double off = (double)t - (vs_base + k * vs_period);   // на сколько метка мимо сетки
    if (fabs(off) < 150e3) {
        strange = cand_n = 0;
        if (k >= 1 && k <= 4 && dt < 4.5 * vs_period)
            vs_period += off / k * 0.02;                         // период — медленно
        vs_base = vs_base + k * vs_period + off * 0.2;           // момент — быстрее: дрожание меток ±6 мкс
    } else {
        const double ck = round(((double)t - cand) / vs_period);
        const int agree = cand_n > 0 && ck >= 1 && fabs((double)t - cand - ck * vs_period) < 100e3;
        cand_n = agree ? cand_n + 1 : 1;
        cand = (double)t;
        if (cand_n >= 3) {                                       // сетка правда сдвинулась
            vs_base = (double)t;
            strange = cand_n = 0;
        } else if (++strange >= 60) {                            // ничего не сходится: сменилась частота — мерить заново
            vs_period = 0;
            vs_seen = 0;
            return;
        } else {
            return;                                              // случайная метка: сетку не трогать
        }
    }
    if (vs_period == 0)
        return;
    __atomic_add_fetch(&vsync->seq, 1, __ATOMIC_SEQ_CST);
    vsync->magic = 0x4e595356u;
    vsync->timebase_ns = (int64_t)vs_base;
    vsync->period_ns = (int64_t)(vs_period + 0.5);
    __atomic_add_fetch(&vsync->seq, 1, __ATOMIC_SEQ_CST);
}

__attribute__((constructor)) static void init(void)
{
    vsync_open();
    const char *v = getenv("NAOMI_KMS_NONBLOCK");
    nonblock = v && *v && *v != '0';
    v = getenv("NAOMI_FRAMESTATS");
    if (v && atoi(v) > 0)
        ring = calloc(RING, sizeof *ring);
}

static int64_t now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void dump(void)
{
    FILE *f = fopen("/tmp/naomi-kms.tmp", "w");
    if (f) {
        pthread_mutex_lock(&lock);
        const unsigned long have = count < RING ? count : RING;
        for (unsigned long i = have; i > 0; --i) {
            const struct rec *r = &ring[(count - i) % RING];
            fprintf(f, "%c %lld %lld %lld %lld\n", r->kind, (long long)r->t0, (long long)r->t1,
                    (long long)r->a, (long long)r->b);
        }
        pthread_mutex_unlock(&lock);
        fclose(f);
        rename("/tmp/naomi-kms.tmp", "/tmp/naomi-kms.txt");
    }
    unlink("/tmp/naomi-kms.req");
}

static void put(char kind, int64_t t0, int64_t t1, int64_t a, int64_t b)
{
    if (!ring)
        return;
    pthread_mutex_lock(&lock);
    ring[count++ % RING] = (struct rec){kind, t0, t1, a, b};
    const unsigned long c = count;
    pthread_mutex_unlock(&lock);
    if (c % 32 == 0 && access("/tmp/naomi-kms.req", F_OK) == 0)
        dump();
}

int drmModeAtomicCommit(int fd, drmModeAtomicReqPtr req, uint32_t flags, void *user_data)
{
    static int (*real)(int, drmModeAtomicReqPtr, uint32_t, void *);
    if (!real)
        real = dlsym(RTLD_NEXT, "drmModeAtomicCommit");
    if (!nonblock && !(flags & DRM_MODE_ATOMIC_TEST_ONLY))
        flags &= ~(uint32_t)DRM_MODE_ATOMIC_NONBLOCK;
    const int64_t t0 = ring ? now() : 0;
    const int ret = real(fd, req, flags, user_data);
    if (ring) {
        const int e = errno;
        put('C', t0, now(), flags, ret ? -e : 0);   // C: начало и конец вызова, пометки, итог
        errno = e;
    }
    return ret;
}

// события экрана: подменяем обработчики Qt своими ради такта программам и записи
static __thread drmEventContext *orig;
static void flip1(int fd, unsigned int seq, unsigned int s, unsigned int us, void *data)
{
    vsync_note(s * 1000000000LL + us * 1000LL);
    put('F', now(), s * 1000000000LL + us * 1000LL, seq, 0);   // F: когда прочли, время ядра, номер обновления
    orig->page_flip_handler(fd, seq, s, us, data);
}
static void flip2(int fd, unsigned int seq, unsigned int s, unsigned int us, unsigned int crtc, void *data)
{
    vsync_note(s * 1000000000LL + us * 1000LL);
    put('F', now(), s * 1000000000LL + us * 1000LL, seq, crtc);
    orig->page_flip_handler2(fd, seq, s, us, crtc, data);
}

int drmHandleEvent(int fd, drmEventContextPtr ctx)
{
    static int (*real)(int, drmEventContextPtr);
    if (!real)
        real = dlsym(RTLD_NEXT, "drmHandleEvent");
    if (!ring && !vsync)
        return real(fd, ctx);
    drmEventContext mine = *ctx;
    orig = ctx;
    if (ctx->page_flip_handler)
        mine.page_flip_handler = flip1;
    if (ctx->version >= 3 && ctx->page_flip_handler2)
        mine.page_flip_handler2 = flip2;
    return real(fd, &mine);
}

// --- 4. время касаний ---
struct libinput_event;
struct libinput_event_touch;
#define NAOMI_LIBINPUT_EVENT_TOUCH_FRAME 504
#define TOUCH_RING 256
static struct { int64_t read_ns, kernel_us; } touches[TOUCH_RING];   // поток интерфейса: и запись, и чтение
static unsigned long touch_put, touch_got;

struct libinput_event_touch *libinput_event_get_touch_event(struct libinput_event *event)
{
    static struct libinput_event_touch *(*real)(struct libinput_event *);
    static int (*type)(struct libinput_event *);
    static uint64_t (*time_usec)(struct libinput_event_touch *);
    if (!real) {
        // libinput загружена вместе с модулем экрана Qt (dlopen) — среди «следующих» библиотек (RTLD_NEXT) её нет
        void *lib = dlopen("libinput.so.10", RTLD_LAZY | RTLD_NOLOAD);
        if (!lib)
            lib = dlopen("libinput.so.10", RTLD_LAZY);
        if (lib) {
            real = dlsym(lib, "libinput_event_get_touch_event");
            type = dlsym(lib, "libinput_event_get_type");
            time_usec = dlsym(lib, "libinput_event_touch_get_time_usec");
        }
        if (!real)
            abort();   // без настоящей функции касаний не будет вовсе: пусть это будет видно сразу, в журнале
    }
    struct libinput_event_touch *touch = real(event);
    if (touch && type && time_usec && type(event) == NAOMI_LIBINPUT_EVENT_TOUCH_FRAME) {
        touches[touch_put % TOUCH_RING].read_ns = now();
        touches[touch_put % TOUCH_RING].kernel_us = (int64_t)time_usec(touch);
        ++touch_put;
    }
    return touch;
}

// Время ядра (мкс, CLOCK_MONOTONIC) сообщения тачскрина, которое Qt прочёл между from_ns и to_ns; 0 — такого нет.
// Сообщения отдаются по порядку, по одному на вызов: Qt делает из каждого одно событие касания.
__attribute__((visibility("default"))) int64_t naomi_touch_frame_time(int64_t from_ns, int64_t to_ns)
{
    if (touch_put - touch_got > TOUCH_RING)
        touch_got = touch_put - TOUCH_RING;
    while (touch_got < touch_put) {
        const int64_t read_ns = touches[touch_got % TOUCH_RING].read_ns;
        if (read_ns > to_ns)
            return 0;              // событие Qt старше всех оставшихся сообщений
        const int64_t kernel_us = touches[touch_got % TOUCH_RING].kernel_us;
        ++touch_got;
        if (read_ns >= from_ns)
            return kernel_us;
    }
    return 0;
}
