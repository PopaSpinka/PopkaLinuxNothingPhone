// «Браузер» — блокировка рекламы и слежки (docs/WEB.md, «Реклама и слежка»): перехватчик запросов Qt WebEngine по
// доменным правилам EasyList, EasyPrivacy и RU AdList. Список (~/.local/share/naomi/web/filters.txt) качает и собирает
// оболочка, выключатель (~/.config/naomi/web-shield.ini) — в «Настройках» → Браузер (shell/app/web_settings.h); за
// обоими файлами браузер следит и подхватывает перемену без перезапуска (уже открытую страницу — после обновления).
// Запрос к домену из списка (или его поддомену) не уходит — страница грузится без него: быстрее и без слежки. Саму
// страницу, на которую идут (адрес в строке), не блокирует никогда. Заголовки API — third_party/README.md.
#pragma once

#include <QtWebEngineCore/qwebengineurlrequestinterceptor.h>

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

class WebFilter : public QWebEngineUrlRequestInterceptor
{
    Q_OBJECT
public:
    WebFilter(const QString &listPath, const QString &flagPath, QObject *parent = nullptr);
    void interceptRequest(QWebEngineUrlRequestInfo &info) override;
    // профиль страниц (WebEngineProfile из QML): с этой минуты его запросы идут через фильтр
    Q_INVOKABLE void attach(QObject *profile);

private:
    struct Rule {
        quint32 types = 0;          // какие запросы (биты типов; 0 — все)
        bool thirdParty = false;    // только сторонние (не того же сайта, что страница)
        QStringList on;             // исключение — только на этих сайтах (пусто — везде)
    };
    struct Lists {
        QHash<QString, Rule> block, allow;
        QSet<QString> sites;        // на этих сайтах не блокировать ничего
        bool ok = false;
    };
    void reload();                   // перечитать выключатель и список
    static Lists load(const QString &path);
    const Rule *find(const QHash<QString, Rule> &rules, const QString &host) const;   // домен или его родитель

    QString m_listPath, m_flagPath;
    bool m_on = false;              // выключатель из «Настроек»
    QHash<QString, Rule> m_block, m_allow;
    QSet<QString> m_sites;
    int m_loads = 0;                // номер чтения списка: ответ устаревшего чтения отбрасывается
    quint64 m_blocked = 0, m_logged = 0;
    qint64 m_logAt = 0;
    QDateTime m_listStamp;          // какой список загружен (время файла): не читать тот же дважды
};
