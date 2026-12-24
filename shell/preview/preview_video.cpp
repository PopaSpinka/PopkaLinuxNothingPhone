#include "preview_video.h"

#include <gst/gst.h>
#ifdef NAOMI_PREVIEW_IRIS
#include <gst/video/video.h>
#endif
#include <algorithm>

#include <QLoggingCategory>
#include <QUrl>

#include <chrono>
#include <cstring>
#include <future>
#include <thread>

Q_LOGGING_CATEGORY(lcPreviewVideo, "naomi.preview")

namespace {

qint64 nowUs()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// чей это обратный вызов: ролик (поколение) и конвейер (основной или первый кадр)
struct Ctx
{
    PreviewVideo *self;
    int generation;
    bool poster;
    std::shared_ptr<std::atomic_bool> hardware = {};
    gint64 offset = 0;
};

void freeCtx(gpointer data, GClosure *) { delete static_cast<Ctx *>(data); }
void freeCtxNotify(gpointer data) { delete static_cast<Ctx *>(data); }

GstFlowReturn onSample(GstElement *sink, gpointer data, const char *action)
{
    auto *c = static_cast<Ctx *>(data);
    GstSample *sample = nullptr;
    g_signal_emit_by_name(sink, action, &sample);
    if (!sample)
        return GST_FLOW_ERROR;
    c->self->sampleArrived(sample, c->generation, c->poster);   // забирает себе
    return GST_FLOW_OK;
}
GstFlowReturn onNewSample(GstElement *sink, gpointer data) { return onSample(sink, data, "pull-sample"); }
// кадр на паузе (первый, после перемотки) приходит «предкадром»
GstFlowReturn onNewPreroll(GstElement *sink, gpointer data) { return onSample(sink, data, "pull-preroll"); }

GstBusSyncReply onBus(GstBus *, GstMessage *message, gpointer data)
{
    auto *c = static_cast<Ctx *>(data);
    const GstMessageType type = GST_MESSAGE_TYPE(message);
    if (type == GST_MESSAGE_EOS || type == GST_MESSAGE_ERROR)
        c->self->busMessage(message, c->generation);
    // GST_BUS_DROP — сообщение наше, и освободить его должны мы: без этого каждое оставалось жить и держало свой
    // источник — сам конвейер и его элементы. Конвейер после закрытия ролика не уничтожался: на каждый ролик
    // «Просмотра» в оболочке оставались пара сокетов шины, буферы декодера (dma-buf) и ~7 МБ (прогон стола
    // 19 ноября 2026: за 18 роликов сокетов 17 → 61, dma-buf 20 → 46, память 224 → 350 МБ)
    gst_message_unref(message);
    return GST_BUS_DROP;
}

#ifdef NAOMI_PREVIEW_IRIS
// Повторный STREAMON после FLUSH у Iris Gen1 может вернуть EBUSY. При перемотке
// открываем новый конвейер и сдвигаем демультиплексор до подачи данных в Iris.
// Пока не пришёл первый буфер, Matroska ещё может сбросить позицию в ноль.
struct InitialSeek {
    gint64 offset;
    gulong probe = 0;
};

GstPadProbeReturn beforeFirstBuffer(GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
    auto *seek = static_cast<InitialSeek *>(data);
    if (seek->probe)
        return GST_PAD_PROBE_OK;
    seek->probe = GST_PAD_PROBE_INFO_ID(info);
    // FLUSH нельзя запускать в потоке, который он должен остановить.
    gst_object_call_async(GST_OBJECT(pad), [](GstObject *object, gpointer arg) {
        auto *pad = GST_PAD(object);
        std::unique_ptr<InitialSeek> job(static_cast<InitialSeek *>(arg));
        if (auto *demux = gst_pad_get_parent_element(pad)) {
            if (!gst_element_seek_simple(demux, GST_FORMAT_TIME,
                                         GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE), job->offset))
                GST_ELEMENT_ERROR(demux, STREAM, FAILED, ("Невозможно перейти к позиции"), (nullptr));
            gst_object_unref(demux);
        }
        gst_pad_remove_probe(pad, job->probe);
    }, new InitialSeek(*seek));
    return GST_PAD_PROBE_OK;
}

