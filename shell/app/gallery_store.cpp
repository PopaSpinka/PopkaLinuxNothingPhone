#include "gallery_store.h"
#include "video_player.h"

#include <QAtomicInt>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QQuickAsyncImageProvider>
#include <QRunnable>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThreadPool>

#include <algorithm>
#include <cmath>

namespace {
const int kThumb = 384;   // сторона плитки в пикселях: три в ряд на панели 1080 — по 360

QString thumbDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/naomi/thumbs";
}

QString thumbFile(const QString &path, const QString &stamp)
{
    return thumbDir() + "/" + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex())
            + "-" + stamp + ".jpg";
}

bool isPhoto(const QString &suffix)
{
    static const QStringList ok = { "jpg", "jpeg", "png", "gif" };
    return ok.contains(suffix);
}
bool isVideo(const QString &suffix)
{
    static const QStringList ok = { "mp4", "mov", "m4v", "mkv", "webm", "3gp" };
    return ok.contains(suffix);
}

// Дата съёмки из JPEG. Разбора EXIF в Qt нет, а нужна одна дата — ищем её как текст: в EXIF даты записаны
// строками «2026:12:02 14:32:07» в начале файла. Их там до трёх (съёмка, оцифровка, изменение) — берём самую
// раннюю. Нет ни одной — 0.
qint64 shotTime(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    const QByteArray head = f.read(128 * 1024);
    if (!head.startsWith("\xFF\xD8"))
        return 0;
    qint64 best = 0;
    const char *d = head.constData();
    const int n = head.size();
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    for (int i = 0; i + 19 <= n; ++i) {
        if (d[i + 4] != ':' || d[i + 7] != ':' || d[i + 10] != ' ' || d[i + 13] != ':' || d[i + 16] != ':')
            continue;
        bool ok = true;
        for (int k : { 0, 1, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15, 17, 18 })
            ok = ok && digit(d[i + k]);
        if (!ok)
            continue;
        const QDateTime t = QDateTime::fromString(QString::fromLatin1(d + i, 19), QStringLiteral("yyyy:MM:dd HH:mm:ss"));
        if (t.isValid() && t.date().year() >= 1990) {
            const qint64 ms = t.toMSecsSinceEpoch();
            if (best == 0 || ms < best)
                best = ms;
        }
        i += 18;
    }
    return best;
}

QVector<GalleryStore::Entry> scan()
{
    QVector<GalleryStore::Entry> out;
    QStringList roots = { QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                          QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) };
    roots.removeDuplicates();
    for (const QString &root : roots) {
        if (root.isEmpty() || root == QDir::homePath())   // папки не заданы — весь дом не перебираем
            continue;
        QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QFileInfo info(it.next());
            if (info.fileName().startsWith('.') || info.size() == 0)
                continue;
            const QString suffix = info.suffix().toLower();
            const bool video = isVideo(suffix);
            if (!video && !isPhoto(suffix))
                continue;
            GalleryStore::Entry e;
            e.path = info.absoluteFilePath();
            e.mtime = info.lastModified().toMSecsSinceEpoch();
            e.video = video;
            const qint64 shot = (suffix == "jpg" || suffix == "jpeg") ? shotTime(e.path) : 0;
            e.time = shot > 0 ? shot : e.mtime;
            out.append(e);
        }
    }
    std::sort(out.begin(), out.end(), [](const GalleryStore::Entry &a, const GalleryStore::Entry &b) {
        return a.time != b.time ? a.time > b.time : a.path < b.path;
    });
    return out;
}

