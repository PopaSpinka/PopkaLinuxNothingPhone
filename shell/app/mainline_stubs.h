// Заглушки для сборки под mainline (Nothing Phone 1, Nura): объекты, которых на этом этапе нет, но к которым
// обращается QML телефона. Каждая заглушка уходит, когда переносится настоящая часть (docs/PORT.md).
#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

// naomiStream — трансляция рабочего стола (shell/stream). Кодер Venus писался под Android-ядро; до переноса
// стол всегда «выключен» и экранов нет.
class StreamStub : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool desktop READ desktop NOTIFY changed)
    Q_PROPERTY(QString viewer READ viewer NOTIFY changed)
    Q_PROPERTY(QVariantList screens READ screens NOTIFY changed)
public:
    using QObject::QObject;
    bool enabled() const { return false; }
    void setEnabled(bool) {}
    bool connected() const { return false; }
    bool desktop() const { return false; }
    QString viewer() const { return {}; }
    QVariantList screens() const { return {}; }
    Q_INVOKABLE void forgetScreen(const QString &) {}
    Q_INVOKABLE void setScreenPosition(const QString &, int) {}
signals:
    void changed();
};

// naomiAndroid — Android-приложения (Waydroid). Не перенесено: ни одно окно не считается окном Android.
class AndroidStub : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE bool isAndroid(qint64) const { return false; }
    Q_INVOKABLE void window(QObject *, QObject *) {}
};
