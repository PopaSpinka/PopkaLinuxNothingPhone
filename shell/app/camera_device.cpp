#include "camera_device.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImageWriter>
#include <QSGSimpleTextureNode>
#include <QSaveFile>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTransform>
#include <QtEndian>

#include <map>
#include <sys/mman.h>
#include <vector>

// у libcamera свои emit() и slots() — слова-макросы Qt им мешают; в этом файле сигналы шлём через Q_EMIT
#undef emit
#undef slots
#undef signals
#include <libcamera/libcamera.h>

using namespace libcamera;

namespace {
const qint64 kStillPixels = 16'500'000;  // кадр не крупнее этого: 50 Мп программная обработка тянет только 10 раз в секунду
const int kViewSide = 1000;              // видоискатель: короткая сторона картинки на экране — не меньше этого

QString shotDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/Camera";
}

// Формат кадра libcamera → формат QImage (байты в памяти те же, копировать с переводом не надо)
QImage::Format imageFormat(const PixelFormat &f)
{
    if (f == formats::XRGB8888 || f == formats::ARGB8888) return QImage::Format_RGB32;
    if (f == formats::XBGR8888 || f == formats::ABGR8888) return QImage::Format_RGBX8888;
    if (f == formats::RGB888) return QImage::Format_BGR888;
    if (f == formats::BGR888) return QImage::Format_RGB888;
    return QImage::Format_Invalid;
}

// EXIF для JPEG: производитель, модель, дата съёмки. Qt его не пишет, а «Галерее» и другим программам дата нужна.
// Это отрезок APP1 с маленьким TIFF внутри (порядок байтов Intel): каталог IFD0 и каталог Exif.
QByteArray exifSegment(const QDateTime &when)
{
    const QByteArray make = "Nothing", model = "Phone (1)", soft = "PopkaLinuxNothingPhone";
    const QByteArray date = when.toString(QStringLiteral("yyyy:MM:dd HH:mm:ss")).toLatin1();
    struct Tag { quint16 id; quint16 type; QByteArray text; quint32 value; };   // type 2 — текст, 3 — short, 4 — long
    auto build = [](const QVector<Tag> &tags, quint32 base, QByteArray *extra) {
        QByteArray dir;
        auto u16 = [&dir](quint16 v) { v = qToLittleEndian(v); dir.append(reinterpret_cast<const char *>(&v), 2); };
        auto u32 = [&dir](quint32 v) { v = qToLittleEndian(v); dir.append(reinterpret_cast<const char *>(&v), 4); };
        const quint32 dataAt = base + 2 + quint32(tags.size()) * 12 + 4;
        u16(quint16(tags.size()));
        for (const Tag &t : tags) {
            u16(t.id);
            u16(t.type);
            if (t.type == 2) {
                QByteArray s = t.text + '\0';
                u32(quint32(s.size()));
                if (s.size() <= 4) {
                    dir.append(s.leftJustified(4, '\0'));
                } else {
                    u32(dataAt + quint32(extra->size()));
                    if (s.size() % 2) s.append('\0');
                    extra->append(s);
                }
            } else {
                u32(1);
                if (t.type == 3) { u16(quint16(t.value)); u16(0); }
                else u32(t.value);
            }
        }
        u32(0);   // следующего каталога нет
        return dir;
    };
    // сначала считаем размер IFD0 (5 записей), чтобы знать, где встанет каталог Exif
    QByteArray extra0, extra1;
    QVector<Tag> ifd0 = { { 0x010F, 2, make, 0 }, { 0x0110, 2, model, 0 }, { 0x0112, 3, {}, 1 },
                          { 0x0131, 2, soft, 0 }, { 0x0132, 2, date, 0 }, { 0x8769, 4, {}, 0 } };
    QByteArray dir0 = build(ifd0, 8, &extra0);
    const quint32 exifAt = 8 + quint32(dir0.size()) + quint32(extra0.size());
    ifd0.last().value = exifAt;
    extra0.clear();
    dir0 = build(ifd0, 8, &extra0);
    const QByteArray dir1 = build({ { 0x9003, 2, date, 0 }, { 0x9004, 2, date, 0 } }, exifAt, &extra1);

    QByteArray tiff("II\x2A\x00\x08\x00\x00\x00", 8);
    tiff += dir0 + extra0 + dir1 + extra1;
    QByteArray seg("\xFF\xE1", 2);
    const quint16 len = qToBigEndian(quint16(2 + 6 + tiff.size()));
    seg.append(reinterpret_cast<const char *>(&len), 2);
    seg.append("Exif\0\0", 6);
    seg += tiff;
    return seg;
}
}

