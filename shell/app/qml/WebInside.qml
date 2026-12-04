// Проба «страница внутри оболочки» (docs/SMOOTH.md, раздел 10): страница движка браузера прямо в сцене оболочки,
// без окна Wayland между ними. Только для замера: профиль, вид «телефон» и фильтр рекламы — как у браузера
// (apps/web/qml/Phone.qml), полосы, вкладок и клавиатуры нет. Включается NAOMI_WEB_INSIDE=АДРЕС.
import QtQuick
import QtWebEngine

Rectangle {
    color: "#ffffff"

    WebEngineProfilePrototype {
        id: proto
        storageName: "naomi-web-phone"
        persistentStoragePath: webDataDir
        cachePath: webCacheDir
        persistentCookiesPolicy: WebEngineProfile.ForcePersistentCookies
    }

    WebEngineView {
        id: view
        anchors.fill: parent
        anchors.topMargin: 36
        anchors.bottomMargin: 72      // как у браузера: полоса и зона жеста
        backgroundColor: "#ffffff"
        settings.showScrollBars: false
        settings.dnsPrefetchEnabled: true
    }

    Component.onCompleted: {
        const profile = proto.instance()
        const chrome = (profile.httpUserAgent.match(/Chrome\/([0-9]+)/) || [, "140"])[1]
        profile.httpUserAgent = "Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/"
                                + chrome + ".0.0.0 Mobile Safari/537.36"
        profile.clientHints.platform = "Android"
        profile.clientHints.platformVersion = "10.0.0"
        profile.clientHints.mobile = true
        profile.clientHints.model = "K"
        profile.clientHints.formFactors = ["Mobile"]
        profile.httpAcceptLanguage = "ru-RU,ru;q=0.9,en-US;q=0.8,en;q=0.7"
        webFilter.attach(profile)
        view.profile = profile
        view.url = naomiWebInside
    }
}