void demuxPad(GstElement *, GstPad *pad, gpointer data)
{
    auto *offset = static_cast<gint64 *>(data);
    if (*offset > 0) {
        gst_pad_add_probe(pad, GstPadProbeType(GST_PAD_PROBE_TYPE_BLOCK | GST_PAD_PROBE_TYPE_BUFFER),
                          beforeFirstBuffer, new InitialSeek{*offset},
                          [](gpointer arg) { delete static_cast<InitialSeek *>(arg); });
        *offset = 0;
    }
}
#endif

// какой декодер выбрал конвейер — в журнал (проверкам: аппаратный ли)
void onElementAdded(GstBin *, GstBin *, GstElement *element, gpointer data)
{
    auto *c = static_cast<Ctx *>(data);
    GstElementFactory *f = gst_element_get_factory(element);
    const char *klass = f ? gst_element_factory_get_metadata(f, GST_ELEMENT_METADATA_KLASS) : nullptr;
#ifdef NAOMI_PREVIEW_IRIS
    if (c->offset && klass && strstr(klass, "Demuxer")) {
        g_signal_connect_data(element, "pad-added", G_CALLBACK(demuxPad), new gint64(c->offset),
                              [](gpointer arg, GClosure *) { delete static_cast<gint64 *>(arg); }, GConnectFlags(0));
        c->offset = 0;
    }
#endif
    if (klass && strstr(klass, "Decoder/Video") && c->hardware)
        c->hardware->store(g_str_has_prefix(GST_OBJECT_NAME(f), "v4l2"));
    if (klass && strstr(klass, "Decoder/Video"))
        qCInfo(lcPreviewVideo, "видео: декодер %s%s", GST_OBJECT_NAME(f), c->poster ? " (первый кадр)" : "");
}

#ifdef NAOMI_PREVIEW_IRIS
// Принимаем выравнивание Iris, чтобы V4L2 не перепаковывал каждую строку перед appsink.
gboolean allocation(GstElement *, GstQuery *query, gpointer)
{
    gst_query_add_allocation_meta(query, GST_VIDEO_META_API_TYPE, nullptr);
    return TRUE;
}
using VideoMetaMirror = GstVideoMeta;
#else
// первый кадр — без декодеров Android: их запуск и есть та секунда (GstAutoplugSelectResult: 0 — пробовать, 2 — мимо)
int skipAndroid(GstElement *, GstPad *, GstCaps *, GstElementFactory *factory, gpointer)
{
    return g_str_has_prefix(GST_OBJECT_NAME(factory), "amc") ? 2 : 0;
}

void posterPad(GstElement *, GstPad *pad, gpointer conv)
{
    GstPad *sink = gst_element_get_static_pad(GST_ELEMENT(conv), "sink");
    if (!gst_pad_is_linked(sink))
        gst_pad_link(pad, sink);
    gst_object_unref(sink);
}

// GstVideoMeta (gst/video/gstvideometa.h, заголовков gst-plugins-base в среде сборки нет): раскладка та же с 1.0 —
// откуда плоскости и шаг строк, если декодер положил кадр не плотно
struct VideoMetaMirror
{
    GstMeta meta;
    GstBuffer *buffer;
    int flags;
    int format;
    guint id;
    guint width, height, n_planes;
    gsize offset[4];
    gint stride[4];
};

#endif

