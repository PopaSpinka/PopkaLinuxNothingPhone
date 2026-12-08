// Значок программы точками 12 × 12 — как значки погоды (WeatherPanel). Кнопки главного экрана (HomeScreen,
// макет №5 «Ряд кругов», выбор владельца 7 декабря 2026; shots/home-dock-variants). «#» — точка цветом color,
// «*» — точка цветом accent (янтарь), «o» — тусклая, «.» — пусто.
// Рисует Canvas один раз: перерисовка — только когда сменились значок или цвета, не по кадрам.
import QtQuick
import Naomi.Ui

Canvas {
    id: root
    property string name: "camera"
    property real p: 2.4                 // шаг точек
    property color color: Theme.text
    property color accent: Theme.amber
    width: 12 * p; height: 12 * p

    readonly property var grids: ({
        camera: ["............", "....####....", ".##########.", ".#........#.", ".#..####.*#.", ".#.#....#.#.",
                 ".#.#....#.#.", ".#..####..#.", ".#........#.", ".##########.", "............", "............"],
        gallery: ["............", ".##########.", ".#........#.", ".#......*.#.", ".#........#.", ".#...#....#.",
                  ".#..###...#.", ".#.#####.##.", ".#########o.", ".##########.", "............", "............"],
        web: ["....####....", "..##.##.##..", ".#..#..#..#.", ".#..#..#..#.", "############", "#...#..#...#",
              "#...#..#...#", "############", ".#..#..#..#.", ".#..#..#..#.", "..##.##.##..", "....####...."],
        settings: [".....##.....", "..#..##..#..", ".##########.", "..########..", "..##....##..", "####.**.####",
                   "####.**.####", "..##....##..", "..########..", ".##########.", "..#..##..#..", ".....##....."]
    })

    readonly property var deps: [name, p, color, accent]
    onDepsChanged: requestPaint()
    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const g = grids[name]
        if (!g) return
        const r = p * 0.38
        for (let j = 0; j < 12; j++) for (let i = 0; i < 12; i++) {
            const c = g[j][i]
            if (c === ".") continue
            ctx.globalAlpha = c === "o" ? 0.3 : 1
            ctx.fillStyle = c === "*" ? accent : color
            ctx.beginPath(); ctx.arc(i * p + p / 2, j * p + p / 2, c === "o" ? r * 0.8 : r, 0, 2 * Math.PI); ctx.fill()
        }
    }
}
