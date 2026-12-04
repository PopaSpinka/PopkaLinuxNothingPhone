// «Настройки» → Браузер (docs/WEB.md, «Реклама и слежка»): выключатель блокировки рекламы и слежки и список правил.
// Выключатель — файл ~/.config/naomi/web-shield.ini, список — ~/.local/share/naomi/web/filters.txt; браузер
// (apps/web, web_filter.h) следит за обоими и подхватывает без перезапуска. Список телефон качает сам: EasyList,
// EasyPrivacy и RU AdList — из них берутся только правила «весь домен» (||домен^), остальное браузеру не под силу.
#pragma once

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QStringList>

class WebSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool shield READ shield WRITE setShield NOTIFY shieldChanged)
    Q_PROPERTY(int rules READ rules NOTIFY listChanged)                 // доменов в списке; 0 — списка нет
    Q_PROPERTY(QDateTime updated READ updated NOTIFY listChanged)       // когда список скачан
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)            // "" | "loading" | "error"
public:
    explicit WebSettings(QObject *parent = nullptr);
    bool shield() const { return m_shield; }
    void setShield(bool on);
    int rules() const { return m_rules; }
    QDateTime updated() const { return m_updated; }
    QString state() const { return m_state; }
    Q_INVOKABLE void refresh();   // скачать списки заново

signals:
    void shieldChanged();
    void listChanged();
    void stateChanged();

private:
    void fetchNext();
    void finish(bool ok);
    void readList();
    void setState(const QString &state);

    QNetworkAccessManager m_net;
    QString m_flagPath, m_listPath;
    QStringList m_queue;        // адреса списков, которые ещё качать
    QList<QByteArray> m_texts;  // скачанные списки
    bool m_shield = false;
    int m_rules = 0;
    QDateTime m_updated;
    QString m_state;
};