// YUV → RGB по colorimetry кадра (GstVideoColorimetry: «bt709», «bt601», «jpeg» или «2:3:5:1» —
// диапазон:матрица:передача:основные): матрица и диапазон; нет — BT.709 для HD, BT.601 для SD, ограниченный
QMatrix4x4 yuvMatrix(const char *colorimetry, int height)
{
    const QString c = QString::fromLatin1(colorimetry ? colorimetry : "");
    bool full = false;
    double kr = height >= 720 ? 0.2126 : 0.299, kb = height >= 720 ? 0.0722 : 0.114;
    auto bt601 = [&] { kr = 0.299; kb = 0.114; };
    auto bt709 = [&] { kr = 0.2126; kb = 0.0722; };
    auto bt2020 = [&] { kr = 0.2627; kb = 0.0593; };
    if (c == QLatin1String("bt601") || c == QLatin1String("smpte240m"))
        bt601();
    else if (c == QLatin1String("bt709"))
        bt709();
    else if (c.startsWith(QLatin1String("bt2020")) || c.startsWith(QLatin1String("bt2100")))
        bt2020();
    else if (c == QLatin1String("jpeg")) {
        bt601();
        full = true;
    } else if (const QStringList p = c.split(':'); p.size() == 4) {
        full = p[0] == QLatin1String("1");
        const int m = p[1].toInt();   // 3 — BT.709, 4 — BT.601, 6 — BT.2020
        if (m == 3) bt709();
        else if (m == 4) bt601();
        else if (m == 6) bt2020();
    }
    const double kg = 1 - kr - kb;
    const double ys = full ? 1 : 255.0 / 219, yo = full ? 0 : 16.0 / 255, cs = full ? 1 : 255.0 / 224;
    const double rv = cs * 2 * (1 - kr), bu = cs * 2 * (1 - kb);
    const double gu = cs * 2 * (1 - kb) * kb / kg, gv = cs * 2 * (1 - kr) * kr / kg;
    // строка — канал: R = ys·(Y − yo) + rv·(V − ½) и т. д.; столбец 4 — сдвиги
    return QMatrix4x4(float(ys), 0, float(rv), float(-ys * yo - rv * 0.5),
                      float(ys), float(-gu), float(-gv), float(-ys * yo + (gu + gv) * 0.5),
                      float(ys), float(bu), 0, float(-ys * yo - bu * 0.5),
                      0, 0, 0, 1);
}

} // namespace

VideoFrame::~VideoFrame()
{
    if (mapping) {
        gst_buffer_unmap(gst_sample_get_buffer(sample), static_cast<GstMapInfo *>(mapping));
        delete static_cast<GstMapInfo *>(mapping);
    }
    if (sample)
        gst_sample_unref(sample);
}

// GStreamer — в своём потоке, с запуска оболочки: первый gst_init читает реестр модулей ~70 мс, и в потоке интерфейса
// это было замирание стола на первом ролике «Просмотра» (89 мс, прогон стола 19 ноября 2026: 73 % выборок стека —
// gst_update_registry; docs/DESKTOP.md, «Прогон стола»)
static std::shared_future<bool> gstReady()
{
    static const std::shared_future<bool> ready = std::async(std::launch::async, [] {
        GError *error = nullptr;
        const bool ok = gst_init_check(nullptr, nullptr, &error);
        if (!ok) {
            qCWarning(lcPreviewVideo, "GStreamer не запустился: %s", error ? error->message : "");
            g_clear_error(&error);
            return false;
        }
        // и модули, что берёт «Просмотр», — тоже здесь: первый ролик грузил их (dlopen) в потоках GStreamer, держа
        // блокировку загрузчика, а поток интерфейса в это время стоял в dlsym (libhybris ищет функции GL при первом
        // вызове): кадр стола 65 мс (выборки стека: glDeleteRenderbuffers → dlsym → pthread_mutex_lock)
        for (const char *name : {"playbin", "uridecodebin", "decodebin", "appsink", "videoconvert", "typefind",
                                 "qtdemux", "matroskademux", "h264parse", "h265parse", "vp9parse", "queue",
                                 "multiqueue", "pulsesink", "autoaudiosink", "audioconvert", "audioresample", "volume",
                                 "avdec_h264", "openh264dec", "libde265dec", "vp9dec", "vp8dec", "opusdec",
                                 "vorbisdec", "avdec_aac", "faad"})
            if (GstElementFactory *f = gst_element_factory_find(name)) {
                if (GstPluginFeature *loaded = gst_plugin_feature_load(GST_PLUGIN_FEATURE(f)))
                    gst_object_unref(loaded);
                gst_object_unref(f);
            }
#ifdef NAOMI_PREVIEW_IRIS
        // У postmarketOS V4L2 понижен до SECONDARY. Только внутри оболочки,
        // только декодеры Iris. Явное отключение через NONE сохраняем.
        for (const char *name : {"v4l2h264dec", "v4l2h265dec", "v4l2vp9dec"}) {
            if (auto *factory = gst_element_factory_find(name)) {
                auto *feature = GST_PLUGIN_FEATURE(factory);
                if (gst_plugin_feature_get_rank(feature) != GST_RANK_NONE)
                    gst_plugin_feature_set_rank(feature, GST_RANK_PRIMARY + 2);
                gst_object_unref(factory);
            }
        }
#else
        GList *decoders = gst_element_factory_list_get_elements(
            GST_ELEMENT_FACTORY_TYPE_DECODER | GST_ELEMENT_FACTORY_TYPE_MEDIA_VIDEO, GST_RANK_NONE);
        for (GList *l = decoders; l; l = l->next)
            if (g_str_has_prefix(GST_OBJECT_NAME(l->data), "amc")) {   // аппаратные (libhybris) — один модуль на все
                if (GstPluginFeature *loaded = gst_plugin_feature_load(GST_PLUGIN_FEATURE(l->data)))
                    gst_object_unref(loaded);
                break;
            }
        gst_plugin_feature_list_free(decoders);
#endif
        return true;
    }).share();
    return ready;
}