struct CameraDevice::Private {
    CameraDevice *q = nullptr;
    std::unique_ptr<CameraManager> manager;
    std::vector<std::shared_ptr<Camera>> cameras;
    std::shared_ptr<Camera> camera;
    std::unique_ptr<CameraConfiguration> config;
    std::unique_ptr<FrameBufferAllocator> allocator;
    std::vector<std::unique_ptr<Request>> requests;
    struct Map { void *ptr; size_t len; };
    std::map<const FrameBuffer *, Map> maps;
    QImage::Format format = QImage::Format_Invalid;
    QSize size;
    int stride = 0;
    int rotation = 0;
    std::atomic<bool> running { false };
    int thin = 1;                    // видоискателю — каждая thin-я точка кадра по ширине и высоте
    std::atomic<bool> wantShot { false };
    std::atomic<bool> first { false };

    QMutex mutex;                    // кадр видоискателя
    QImage frame;
    quint64 serial = 0;

    bool init();
    bool open(int index);
    void close(bool release);
    void done(Request *req);
    void save(QImage img);
    Size pick(const StreamConfiguration &sc, const PixelFormat &pf) const;
};

bool CameraDevice::Private::init()
{
    if (manager)
        return true;
    manager = std::make_unique<CameraManager>();
    if (manager->start() < 0) {
        manager.reset();
        return false;
    }
    cameras = manager->cameras();
    // задние — первыми: с них и начинаем. Из задних первой идёт основная: у неё точки датчика крупнее
    // (IMX766 — 1,0 мкм, сверхширокая S5KJN1 — 0,8 мкм; размер точки libcamera знает из своей таблицы датчиков)
    std::stable_sort(cameras.begin(), cameras.end(), [](const auto &a, const auto &b) {
        auto rank = [](const std::shared_ptr<Camera> &c) {
            const auto &p = c->properties();
            if (p.get(properties::Location).value_or(properties::LocationExternal) != properties::LocationBack)
                return 0u;
            return 1u + p.get(properties::UnitCellSize).value_or(Size()).width;
        };
        return rank(a) > rank(b);
    });
    for (const auto &c : cameras)
        qInfo("naomi: камера: %s", c->id().c_str());
    return true;
}

// Размер кадра. Обработка libcamera (softISP) кадр не уменьшает, а только обрезает, поэтому берём кадр целиком —
// таким, каким его отдаёт один из режимов датчика: полный или «сложенный» вдвое, вчетверо (у задней камеры
// 8160 × 6144 и 4080 × 3072). Обработка съедает 8 точек ширины. Берём самый большой не крупнее kStillPixels.
Size CameraDevice::Private::pick(const StreamConfiguration &sc, const PixelFormat &pf) const
{
    const Size max = sc.formats().range(pf).max;
    if (max.isNull())
        return sc.size;
    for (unsigned k : { 1u, 2u, 4u, 8u }) {
        const Size s((max.width + 8) / k - 8, max.height / k);
        if (qint64(s.width) * s.height <= kStillPixels)
            return s;
    }
    return sc.size;
}