// Плитка: читаем исходник сразу уменьшенным (JPEG это делает почти даром), с поворотом из EXIF, вырезаем квадрат
// из середины. id — «<путь в hex>/<время изменения>»
QImage makeThumb(const QString &id)
{
    const int slash = id.indexOf('/');
    const QString path = QString::fromUtf8(QByteArray::fromHex(id.left(slash).toLatin1()));
    const QString stamp = slash < 0 ? QString() : id.mid(slash + 1);
    if (path.isEmpty())
        return {};
    const QString cached = thumbFile(path, stamp);
    QImage img(cached);
    if (!img.isNull())
        return img.convertToFormat(QImage::Format_RGB32);

    if (isVideo(QFileInfo(path).suffix().toLower())) {
        img = videoFirstFrame(path, kThumb);   // плитка видео — его первый кадр
        if (img.isNull()) {
            qWarning("naomi: галерея: видео %s не читается", qPrintable(path));
            return {};
        }
    } else {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const QSize full = reader.size();
        if (full.isValid() && !full.isEmpty()) {
            const double k = double(kThumb) / std::min(full.width(), full.height());
            if (k < 1)
                reader.setScaledSize(QSize(int(std::ceil(full.width() * k)), int(std::ceil(full.height() * k))));
        }
        img = reader.read();
        if (img.isNull()) {
            qWarning("naomi: галерея: %s не читается: %s", qPrintable(path), qPrintable(reader.errorString()));
            return {};
        }
    }
    const int side = std::min({ img.width(), img.height(), kThumb });
    img = img.copy((img.width() - side) / 2, (img.height() - side) / 2, side, side).convertToFormat(QImage::Format_RGB32);
    QDir().mkpath(thumbDir());
    QSaveFile out(cached);   // целиком или никак: недописанная плитка не останется
    if (out.open(QIODevice::WriteOnly) && img.save(&out, "JPG", 88))
        out.commit();
    return img;
}

class ThumbResponse : public QQuickImageResponse, public QRunnable
{
public:
    explicit ThumbResponse(const QString &id) : m_id(id) { setAutoDelete(false); }   // удаляет движок QML
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_image.isNull() && !m_cancel.loadRelaxed() ? QStringLiteral("нет плитки") : QString(); }
    void cancel() override { m_cancel.storeRelaxed(1); }   // плитка уехала с экрана раньше, чем дошла очередь
    void run() override
    {
        if (!m_cancel.loadRelaxed())
            m_image = makeThumb(m_id);
        emit finished();
    }

private:
    QString m_id;
    QImage m_image;
    QAtomicInt m_cancel;
};

class ThumbProvider : public QQuickAsyncImageProvider
{
public:
    ThumbProvider() { m_pool.setMaxThreadCount(3); }   // не все ядра: экрану тоже рисовать
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &) override
    {
        auto *r = new ThumbResponse(id);
        m_pool.start(r);
        return r;
    }

private:
    QThreadPool m_pool;
};
}

GalleryStore::GalleryStore(QObject *parent) : QObject(parent)
{
    QImageReader::setAllocationLimit(1024);   // большие снимки (до 1 ГБ в памяти при чтении) — читать
}

QQmlImageProviderBase *GalleryStore::thumbProvider() { return new ThumbProvider; }

void GalleryStore::rescan()
{
    if (m_busy)
        return;
    m_busy = true;
    emit busyChanged();
    QThreadPool::globalInstance()->start([this] {
        QVector<Entry> found = scan();
        QMetaObject::invokeMethod(this, [this, found] {
            m_busy = false;
            emit busyChanged();
            if (found == m_items)
                return;
            m_items = found;
            m_videos = int(std::count_if(found.begin(), found.end(), [](const Entry &e) { return e.video; }));
            ++m_revision;
            emit changed();
        }, Qt::QueuedConnection);
    });
}

QString GalleryStore::thumb(int i) const
{
    if (i < 0 || i >= m_items.size())
        return {};
    return QStringLiteral("image://gallery/") + QString::fromLatin1(m_items[i].path.toUtf8().toHex())
            + "/" + QString::number(m_items[i].mtime);
}

QUrl GalleryStore::url(int i) const
{
    return i < 0 || i >= m_items.size() ? QUrl() : QUrl::fromLocalFile(m_items[i].path);
}

bool GalleryStore::video(int i) const { return i >= 0 && i < m_items.size() && m_items[i].video; }

double GalleryStore::time(int i) const { return i < 0 || i >= m_items.size() ? 0 : double(m_items[i].time); }

QString GalleryStore::name(int i) const
{
    return i < 0 || i >= m_items.size() ? QString() : QFileInfo(m_items[i].path).fileName();
}

bool GalleryStore::remove(int i)
{
    if (i < 0 || i >= m_items.size())
        return false;
    const Entry e = m_items[i];
    if (!QFile::remove(e.path) && QFileInfo::exists(e.path)) {
        qWarning("naomi: галерея: %s не удаляется", qPrintable(e.path));
        return false;
    }
    QFile::remove(thumbFile(e.path, QString::number(e.mtime)));
    m_items.remove(i);
    if (e.video)
        --m_videos;
    ++m_revision;
    emit changed();
    return true;
}