PreviewVideo::PreviewVideo(QObject *parent)
    : QObject(parent)
{
    gstReady();   // начать сейчас, к первому ролику готово
    m_tick.setInterval(250);
    connect(&m_tick, &QTimer::timeout, this, &PreviewVideo::updatePosition);
}

PreviewVideo::~PreviewVideo()
{
    m_retiring.clear();  // дождаться последних вызовов из старых конвейеров
    // выход оболочки: конвейеры — сразу и здесь же, их потоки не должны пережить этот объект
    ++m_generation;
    for (GstElement *p : {m_play, m_poster})
        if (p) {
            gst_element_set_state(p, GST_STATE_NULL);
            gst_object_unref(p);
        }
    if (m_pending)
        gst_sample_unref(m_pending);
}

void PreviewVideo::teardown(GstElement *pipeline)
{
    if (!pipeline)
        return;
    m_retiring.erase(std::remove_if(m_retiring.begin(), m_retiring.end(), [](auto &job) {
        return job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }), m_retiring.end());
    m_retiring.push_back(std::async(std::launch::async, [pipeline] {
        gst_element_set_state(pipeline, GST_STATE_NULL);
        gst_object_unref(pipeline);
    }));
}

void PreviewVideo::open(const QString &path)
{
    start(path, false);
}