bool CameraDevice::Private::open(int index)
{
    if (index < 0 || index >= int(cameras.size()))
        return false;
    if (camera != cameras[index]) {
        close(true);
        if (cameras[index]->acquire() < 0) {
            qWarning("naomi: камера занята другой программой");
            return false;
        }
        camera = cameras[index];
        camera->requestCompleted.connect(this, &Private::done);
    } else {
        close(false);
    }
    config = camera->generateConfiguration({ StreamRole::Viewfinder });
    if (!config || config->empty()) {
        qWarning("naomi: камера не дала настроек");
        return false;
    }
    StreamConfiguration &sc = config->at(0);
    PixelFormat pf = sc.pixelFormat;
    for (const PixelFormat &want : { formats::XRGB8888, formats::ARGB8888, formats::XBGR8888, formats::ABGR8888,
                                     formats::BGR888, formats::RGB888 }) {
        const auto all = sc.formats().pixelformats();
        if (std::find(all.begin(), all.end(), want) != all.end()) { pf = want; break; }
    }
    sc.pixelFormat = pf;
    sc.size = pick(sc, pf);
    sc.bufferCount = 4;
    if (config->validate() == CameraConfiguration::Invalid || camera->configure(config.get()) < 0) {
        qWarning("naomi: камера не приняла настройки");
        return false;
    }
    format = imageFormat(sc.pixelFormat);
    if (format == QImage::Format_Invalid) {
        qWarning("naomi: камера: формат %s не понимаем", sc.pixelFormat.toString().c_str());
        return false;
    }
    size = QSize(int(sc.size.width), int(sc.size.height));
    stride = int(sc.stride);
    thin = std::max(1, std::min(size.width(), size.height()) / kViewSide);
    // libcamera говорит, на сколько датчик повёрнут против часовой стрелки; нам нужен обратный поворот кадра —
    // по часовой. Проверено владельцем 2 декабря 2026: с углом «как есть» обе камеры были вверх ногами.
    rotation = (360 - camera->properties().get(properties::Rotation).value_or(0) % 360) % 360;

    Stream *stream = sc.stream();
    allocator = std::make_unique<FrameBufferAllocator>(camera);
    if (allocator->allocate(stream) < 0) {
        qWarning("naomi: камера: нет памяти под кадры");
        return false;
    }
    for (const std::unique_ptr<FrameBuffer> &buf : allocator->buffers(stream)) {
        const FrameBuffer::Plane &p = buf->planes()[0];
        const size_t len = p.offset + p.length;
        void *ptr = mmap(nullptr, len, PROT_READ, MAP_SHARED, p.fd.get(), 0);
        if (ptr == MAP_FAILED) {
            qWarning("naomi: камера: кадр не читается (mmap)");
            return false;
        }
        maps[buf.get()] = { ptr, len };
        std::unique_ptr<Request> req = camera->createRequest();
        if (!req || req->addBuffer(stream, buf.get()) < 0)
            return false;
        requests.push_back(std::move(req));
    }
    first = true;
    if (camera->start() < 0) {
        qWarning("naomi: камера не запустилась");
        return false;
    }
    running = true;
    for (auto &req : requests)
        camera->queueRequest(req.get());
    qInfo("naomi: камера: кадр %dx%d %s, видоискателю — каждая %d-я точка, поворот %d", size.width(), size.height(),
          sc.pixelFormat.toString().c_str(), thin, rotation);
    return true;
}

void CameraDevice::Private::close(bool release)
{
    if (camera && running.exchange(false))   // сначала флаг: обработчик кадра перестаёт возвращать буферы камере
        camera->stop();              // ждёт, пока доработают обработчики кадров
    requests.clear();
    if (allocator && config && !config->empty() && config->at(0).stream())
        allocator->free(config->at(0).stream());
    allocator.reset();
    for (auto &m : maps)
        munmap(m.second.ptr, m.second.len);
    maps.clear();
    config.reset();
    if (release && camera) {
        camera->requestCompleted.disconnect(this);
        camera->release();
        camera.reset();
    }
}

