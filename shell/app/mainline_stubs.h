// Заглушки для сборки под mainline (Nothing Phone 1, Nura): объекты, которых на этом этапе нет, но к которым
// обращается QML телефона. Каждая заглушка уходит, когда переносится настоящая часть (docs/PORT.md).
#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

// naomiAndroid — Android-приложения (Waydroid). Не перенесено: ни одно окно не считается окном Android.
class AndroidStub : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool asleep READ off NOTIFY asleepChanged)
    Q_PROPERTY(bool frozen READ off CONSTANT)
    Q_PROPERTY(QVariantList apps READ empty CONSTANT)
    Q_PROPERTY(QVariantList tasks READ empty CONSTANT)
    Q_PROPERTY(bool installed READ off CONSTANT)
public:
    QString state() const { return QStringLiteral("off"); }
    bool off() const { return false; }
    QVariantList empty() const { return {}; }
    Q_INVOKABLE void setSeen(bool, int) {}
    Q_INVOKABLE void setWindows(bool) {}
    using QObject::QObject;
    Q_INVOKABLE bool isAndroid(qint64) const { return false; }
signals:
    void window(QObject *, QObject *);
    void stateChanged();
    void asleepChanged();
};
