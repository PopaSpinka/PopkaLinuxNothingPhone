#include "wallpaper_store.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>

#include <algorithm>
#include <cmath>

namespace {
QString dataDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/naomi"; }
QString sourceDir() { return dataDir() + "/wallpapers"; }
QString cropDir() { return dataDir() + "/wallpaper"; }
QString confPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/naomi/wallpaper.ini";
}

struct Cut {
    QString name;   // имя файла вырезки; пусто — не вышло
    QString info;
};

// Вырезка. Исходник читается с уменьшением сразу при чтении, если он намного больше нужного (JPEG это делает
// почти даром), поворот из EXIF учитывается. На выходе — не больше панели и не больше того, что есть в исходнике:
// мелкую картинку не раздуваем в файле, её растянет видеочип.
Cut cut(const QString &file, double cx, double cy, double scale, int screenW, int screenH)
{
    QImageReader reader(sourceDir() + "/" + file);
    reader.setAutoTransform(true);
    QImageReader::setAllocationLimit(1024);
    QSize full = reader.size();   // до поворота; для расчёта уменьшения поворот не важен — оно одинаково по обеим осям
    if (reader.transformation() & QImageIOHandler::TransformationRotate90)
        full.transpose();
    if (full.isValid() && !full.isEmpty()) {
        const double k = std::max(double(screenW) / full.width(), double(screenH) / full.height()) * std::max(1.0, scale);
        const int shrink = int(std::floor(1.0 / k));   // во сколько раз вырезка в исходнике больше панели
        if (shrink >= 2) {
            QSize pre = reader.size();
            reader.setScaledSize(QSize(pre.width() / shrink, pre.height() / shrink));
        }
    }
    QImage img = reader.read();
    if (img.isNull()) {
        qWarning("naomi: обои: %s не читается: %s", qPrintable(file), qPrintable(reader.errorString()));
        return {};
    }
    const double k = std::max(double(screenW) / img.width(), double(screenH) / img.height()) * std::max(1.0, scale);
    const double w = screenW / k, h = screenH / k;   // видимая часть в пикселях прочитанной картинки
    const double x = std::clamp(cx * img.width() - w / 2, 0.0, img.width() - w);
    const double y = std::clamp(cy * img.height() - h / 2, 0.0, img.height() - h);
    const QRect part(qRound(x), qRound(y), std::min(qRound(w), img.width()), std::min(qRound(h), img.height()));
    QImage out = img.copy(part);
    if (out.width() > screenW)
        out = out.scaled(screenW, screenH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    out = out.convertToFormat(QImage::Format_RGB888);

    QDir().mkpath(cropDir());
    const QString name = QStringLiteral("home-%1.jpg").arg(QDateTime::currentMSecsSinceEpoch());
    const QString path = cropDir() + "/" + name;
    if (!out.save(path, "JPG", 95)) {
        qWarning("naomi: обои: не записать %s", qPrintable(path));
        return {};
    }
    const qint64 bytes = QFileInfo(path).size();
    const QString info = QStringLiteral("%1 × %2 · %3 КБ").arg(out.width()).arg(out.height()).arg((bytes + 512) / 1024);
    qInfo("naomi: обои: %s → %s (%s)", qPrintable(file), qPrintable(name), qPrintable(info));
    return { name, info };
}
}

WallpaperStore::WallpaperStore(QObject *parent) : QObject(parent)
{
    QSettings conf(confPath(), QSettings::IniFormat);
    m_crop = conf.value("crop").toString();
    m_file = conf.value("file").toString();
    m_cx = conf.value("cx", 0.5).toDouble();
    m_cy = conf.value("cy", 0.5).toDouble();
    m_scale = conf.value("scale", 1.0).toDouble();
    m_info = conf.value("info").toString();
    if (!m_crop.isEmpty() && !QFile::exists(cropDir() + "/" + m_crop))
        m_crop.clear();
    rescan();
}

QString WallpaperStore::base() const { return QUrl::fromLocalFile(sourceDir() + "/").toString(); }

QUrl WallpaperStore::current() const
{
    return m_crop.isEmpty() ? QUrl() : QUrl::fromLocalFile(cropDir() + "/" + m_crop);
}

void WallpaperStore::rescan()
{
    // только то, что Qt на этом телефоне умеет читать (WebP — нет: модуля нет)
    QStringList masks;
    for (const QByteArray &f : QImageReader::supportedImageFormats())
        if (f == "jpg" || f == "jpeg" || f == "png" || f == "webp")
            masks << "*." + QString::fromLatin1(f);
    const QStringList found = QDir(sourceDir()).entryList(masks, QDir::Files, QDir::Name);
    if (found == m_pictures)
        return;
    m_pictures = found;
    emit picturesChanged();
}

void WallpaperStore::apply(const QString &file, double cx, double cy, double scale, int screenW, int screenH)
{
    if (m_busy || file.isEmpty() || file.contains('/') || screenW <= 0 || screenH <= 0)
        return;
    m_busy = true;
    emit busyChanged();
    QThreadPool::globalInstance()->start([=] {
        const Cut c = cut(file, cx, cy, scale, screenW, screenH);
        QMetaObject::invokeMethod(this, [=] { done(c.name, file, cx, cy, scale, c.info); }, Qt::QueuedConnection);
    });
}

void WallpaperStore::done(const QString &crop, const QString &file, double cx, double cy, double scale, const QString &info)
{
    m_busy = false;
    emit busyChanged();
    if (crop.isEmpty()) {
        emit applied(false);
        return;
    }
    m_crop = crop;
    m_file = file;
    m_cx = cx;
    m_cy = cy;
    m_scale = scale;
    m_info = info;
    save();
    emit changed();
    emit applied(true);
    // прежние вырезки больше не нужны
    for (const QString &old : QDir(cropDir()).entryList({ "home-*.jpg" }, QDir::Files))
        if (old != m_crop)
            QFile::remove(cropDir() + "/" + old);
}

void WallpaperStore::clear()
{
    if (m_busy || m_crop.isEmpty())
        return;
    QFile::remove(cropDir() + "/" + m_crop);
    m_crop.clear();
    m_info.clear();
    save();   // исходник, положение и увеличение помним: вернуть обои — с того же места
    emit changed();
}

void WallpaperStore::save()
{
    QSettings conf(confPath(), QSettings::IniFormat);
    conf.setValue("crop", m_crop);
    conf.setValue("file", m_file);
    conf.setValue("cx", m_cx);
    conf.setValue("cy", m_cy);
    conf.setValue("scale", m_scale);
    conf.setValue("info", m_info);
}
