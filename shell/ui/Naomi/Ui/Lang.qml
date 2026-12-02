// Язык оболочки (docs/LANG.md). Выбирают в «Настройки» → «Система» → «Язык»; помнится в ~/.config/naomi/look.ini
// (Theme.look.lang). Языки: русский (ru, по умолчанию — на нём идёт разработка) и американский английский (en).
//
// Правило: каждая надпись, которую видит человек, пишется сразу на двух языках, там же, где показывается:
//     text: Lang.t("Сеть", "Network")
// Надпись сменится сама, как только сменят язык: привязка QML видит, что Lang.t читает Lang.en.
// Английский — американский: Color, не Colour; дата «December 2»; десятичная точка.
pragma Singleton
import QtQuick

QtObject {
    // список для страницы выбора; новый язык — строка здесь и третий довод у t() (см. docs/LANG.md)
    readonly property var list: [
        { code: "ru", name: "Русский", note: "russian" },
        { code: "en", name: "English", note: "united states" }
    ]
    readonly property string code: Theme.look.lang === "en" ? "en" : "ru"
    readonly property bool en: code === "en"
    readonly property string name: en ? "English" : "Русский"
    function set(c) { Theme.look.lang = c }

    // надпись: русская и английская
    function t(ru, eng) { return en ? eng : ru }

    // число: по-русски — десятичная запятая, по-английски — точка
    function num(v, digits) { const s = v.toFixed(digits); return en ? s : s.replace(".", ",") }

    // слово после числа: «1 пакет, 2 пакета, 5 пакетов» / «1 package, 2 packages»
    function n(count, one, few, many, engOne, engMany) {
        if (en) return count === 1 ? engOne : engMany
        const d = count % 10, h = count % 100
        return d === 1 && h !== 11 ? one : d >= 2 && d <= 4 && (h < 12 || h > 14) ? few : many
    }

    readonly property var monthsRu: ["января", "февраля", "марта", "апреля", "мая", "июня", "июля", "августа",
                                     "сентября", "октября", "ноября", "декабря"]
    readonly property var monthsEn: ["January", "February", "March", "April", "May", "June", "July", "August",
                                     "September", "October", "November", "December"]
    readonly property var daysRu: ["воскресенье", "понедельник", "вторник", "среда", "четверг", "пятница", "суббота"]
    readonly property var daysEn: ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"]
    // день: «2 декабря» / «December 2». date — Date
    function date(d) { return en ? monthsEn[d.getMonth()] + " " + d.getDate() : d.getDate() + " " + monthsRu[d.getMonth()] }
    // то же по времени в секундах (так его отдаёт служба naomid)
    function day(sec) { return date(new Date(sec * 1000)) }
    // «среда · 2 декабря» / «Wednesday · December 2»
    function longDate(d) { return (en ? daysEn : daysRu)[d.getDay()] + " · " + date(d) }

    // Сообщения, которые приходят готовыми русскими фразами не из QML: скрипт обновления device/naomi-update
    // (этап, итог, ошибка) и обои (размер файла). По-английски в них заменяются знакомые куски, остальное
    // остаётся как есть. Новая фраза в скрипте — новая строка здесь. Длинные куски — раньше коротких.
    readonly property var sysWords: [
        ["после обновления всё на месте: Wi-Fi есть", "after the update all is well: Wi-Fi is up"],
        ["после обновления: Wi-Fi выключен, не проверялся", "after the update: Wi-Fi is off, not checked"],
        ["после обновления: знакомой сети рядом нет, Wi-Fi видит другие", "after the update: no known network nearby, Wi-Fi sees others"],
        ["после обновления не поднялся Wi-Fi — возвращено как было", "Wi-Fi did not come up after the update — rolled back"],
        ["после обновления не поднялся Wi-Fi, вернуть не получилось", "Wi-Fi did not come up after the update, rollback failed"],
        ["возвращено как было", "rolled back"],
        ["система не может подобрать пакеты", "the system cannot resolve the packages"],
        ["нет связи с серверами пакетов", "cannot reach the package servers"],
        ["ядро не закреплено — обновление остановлено", "the kernel is not pinned — update stopped"],
        ["в списке оказалось ядро — обновление остановлено", "the kernel is in the list — update stopped"],
        ["без кабеля — подключите зарядку", "without a cable — plug in the charger"],
        ["нет старых версий для возврата", "no old versions to roll back to"],
        ["не удалось сохранить старые версии", "could not save the old versions"],
        ["не удалось сохранить загрузочный раздел", "could not save the boot partition"],
        ["установка прервалась (подробности —", "installation was interrupted (details:"],
        ["Можно «Вернуть как было»", "You can use “Roll back”"],
        ["пакет ядра сменился: было", "the kernel package changed: was"],
        [", стало ", ", now "],
        ["ядро больше не закреплено", "the kernel is no longer pinned"],
        ["Qt обновился, а оболочка не пересобралась", "Qt was updated but the shell was not rebuilt"],
        ["До перезагрузки: «Вернуть как было» или с Mac", "Before rebooting: “Roll back”, or from the Mac:"],
        ["вернуть не получилось (подробности —", "rollback failed (details:"],
        ["копия для возврата", "saving a rollback copy"],
        ["пересборка оболочки", "rebuilding the shell"],
        ["проверка", "checking"],
        ["установка", "installing"],
        ["возврат", "rolling back"],
        ["С Mac:", "From the Mac:"],
        ["с Mac:", "from the Mac:"],
        ["заряд ", "battery at "],
        [" КБ", " KB"]
    ]
    function sys(text) {
        if (!en || !text) return text ?? ""
        let s = text
        for (const w of sysWords) s = s.split(w[0]).join(w[1])
        return s
    }
}
