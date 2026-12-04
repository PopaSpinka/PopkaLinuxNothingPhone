// Выпадающий список сайта (<select>) на телефоне: вместо окошка движка «как на компьютере» (мелкое, пальцем не
// попасть) — лист снизу страницы с крупными строками. Работает в каждой странице и рамке, в отдельном мире
// сценариев: сайт его не видит. Оформление — только через свойства стиля (правила CSP сайта этому не мешают).
// Списки с несколькими выбранными (multiple, size > 1) сайт рисует сам — их не трогаем.
(function () {
    let host = null;
    function css(el, text) { el.style.cssText = text; return el; }
    function close() { if (host) { host.remove(); host = null; } }
    function choose(sel, opt) {
        close();
        if (opt.selected)
            return;
        opt.selected = true;
        sel.dispatchEvent(new Event("input", { bubbles: true }));
        sel.dispatchEvent(new Event("change", { bubbles: true }));
    }
    function open(sel) {
        close();
        host = css(document.createElement("div"), "all:initial;position:fixed;left:0;top:0;right:0;bottom:0;z-index:2147483647;");
        const root = host.attachShadow({ mode: "closed" });
        const back = css(document.createElement("div"),
                         "position:absolute;left:0;top:0;right:0;bottom:0;background:rgba(0,0,0,.55);touch-action:none;");
        back.addEventListener("click", close);
        const card = css(document.createElement("div"),
                         "position:absolute;left:0;right:0;bottom:0;max-height:70%;overflow-y:auto;overscroll-behavior:contain;"
                         + "box-sizing:border-box;background:#161614;color:#ece9e3;border-radius:22px 22px 0 0;padding:10px 0 14px;"
                         + "font:16px/1.3 'Google Sans',system-ui,sans-serif;-webkit-tap-highlight-color:transparent;user-select:none;");
        let current = null;
        function add(opt, inGroup) {
            const off = opt.disabled || inGroup;
            const row = css(document.createElement("div"),
                            "display:flex;align-items:center;min-height:24px;padding:14px 22px 14px 14px;" + (off ? "opacity:.4;" : ""));
            const mark = css(document.createElement("span"), "flex:none;width:30px;text-align:center;");
            mark.textContent = opt.selected ? "✓" : "";
            const name = css(document.createElement("span"), "flex:1;min-width:0;overflow-wrap:anywhere;");
            name.textContent = opt.label || opt.text || " ";
            row.append(mark, name);
            if (!off)
                row.addEventListener("click", function () { choose(sel, opt); });
            if (opt.selected)
                current = row;
            card.append(row);
        }
        for (const child of sel.children) {
            if (child.tagName === "OPTGROUP") {
                const label = css(document.createElement("div"), "padding:14px 22px 4px 44px;font-size:13px;color:#7d786e;");
                label.textContent = child.label;
                card.append(label);
                for (const opt of child.children)
                    if (opt.tagName === "OPTION" && !opt.hidden)
                        add(opt, child.disabled);
            } else if (child.tagName === "OPTION" && !child.hidden) {
                add(child, false);
            }
        }
        root.append(back, card);
        (document.fullscreenElement || document.documentElement).append(host);
        if (current)
            current.scrollIntoView({ block: "center" });
    }
    // нажатие на список: окошко движка не открывать (preventDefault), открыть свой лист
    addEventListener("mousedown", function (e) {
        const el = e.composedPath ? e.composedPath()[0] : e.target;
        const sel = el && el.closest ? el.closest("select") : null;
        if (!sel || e.button !== 0 || sel.multiple || sel.size > 1 || sel.disabled)
            return;
        e.preventDefault();
        sel.focus();
        open(sel);
    }, true);
    addEventListener("pagehide", close);
})();
