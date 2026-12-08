// «Браузер» — YouTube в 1080p по умолчанию (просьба владельца 8 декабря 2026; docs/WEB.md). Плеер YouTube
// сам выбирает качество по размеру окна, а у телефона окно в точках страницы маленькое (393 в ширину): даже на весь
// экран он ставил 480p. Сценарий на каждом новом ролике один раз просит у плеера 1080p (нет 1080p — ближайшее
// меньшее). Выбор в меню качества YouTube после этого — как обычно, он главнее. Включается только вместе с
// видеоблоком (NAOMI_WEB_HWVIDEO): процессору 1080p60 тяжело.
(() => {
    if (!/(^|\.)(youtube\.com|youtube-nocookie\.com)$/.test(location.hostname))
        return;
    const order = ["hd2160", "hd1440", "hd1080", "hd720", "large", "medium", "small", "tiny"];
    const want = "hd1080";
    let done = "";
    // loadedmetadata не всплывает, но ловится на документе в фазе захвата — без таймеров и опроса
    document.addEventListener("loadedmetadata", () => {
        const p = document.getElementById("movie_player");
        if (!p || !p.getVideoData || !p.setPlaybackQualityRange || !p.getAvailableQualityLevels)
            return;
        const id = (p.getVideoData() || {}).video_id || "";
        if (!id || id === done)
            return;
        done = id;
        const levels = p.getAvailableQualityLevels();
        const q = order.slice(order.indexOf(want)).find((l) => levels.includes(l));
        if (q)
            p.setPlaybackQualityRange(q, q);
    }, true);
})();
