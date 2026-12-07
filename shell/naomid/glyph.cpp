#include "glyph.h"

#include <QFile>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcGlyph, "naomid.glyph")

namespace {
const QString glyphPath = QStringLiteral("/sys/class/leds/white:indicator/device/");
const QString framePath = glyphPath + QStringLiteral("glyph_frame");
const QString recordingPath = glyphPath + QStringLiteral("recording_brightness");
constexpr int frameSize = 12;

bool writeLevel(const QString &path, const QByteArray &level)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Unbuffered) || file.write(level) != level.size()) {
        qCWarning(lcGlyph, "%s: %s", qPrintable(path), qPrintable(file.errorString()));
        return false;
    }
    return true;
}

bool clearWhite()
{
    return !QFile::exists(framePath) || writeLevel(framePath, QByteArray("0 ").repeated(frameSize - 1) + "0\n");
}

bool clearRecording()
{
    return !QFile::exists(recordingPath) || writeLevel(recordingPath, "0\n");
}
}

Glyph::Glyph(QObject *parent)
    : BusObject("/org/naomi/Phone/Glyph", "org.naomi.Phone.Glyph", parent)
{
    set("Available", available());
    set("RecordingAvailable", recordingAvailable());
    m_watch.setConnection(bus());
    m_watch.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &owner) {
        if (owner == m_owner) {
            if (m_whiteActive)
                clearWhite();
            if (m_recordingActive)
                clearRecording();
            m_whiteActive = false;
            m_recordingActive = false;
            setOwner({});
        }
    });
}

bool Glyph::available() const
{
    return QFile::exists(framePath);
}

bool Glyph::recordingAvailable() const
{
    return QFile::exists(recordingPath);
}

bool Glyph::turnOff()
{
    const bool white = clearWhite();
    const bool recording = clearRecording();
    return white && recording;
}

void Glyph::setOwner(const QString &owner)
{
    if (owner == m_owner)
        return;
    if (!m_owner.isEmpty())
        m_watch.removeWatchedService(m_owner);
    m_owner = owner;
    if (!m_owner.isEmpty())
        m_watch.addWatchedService(m_owner);
}

bool Glyph::SetFrame(const QStringList &levels)
{
    if (!calledFromDBus() || levels.size() != frameSize || !available())
        return false;
    const QString sender = message().service();
    if (!m_owner.isEmpty() && m_owner != sender)
        return false;

    QByteArray frame;
    bool lit = false;
    for (const QString &entry : levels) {
        bool valid = false;
        const int value = entry.toInt(&valid);
        if (!valid || value < 0 || value > 255)
            return false;
        lit |= value != 0;
        if (!frame.isEmpty())
            frame += ' ';
        frame += QByteArray::number(value);
    }
    if (!lit && !m_whiteActive)
        return true;
    frame += '\n';
    if (!writeLevel(framePath, frame))
        return false;
    m_whiteActive = lit;
    setOwner(m_whiteActive || m_recordingActive ? sender : QString());
    return true;
}

bool Glyph::SetRecording(double level)
{
    if (!calledFromDBus() || !recordingAvailable() || !(level >= 0 && level <= 255))
        return false;
    const QString sender = message().service();
    if (!m_owner.isEmpty() && m_owner != sender)
        return false;
    const int brightness = qRound(level);
    if (brightness == 0 && !m_recordingActive)
        return true;
    if (!writeLevel(recordingPath, QByteArray::number(brightness) + '\n'))
        return false;
    m_recordingActive = brightness > 0;
    setOwner(m_whiteActive || m_recordingActive ? sender : QString());
    return true;
}