void PreviewVideo::start(const QString &path, bool software, double resume, bool playing)
{
    if (m_play && path == m_path) {
        // При повторе отпускаем последний кадр и ссылки обеих текстур на пул Iris.
        // При перемотке оставляем кадр, если хватает памяти для двух пулов.
        if ((m_ended || m_frameSize.width() >= 3840) && m_hardware->load()) {
            m_retiringFrame = m_frame;
            m_frame.reset();
            emit frameChanged();
        }
        teardown(m_play);
        m_play = nullptr;
        m_tick.stop();
    } else {
        close();
        m_duration = 0;
    }
    m_path = path;
    m_software = software;
    m_resume = resume;
    m_hardware = std::make_shared<std::atomic_bool>(false);
    const bool ready = gstReady().get();
    ++m_generation;
    m_error.clear();
    m_ended = false;
    m_started = false;
    m_position = resume;
    m_openedUs = nowUs();
    m_seekUs = 0;
    const QByteArray uri = QUrl::fromLocalFile(path).toEncoded();

    GstElement *play = ready ? gst_element_factory_make("playbin", nullptr) : nullptr;
    GstElement *sink = ready ? gst_element_factory_make("appsink", nullptr) : nullptr;
    if (!play || !sink) {
        if (play)
            gst_object_unref(play);
        if (sink)
            gst_object_unref(sink);
        m_error = QStringLiteral("нет GStreamer playbin");
        emit stateChanged();
        return;
    }
    GstCaps *nv12 = gst_caps_from_string("video/x-raw,format=NV12");
    // кадры — NV12, как у декодера (цвет — шейдер); не копятся: не успели — старый выброшен
    g_object_set(sink, "caps", nv12, "max-buffers", 2, "drop", TRUE, "sync", TRUE, "emit-signals", TRUE, nullptr);
    g_signal_connect_data(sink, "new-sample", G_CALLBACK(onNewSample), new Ctx{this, m_generation, false}, freeCtx,
                          GConnectFlags(0));
    g_signal_connect_data(sink, "new-preroll", G_CALLBACK(onNewPreroll), new Ctx{this, m_generation, false}, freeCtx,
                          GConnectFlags(0));
#ifdef NAOMI_PREVIEW_IRIS
    g_signal_connect(sink, "propose-allocation", G_CALLBACK(allocation), nullptr);
#endif
    g_signal_connect_data(play, "deep-element-added", G_CALLBACK(onElementAdded), new Ctx{this, m_generation, false, m_hardware,
                                software ? 0 : gint64(resume * GST_SECOND)},
                          freeCtx, GConnectFlags(0));
    // GstPlayFlags: видео, звук, громкость — без субтитров, деинтерлейса и цветокоррекции
    constexpr unsigned forceSoftware = 0x1000;  // GST_PLAY_FLAG_FORCE_SW_DECODERS (playbin)
    g_object_set(play, "uri", uri.constData(), "video-sink", sink, "flags",
                 0x1 | 0x2 | 0x10 | (software ? forceSoftware : 0), nullptr);
    GstBus *bus = gst_element_get_bus(play);
    gst_bus_set_sync_handler(bus, onBus, new Ctx{this, m_generation, false}, freeCtxNotify);
    gst_object_unref(bus);
    m_play = play;

#ifndef NAOMI_PREVIEW_IRIS
    // Первый кадр — программным декодером (uridecodebin без amc…): кадр на паузе, предкадром
    GstElement *poster = gst_pipeline_new(nullptr);
    GstElement *dec = gst_element_factory_make("uridecodebin", nullptr);
    GstElement *conv = gst_element_factory_make("videoconvert", nullptr);
    GstElement *psink = gst_element_factory_make("appsink", nullptr);
    if (poster && dec && conv && psink) {
        GstCaps *raw = gst_caps_from_string("video/x-raw");
        g_object_set(dec, "uri", uri.constData(), "caps", raw, "expose-all-streams", FALSE, nullptr);
        gst_caps_unref(raw);
        g_object_set(psink, "caps", nv12, "max-buffers", 1, "sync", FALSE, "emit-signals", TRUE, nullptr);
        g_signal_connect(dec, "autoplug-select", G_CALLBACK(skipAndroid), nullptr);
        g_signal_connect(dec, "pad-added", G_CALLBACK(posterPad), conv);
        g_signal_connect_data(psink, "new-preroll", G_CALLBACK(onNewPreroll), new Ctx{this, m_generation, true},
                              freeCtx, GConnectFlags(0));
        g_signal_connect_data(dec, "deep-element-added", G_CALLBACK(onElementAdded),
                              new Ctx{this, m_generation, true}, freeCtx, GConnectFlags(0));
        gst_bin_add_many(GST_BIN(poster), dec, conv, psink, nullptr);
        gst_element_link(conv, psink);
        m_poster = poster;
        gst_element_set_state(poster, GST_STATE_PAUSED);
    } else {
        for (GstElement *e : {poster, dec, conv, psink})
            if (e)
                gst_object_unref(e);
    }
#endif
    gst_caps_unref(nv12);

    m_playing = playing;
    activate(m_generation);
}

void PreviewVideo::activate(int generation)
{
    if (generation != m_generation || !m_play)
        return;
#ifdef NAOMI_PREVIEW_IRIS
    // Не резервируем второй пул, пока драйвер ещё закрывает предыдущий.
    // Ожидание ограничено и не блокирует интерфейс.
    if (!m_software && nowUs() - m_openedUs < 500000 &&
        (!m_retiringFrame.expired() || std::any_of(m_retiring.begin(), m_retiring.end(), [](auto &job) {
            return job.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
        }))) {
        QTimer::singleShot(10, this, [this, generation] { activate(generation); });
        return;
    }
#endif
    const auto state = gst_element_set_state(m_play, m_playing ? GST_STATE_PLAYING : GST_STATE_PAUSED);
    if (state == GST_STATE_CHANGE_FAILURE) {
        onError(m_generation, QStringLiteral("Не удалось запустить видео"));
        return;
    }
    m_tick.start();
    qCInfo(lcPreviewVideo, "видео: открываю %s", qPrintable(m_path));
    emit stateChanged();
    emit positionChanged();
}

void PreviewVideo::close()
{
    if (!m_play && !m_poster && !m_frame)
        return;
    ++m_generation;
    teardown(m_play);
    m_play = nullptr;
    stopPoster();
    m_tick.stop();
    m_frame.reset();
    m_playing = m_ended = m_started = false;
    m_frameSize = QSize();
    emit frameSizeChanged();
    emit stateChanged();
}

void PreviewVideo::stopPoster()
{
    teardown(m_poster);
    m_poster = nullptr;
}

