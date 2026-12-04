// naomid — «режим разработчика»: запись работы ядра (docs/DIAG.md). Пока запись идёт, ядро отмечает, какой поток на
// каком ядре процессора работал и кто его разбудил, как менялись частоты и сон ядер, какие прерывания приходили —
// всё по тем же часам (CLOCK_MONOTONIC), что и счёт кадров оболочки. По этой записи видно, кто занимал процессор в
// момент рывка. Запись — свой экземпляр трассировки ядра (/sys/kernel/tracing/instances/naomi), чужим не мешает.
// Страховки: запись сама останавливается через заказанное время (не дольше минуты);
// при запуске службы оставшийся экземпляр убирается. Вне записи служба в ядре ничего не включает.
#pragma once

#include "bus_object.h"

#include <QDBusContext>
#include <QTimer>

class Diag : public BusObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Phone.Diag")
    Q_PROPERTY(bool Recording READ recording)

public:
    explicit Diag(QObject *parent = nullptr);
    ~Diag() override;
    bool recording() const { return prop("Recording").toBool(); }

public slots:
    // начать запись на seconds секунд (1…60); false — запись уже идёт или ядро отказало
    Q_SCRIPTABLE bool Start(int seconds);
    // остановить и сохранить; ответ — путь к файлу записи (читать может только зовущий) или пустая строка
    Q_SCRIPTABLE QString Stop();

private:
    void halt();      // остановить запись, не сохраняя
    void cleanup();   // убрать экземпляр трассировки
    QTimer m_limit;
    uint m_uid = 0;
};
