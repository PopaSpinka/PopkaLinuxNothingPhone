// НаомиФон — гости видеокодека: другие программы телефона, которым Venus нужен рядом с трансляцией стола (PopkaTV,
// docs/POPKATV.md). Видеокодек один, и запас его частоты делят все сеансы (docs/STREAM.md, «Кодек на всех»): кодер
// стола берёт почти весь, и второй сеанс драйвер уже не пускал. Гость называет свою долю — кодер стола её оставляет.
// Сессионная шина, служба org.naomi.Codec, объект /codec, метод Guest(доля) — блоков 16 × 16 в секунду: кадр гостя ×
// его «скорость работы», кодер и декодеры вместе; 0 — больше не нужно. Гость ушёл с шины (вышел, упал) — его доля
// свободна сама.
#pragma once

#include <QDBusContext>
#include <QHash>
#include <QObject>

class QDBusServiceWatcher;

class CodecGuests : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Codec")
public:
    explicit CodecGuests(QObject *parent = nullptr);
    int load() const { return m_load; }

public slots:
    Q_SCRIPTABLE void Guest(int load);

signals:
    void loadChanged(int load);

private:
    void set(const QString &guest, int load);
    QHash<QString, int> m_loads;   // уникальное имя гостя на шине → доля
    int m_load = 0;
    QDBusServiceWatcher *m_watch;
};