void PreviewVideo::toggle()
{
    if (!m_play)
        return;
    if (m_ended) {   // доиграл — с начала
        m_ended = false;
        m_playing = true;
        gst_element_seek_simple(m_play, GST_FORMAT_TIME, GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE), 0);
        watchSeek(0);
    } else {
        m_playing = !m_playing;
    }
    gst_element_set_state(m_play, m_playing ? GST_STATE_PLAYING : GST_STATE_PAUSED);
    emit stateChanged();
}

void PreviewVideo::pause()
{
    if (m_play && m_playing)
        toggle();
}

void PreviewVideo::seek(double fraction)
{
    gint64 duration = 0;
    if (!m_play || !gst_element_query_duration(m_play, GST_FORMAT_TIME, &duration) || duration <= 0)
        return;
    const double target = qBound(0.0, fraction, 1.0) * double(duration) / GST_SECOND;
    // Перемотка на месте и для Iris: с правкой ядра 0032 остановка и запуск очередей прошивку не роняют
    // (docs/KERNEL.md, «Перемотка в раскодировщике»). Раньше для Iris открывался новый конвейер.
    gst_element_seek_simple(m_play, GST_FORMAT_TIME, GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE),
                            gint64(target * GST_SECOND));
    watchSeek(target);
    if (m_ended) {
        m_ended = false;
        emit stateChanged();
    }
    updatePosition();
}

// Страховка перемотки на Iris: за три секунды не пришло ни одного нового кадра — повтор программно с того же места.
// Зовётся сразу после перемотки: кадр, ждавший показа, — ещё старый, его не считаем.
void PreviewVideo::watchSeek(double target)
{
    if (m_software || !m_hardware->load())
        return;
    {
        QMutexLocker lock(&m_mutex);
        if (m_pending)
            gst_sample_unref(m_pending);
        m_pending = nullptr;
    }
    m_seekUs = nowUs();
    m_seekTarget = target;
}

void PreviewVideo::updatePosition()
{
    gint64 pos = 0, dur = 0;
    if (!m_play)
        return;
    if (!m_started && !m_software && (m_hardware->load() || m_resume > 0) && nowUs() - m_openedUs > 3000000) {
        onError(m_generation, QStringLiteral("Iris не вернул первый кадр"));
        return;
    }
    if (m_seekUs && nowUs() - m_seekUs > 3000000) {
        onError(m_generation, QStringLiteral("Iris не вернул кадр после перемотки"));
        return;
    }
    // раз в секунду, пока играет, — строка в журнал: кадров прислал декодер и дошло до стола
    if (const qint64 now = nowUs(); now - m_statFrom >= 1000000) {
        int arrived;
        {
            QMutexLocker lock(&m_mutex);
            arrived = m_statArrived;
            m_statArrived = 0;
        }
        if (m_playing && m_started)
            qCInfo(lcPreviewVideo, "видео: кадров %d (декодер прислал %d)", m_statShown, arrived);
        m_statShown = 0;
        m_statFrom = now;
    }
    const double p = gst_element_query_position(m_play, GST_FORMAT_TIME, &pos) ? pos / 1e9 : m_position;
    const double d = gst_element_query_duration(m_play, GST_FORMAT_TIME, &dur) ? dur / 1e9 : m_duration;
    if (p != m_position || d != m_duration) {
        m_position = p;
        m_duration = d;
        emit positionChanged();
    }
}

void PreviewVideo::sampleArrived(GstSample *sample, int generation, bool poster)
{
    QMutexLocker lock(&m_mutex);
    ++m_statArrived;
    if (m_pending)
        gst_sample_unref(m_pending);
    m_pending = sample;
    m_pendingGeneration = generation;
    m_pendingPoster = poster;
    if (!m_queued) {
        m_queued = true;
        QMetaObject::invokeMethod(this, &PreviewVideo::deliver, Qt::QueuedConnection);
    }
}

void PreviewVideo::busMessage(GstMessage *message, int generation)
{
    if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_EOS) {
        QMetaObject::invokeMethod(this, [this, generation] { onEnded(generation); }, Qt::QueuedConnection);
        return;
    }
    GError *error = nullptr;
    gst_message_parse_error(message, &error, nullptr);
    const QString text = QString::fromUtf8(error ? error->message : "ошибка");
    qCWarning(lcPreviewVideo, "видео: %s", qPrintable(text));
    g_clear_error(&error);
    QMetaObject::invokeMethod(this, [this, generation, text] { onError(generation, text); }, Qt::QueuedConnection);
}