// Кадр готов (поток libcamera). Буфер после возврата снова уйдёт камере — всё нужное копируем здесь.
void CameraDevice::Private::done(Request *req)
{
    if (req->status() == Request::RequestCancelled)
        return;
    const FrameBuffer *fb = req->buffers().begin()->second;
    const auto it = maps.find(fb);
    if (it == maps.end())
        return;
    const uchar *data = static_cast<const uchar *>(it->second.ptr) + fb->planes()[0].offset;
    const QImage wrap(data, size.width(), size.height(), stride, format);

    if (wantShot.exchange(false)) {
        QImage img = wrap.copy();
        q->m_jobs.start([this, img] { save(img); });
    }
    // видоискателю — прореженная копия: целый кадр (до 50 МБ) 30 раз в секунду на экран не нужен
    QImage small;
    if (thin <= 1) {
        small = wrap.copy();
    } else if (wrap.depth() == 32) {
        const int w = size.width() / thin, h = size.height() / thin;
        small = QImage(w, h, format);
        for (int y = 0; y < h; ++y) {
            const quint32 *src = reinterpret_cast<const quint32 *>(wrap.constScanLine(y * thin));
            quint32 *dst = reinterpret_cast<quint32 *>(small.scanLine(y));
            for (int x = 0; x < w; ++x)
                dst[x] = src[x * thin];
        }
    } else {
        small = wrap.scaled(size / thin, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    }
    {
        QMutexLocker lock(&mutex);
        frame = small;
        ++serial;
    }
    if (first.exchange(false)) {
        CameraDevice *dev = q;
        const QSize s = small.size();
        const int rot = rotation;
        dev->post([dev, s, rot] {
            dev->m_frameSize = s;
            dev->m_rotation = rot;
            Q_EMIT dev->frameSizeChanged();
            if (dev->m_wanted && !dev->m_active) { dev->m_active = true; Q_EMIT dev->activeChanged(); }
        });
    }
    Q_EMIT q->frameReady();
    if (running) {
        req->reuse(Request::ReuseBuffers);
        camera->queueRequest(req);
    }
}

// Снимок в файл (фоновый поток): поворот, JPEG, EXIF с датой.
void CameraDevice::Private::save(QImage img)
{
    CameraDevice *dev = q;
    const QDateTime now = QDateTime::currentDateTime();
    if (rotation % 360)
        img = img.transformed(QTransform().rotate(rotation));
    QByteArray jpeg;
    QBuffer buf(&jpeg);
    buf.open(QIODevice::WriteOnly);
    QImageWriter writer(&buf, "jpeg");
    writer.setQuality(93);
    bool ok = writer.write(img) && jpeg.startsWith("\xFF\xD8");
    QString path;
    if (ok) {
        jpeg.insert(2, exifSegment(now));
        QDir().mkpath(shotDir());
        const QString base = shotDir() + "/IMG_" + now.toString(QStringLiteral("yyyyMMdd_HHmmss"));
        path = base + ".jpg";
        for (int n = 2; QFileInfo::exists(path); ++n)      // два снимка в одну секунду
            path = base + "_" + QString::number(n) + ".jpg";
        QSaveFile out(path);
        ok = out.open(QIODevice::WriteOnly) && out.write(jpeg) == jpeg.size() && out.commit();
    }
    if (!ok)
        qWarning("naomi: камера: снимок не записан (%s)", qPrintable(path));
    dev->post([dev, ok, path] {
        dev->m_shooting = false;
        Q_EMIT dev->shootingChanged();
        if (ok) {
            dev->m_lastShot = QUrl::fromLocalFile(path);
            Q_EMIT dev->lastShotChanged();
            Q_EMIT dev->shotSaved(path);
        } else {
            Q_EMIT dev->shotFailed();
        }
    });
}

CameraDevice::CameraDevice(QObject *parent) : QObject(parent), d(new Private)
{
    d->q = this;
    m_jobs.setMaxThreadCount(1);
    m_jobs.setExpiryTimeout(-1);     // поток один и тот же: libcamera не любит, когда её зовут из разных
    // последний снимок прошлых запусков — на кнопку «Галереи» (имена идут по времени съёмки)
    const QStringList old = QDir(shotDir()).entryList({ QStringLiteral("IMG_*.jpg") }, QDir::Files, QDir::Name);
    if (!old.isEmpty())
        m_lastShot = QUrl::fromLocalFile(shotDir() + "/" + old.last());
}

CameraDevice::~CameraDevice()
{
    m_wanted = false;
    m_jobs.start([this] {
        d->close(true);
        d->cameras.clear();
        if (d->manager)
            d->manager->stop();
        d->manager.reset();
    });
    m_jobs.waitForDone();
}

void CameraDevice::post(std::function<void()> ui)
{
    QMetaObject::invokeMethod(this, std::move(ui), Qt::QueuedConnection);
}

void CameraDevice::setActive(bool on)
{
    if (on == m_wanted)
        return;
    m_wanted = on;
    if (!m_error.isEmpty()) { m_error.clear(); Q_EMIT errorChanged(); }
    if (on) {
        Q_EMIT activeChanged();      // starting
        const int index = m_index;
        m_jobs.start([this, index] {
            QString err;
            int count = 0;
            bool front = false;
            if (!d->init() || d->cameras.empty()) {
                err = QStringLiteral("none");
            } else {
                count = int(d->cameras.size());
                const int i = std::min(index, count - 1);
                front = d->cameras[i]->properties().get(properties::Location).value_or(-1)
                        == properties::LocationFront;
                if (!d->open(i)) {
                    d->close(true);
                    err = QStringLiteral("fail");
                }
            }
            post([this, err, count, front] {
                if (m_count != count) { m_count = count; Q_EMIT listChanged(); }
                if (m_front != front) { m_front = front; Q_EMIT indexChanged(); }
                if (!err.isEmpty() && m_wanted) { m_error = err; Q_EMIT errorChanged(); Q_EMIT activeChanged(); }
            });
        });
    } else {
        m_active = false;
        if (m_shooting) { m_shooting = false; Q_EMIT shootingChanged(); }
        Q_EMIT activeChanged();
        m_jobs.start([this] {
            d->close(true);
            QMutexLocker lock(&d->mutex);
            d->frame = QImage();
            ++d->serial;
        });
    }
}

void CameraDevice::shoot()
{
    if (!m_active || m_shooting)
        return;
    m_shooting = true;
    Q_EMIT shootingChanged();
    d->wantShot = true;              // следующий же кадр камеры — целиком
}

void CameraDevice::flip()
{
    if (m_count < 2 || m_shooting)
        return;
    m_index = (m_index + 1) % m_count;
    Q_EMIT indexChanged();
    if (m_wanted) {                  // выключить и включить уже с другой
        setActive(false);
        setActive(true);
    }
}

QImage CameraDevice::takeFrame(quint64 *serial)
{
    QMutexLocker lock(&d->mutex);
    *serial = d->serial;
    return d->frame;
}

CameraView::CameraView(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

void CameraView::setCamera(CameraDevice *c)
{
    if (c == m_camera)
        return;
    if (m_camera)
        m_camera->disconnect(this);
    m_camera = c;
    if (c) {
        connect(c, &CameraDevice::frameReady, this, &QQuickItem::update, Qt::QueuedConnection);
        connect(c, &CameraDevice::activeChanged, this, &QQuickItem::update);
    }
    Q_EMIT cameraChanged();
    update();
}

QSGNode *CameraView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    if (!m_camera) {
        delete node;
        return nullptr;
    }
    quint64 serial = 0;
    const QImage img = m_camera->takeFrame(&serial);
    if (img.isNull()) {
        delete node;
        m_serial = serial;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        m_serial = serial - 1;
    }
    if (serial != m_serial) {
        node->setTexture(window()->createTextureFromImage(img, QQuickWindow::TextureIsOpaque));
        m_serial = serial;
    }
    node->setRect(boundingRect());
    return node;
}
