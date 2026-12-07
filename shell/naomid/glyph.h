#pragma once

#include "bus_object.h"

#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QStringList>

class Glyph : public BusObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Phone.Glyph")
    Q_PROPERTY(bool Available READ available)
    Q_PROPERTY(bool RecordingAvailable READ recordingAvailable)

public:
    explicit Glyph(QObject *parent = nullptr);
    bool available() const;
    bool recordingAvailable() const;
    static bool turnOff();

public slots:
    // Cameras, diagonal, ring, dot, then the eight strip segments (bottom-up).
    Q_SCRIPTABLE bool SetFrame(const QStringList &levels);
    Q_SCRIPTABLE bool SetRecording(double level);

private:
    void setOwner(const QString &owner);
    QDBusServiceWatcher m_watch;
    QString m_owner;
    bool m_whiteActive = false;
    bool m_recordingActive = false;
};
