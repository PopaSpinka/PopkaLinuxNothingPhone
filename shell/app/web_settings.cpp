#include "web_settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUrl>

namespace {

const char *const kLists[] = {
    "https://easylist.to/easylist/easylist.txt",
    "https://easylist.to/easylist/easyprivacy.txt",
    "https://easylist-downloads.adblockplus.org/advblock.txt",   // RU AdList: реклама русских сайтов
};

// типы запросов EasyList → имена, которые читает браузер (web_filter.cpp, typeBit)
QString typeName(const QByteArray &option)
{
    static const QHash<QByteArray, QString> names{
        {"script", "script"}, {"image", "image"}, {"stylesheet", "css"}, {"xmlhttprequest", "xhr"},
        {"subdocument", "frame"}, {"media", "media"}, {"font", "font"}, {"object", "object"}, {"ping", "ping"},
        {"websocket", "websocket"}, {"other", "other"}};
    return names.value(option);
}

bool domainOnly(const QByteArray &s)
{
    if (s.isEmpty() || !s.contains('.'))
        return false;
    for (char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-'))
            return false;
    return true;
}

// Одна строка EasyList → строка списка браузера или пусто. Берём только «весь домен»: ||домен^ с понятными
// условиями. Правило с непонятным условием пропускаем: лучше не отсечь рекламу, чем сломать сайт.
QByteArray convert(QByteArray line)
{
    line = line.trimmed();
    const bool allow = line.startsWith("@@");
    if (allow)
        line.remove(0, 2);
    if (!line.startsWith("||"))
        return {};
    line.remove(0, 2);
    const qsizetype end = line.indexOf('^');
    if (end <= 0)
        return {};
    const QByteArray domain = line.left(end).toLower();
    if (!domainOnly(domain))
        return {};
    QByteArray rest = line.mid(end + 1);
    QList<QByteArray> options;
    if (!rest.isEmpty()) {
        if (!rest.startsWith('$'))
            return {};   // после домена идёт путь — не «весь домен»
        options = rest.mid(1).split(',');
    }
    bool third = false, wholeSite = false;
    QStringList types, on;
    for (const QByteArray &raw : options) {
        const QByteArray o = raw.trimmed().toLower();
        if (o == "third-party" || o == "3p") {
            third = true;
        } else if (!typeName(o).isEmpty()) {
            types << typeName(o);
        } else if (allow && (o == "document" || o == "all")) {
            wholeSite = true;
        } else if (allow && o.startsWith("domain=")) {
            for (const QByteArray &d : o.mid(7).split('|')) {
                if (d.startsWith('~') || !domainOnly(d))
                    return {};
                on << QString::fromLatin1(d);
            }
        } else {
            return {};   // popup, domain= у запрета, ~условия, redirect, csp…
        }
    }
    if (wholeSite)
        return (types.isEmpty() && on.isEmpty() && !third) ? "s " + domain : QByteArray();
    QByteArray out = (allow ? "a " : "b ") + domain;
    if (third && !allow)
        out += " 3";
    if (!types.isEmpty())
        out += " t=" + types.join(',').toLatin1();
    if (!on.isEmpty())
        out += " on=" + on.join(',').toLatin1();
    return out;
}

// все скачанные списки → файл браузера; возвращает число запретов (0 — не вышло)
int writeList(const QList<QByteArray> &texts, const QString &path)
{
    QSet<QByteArray> seen;
    QList<QByteArray> lines;
    int blocks = 0;
    for (const QByteArray &text : texts) {
        qsizetype at = 0;
        while (at < text.size()) {
            qsizetype nl = text.indexOf('\n', at);
            if (nl < 0)
                nl = text.size();
            const QByteArray rule = convert(text.mid(at, nl - at));
            at = nl + 1;
            if (rule.isEmpty() || seen.contains(rule))
                continue;
            seen.insert(rule);
            lines.append(rule);
            blocks += rule.startsWith("b ");
        }
    }
    if (blocks < 1000)   // вместо списка пришло что-то другое (страница ошибки) — старый список не трогаем
        return 0;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);   // целиком или никак: браузер не прочтёт половину
    if (!file.open(QIODevice::WriteOnly))
        return 0;
    file.write("# naomi-filters " + QByteArray::number(blocks) + "\n");
    for (const QByteArray &l : lines)
        file.write(l + '\n');
    return file.commit() ? blocks : 0;
}

} // namespace

WebSettings::WebSettings(QObject *parent)
    : QObject(parent)
    , m_flagPath(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/naomi/web-shield.ini")
    , m_listPath(QDir::homePath() + "/.local/share/naomi/web/filters.txt")
{
    m_shield = QSettings(m_flagPath, QSettings::IniFormat).value("shield/on", false).toBool();
    readList();
    // списки стареют: раз в неделю обновить самим — через пару минут после старта, когда сеть уже поднялась
    QTimer::singleShot(120000, this, [this] {
        if (m_shield && (m_rules == 0 || m_updated.daysTo(QDateTime::currentDateTime()) >= 7))
            refresh();
    });
}

void WebSettings::readList()
{
    int rules = 0;
    QDateTime updated;
    QFile file(m_listPath);
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray head = file.readLine().trimmed();
        if (head.startsWith("# naomi-filters "))
            rules = head.mid(16).toInt();
        updated = QFileInfo(file).lastModified();
    }
    if (rules == m_rules && updated == m_updated)
        return;
    m_rules = rules;
    m_updated = updated;
    emit listChanged();
}

void WebSettings::setShield(bool on)
{
    if (on == m_shield)
        return;
    m_shield = on;
    QDir().mkpath(QFileInfo(m_flagPath).absolutePath());
    QSettings flag(m_flagPath, QSettings::IniFormat);
    flag.setValue("shield/on", on);
    flag.sync();
    emit shieldChanged();
    if (on && m_rules == 0)   // включили впервые — списка ещё нет
        refresh();
}

void WebSettings::setState(const QString &state)
{
    if (state == m_state)
        return;
    m_state = state;
    emit stateChanged();
}

void WebSettings::refresh()
{
    if (m_state == "loading")
        return;
    m_queue.clear();
    m_texts.clear();
    for (const char *url : kLists)
        m_queue << QString::fromLatin1(url);
    setState("loading");
    fetchNext();
}

void WebSettings::fetchNext()
{
    if (m_queue.isEmpty()) {
        // разбор — в стороне от потока интерфейса: сотни тысяч строк (docs/SMOOTH.md, правило)
        const QList<QByteArray> texts = std::exchange(m_texts, {});
        const QString path = m_listPath;
        QPointer<WebSettings> self(this);
        QThread *worker = QThread::create([texts, path, self] {
            const int blocks = writeList(texts, path);
            QMetaObject::invokeMethod(qApp, [self, blocks] {
                if (self)
                    self->finish(blocks > 0);
            }, Qt::QueuedConnection);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start(QThread::LowPriority);
        return;
    }
    QNetworkRequest request{QUrl(m_queue.takeFirst())};
    request.setTransferTimeout(30000);
    QNetworkReply *reply = m_net.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            qWarning("web: список блокировки не скачан: %s — %s", qPrintable(reply->url().toString()),
                     qPrintable(reply->errorString()));
            m_queue.clear();
            m_texts.clear();
            setState("error");
            return;
        }
        m_texts.append(reply->readAll());
        fetchNext();
    });
}

void WebSettings::finish(bool ok)
{
    readList();
    setState(ok ? "" : "error");
    if (ok)
        qInfo("web: список блокировки обновлён: %d доменов", m_rules);
}