void PreviewVideo::onEnded(int generation)
{
    if (generation != m_generation || !m_play)
        return;
    // доиграл: стоит на последнем кадре (на паузе — перемотка покажет кадр, а не пойдёт дальше сама)
    m_ended = true;
    m_playing = false;
    gst_element_set_state(m_play, GST_STATE_PAUSED);
    updatePosition();
    if (m_duration > 0 && m_position < m_duration) {
        m_position = m_duration;
        emit positionChanged();
    }
    emit stateChanged();
}

void PreviewVideo::onError(int generation, const QString &text)
{
    if (generation != m_generation)
        return;
    if (m_play && !m_software && (m_hardware->load() || m_resume > 0)) {
        qCWarning(lcPreviewVideo, "Iris: %s, повтор программно", qPrintable(text));
        start(m_path, true, m_resume > 0 ? m_resume : m_seekUs ? m_seekTarget : m_position, m_playing);
        return;
    }
    close();
    m_error = text;
    emit stateChanged();
}

void PreviewVideo::deliver()
{
    GstSample *sample;
    int generation;
    bool poster;
    {
        QMutexLocker lock(&m_mutex);
        sample = m_pending;
        m_pending = nullptr;
        generation = m_pendingGeneration;
        poster = m_pendingPoster;
        m_queued = false;
    }
    if (!sample)
        return;
    if (generation != m_generation || (poster && m_started)) {
        gst_sample_unref(sample);
        return;
    }
    auto frame = std::make_shared<VideoFrame>();
    frame->sample = sample;
    const GstStructure *st = gst_caps_get_structure(gst_sample_get_caps(sample), 0);
    int w = 0, h = 0;
    gst_structure_get_int(st, "width", &w);
    gst_structure_get_int(st, "height", &h);
    GstBuffer *buffer = gst_sample_get_buffer(sample);
    auto *map = new GstMapInfo;
    if (w <= 0 || h <= 0 || !buffer || !gst_buffer_map(buffer, map, GST_MAP_READ)) {
        delete map;
        return;
    }
    frame->mapping = map;
    // плоскости: по GstVideoMeta, если есть, иначе плотно — как раскладывает GStreamer по умолчанию
    gsize offY = 0, offUV = 0;
    int strideY = (w + 3) & ~3, strideUV = strideY;
    offUV = gsize(strideY) * ((h + 1) & ~1);
    static const GType metaApi = g_type_from_name("GstVideoMetaAPI");
    if (metaApi)
        if (auto *meta = reinterpret_cast<VideoMetaMirror *>(gst_buffer_get_meta(buffer, metaApi));
            meta && meta->n_planes >= 2) {
            offY = meta->offset[0];
            offUV = meta->offset[1];
            strideY = meta->stride[0];
            strideUV = meta->stride[1];
        }
    const int ch = (h + 1) / 2;
    if (offY + gsize(strideY) * h > map->size || offUV + gsize(strideUV) * ch > map->size) {
        qCWarning(lcPreviewVideo, "видео: кадр %dx%d не той раскладки (%zu байт)", w, h, map->size);
        return;
    }
    frame->y = map->data + offY;
    frame->uv = map->data + offUV;
    frame->width = w;
    frame->height = h;
    frame->strideY = strideY;
    frame->strideUV = strideUV;
    frame->serial = ++m_serial;
    m_seekUs = 0;   // кадр после перемотки пришёл
    m_frame = frame;
    ++m_statShown;
    const qint64 ms = (nowUs() - m_openedUs) / 1000;
    if (poster)
        qCInfo(lcPreviewVideo, "видео: первый кадр %dx%d через %lld мс", w, h, ms);
    if (!poster && !m_started) {
        m_started = true;
        if (m_resume > 0 && m_software) {
            gst_element_seek_simple(m_play, GST_FORMAT_TIME, GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE),
                                    gint64(m_resume * GST_SECOND));
        }
        m_resume = 0;
        stopPoster();
        qCInfo(lcPreviewVideo, "видео: %dx%d, играет (через %lld мс)", w, h, ms);
    }
    const QMatrix4x4 matrix = yuvMatrix(gst_structure_get_string(st, "colorimetry"), h);
    if (QSize(w, h) != m_frameSize || matrix != m_matrix) {
        m_frameSize = QSize(w, h);
        m_matrix = matrix;
        emit frameSizeChanged();
    }
    emit frameChanged();
}
