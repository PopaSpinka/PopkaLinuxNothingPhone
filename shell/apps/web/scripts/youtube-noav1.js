// «Браузер» — YouTube без AV1 (docs/WEB.md, «Аппаратное видео в движке»). Видео раскодирует видеоблок
// телефона: он умеет H.264, HEVC и VP9, а AV1 — нет, и AV1 раскодировал бы процессор (на 1080p — почти 4 ядра).
// Страница YouTube (и её плеер, встроенный в другие сайты) слышит, что AV1 браузер не умеет, — и берёт VP9, до 4K.
// Пара к youtube-h264.js: тот нужен, когда видеоблок выключен (NAOMI_WEB_HWVIDEO=0) и всё раскодирует процессор.
(() => {
    const host = location.hostname;
    if (!/(^|\.)(youtube\.com|youtube-nocookie\.com)$/.test(host))
        return;
    const heavy = (type) => /av01/i.test(String(type || ""));
    if (window.MediaSource) {
        const isTypeSupported = MediaSource.isTypeSupported.bind(MediaSource);
        MediaSource.isTypeSupported = (type) => !heavy(type) && isTypeSupported(type);
    }
    const canPlayType = HTMLMediaElement.prototype.canPlayType;
    HTMLMediaElement.prototype.canPlayType = function (type) {
        return heavy(type) ? "" : canPlayType.call(this, type);
    };
    if (navigator.mediaCapabilities) {
        const decodingInfo = navigator.mediaCapabilities.decodingInfo.bind(navigator.mediaCapabilities);
        navigator.mediaCapabilities.decodingInfo = (config) =>
            config && config.video && heavy(config.video.contentType)
                ? Promise.resolve({ supported: false, smooth: false, powerEfficient: false })
                : decodingInfo(config);
    }
})();
