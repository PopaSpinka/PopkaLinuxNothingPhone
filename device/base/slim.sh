#!/bin/sh
# Из свежей Nura с Phosh — наша система: в списке пакетов (/etc/apk/world) остаётся только device/base/world,
# всё остальное (Phosh, программы GNOME, связка postmarketos-base-ui, tuned) удаляется вместе с зависимостями.
# Зовёт tools/phone slim; описание и откат — docs/SYSTEM.md, «Одной командой». От root, нужна сеть.
#   slim.sh check — только показать, что добавится и что удалится; ничего не меняет, root не нужен
# Ядро, libcamera и движок браузера не трогает: их ставят tools/kernel, tools/libcamera, tools/webengine.
set -eu
HERE=$(dirname "$0")
PINNED="linux-postmarketos-qcom-sc7280 libcamera libcamera-tools qt6-qtwebengine"   # в world бывают с версией
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
{ grep -v '^#' "$HERE/world"; printf '%s\n' $PINNED; } | grep . | sort -u > "$T/want"
sed 's/[=<>~].*//' /etc/apk/world | grep . | sort -u > "$T/have"
# ядро само не добавляем: оно приходит с пакетом устройства, пока его не закрепит tools/kernel install
add=$(comm -23 "$T/want" "$T/have" | grep -v '^linux-postmarketos-' | tr '\n' ' ')
del=$(comm -13 "$T/want" "$T/have" | tr '\n' ' ')
echo "Добавить в список / to add:    ${add:-—}"
echo "Убрать из списка / to remove:  ${del:-—}"
[ "${1:-}" = check ] && exit 0

[ "$(id -u)" = 0 ] || { echo "нужен root: sudo sh $0" >&2; exit 1; }
OWNER=${NAOMI_USER:-${SUDO_USER:-}}
[ -n "$OWNER" ] && [ "$OWNER" != root ] && id "$OWNER" >/dev/null 2>&1 \
    || { echo "не понял, кто пользователь телефона: задайте NAOMI_USER=имя" >&2; exit 1; }
if [ -n "$del" ] && [ "${NAOMI_YES:-}" != 1 ]; then
    echo "Пакеты из второй строки и всё, что держалось только на них, будут удалены. Экран погаснет до установки"
    echo "оболочки. Продолжить? (да/нет)  /  These packages and everything only they needed will be removed. Go on? (yes/no)"
    read -r answer
    case "$answer" in да|Да|ДА|yes|Yes|y|Y) ;; *) echo "отменено / cancelled"; exit 1 ;; esac
fi

KEEP=$(awk -F: -v u="$OWNER" '$1==u{print $6}' /etc/passwd)/naomi-slim
mkdir -p "$KEEP"
[ -f "$KEEP/world.before" ] || cp /etc/apk/world "$KEEP/world.before"
[ -f "$KEEP/packages.before" ] || apk info -v 2>/dev/null | sort > "$KEEP/packages.before"

echo "== 1. Настройки, которые приходили со связкой Nura =="
sh "$HERE/files.sh"

echo "== 2. Закрепляю своё / pinning ours =="
if [ -n "$add" ]; then
    apk update -q
    apk add --no-interactive $add 2>&1 | tail -2
fi

echo "== 3. Удаляю лишнее / removing the rest =="
if [ -n "$del" ]; then
    apk del --no-interactive $del > "$KEEP/del.log" 2>&1 || { tail -20 "$KEEP/del.log"; exit 1; }
    tail -2 "$KEEP/del.log"
fi
sh "$HERE/files.sh"   # ещё раз: два файла ставятся, только когда файлов Nura уже нет

echo "== 4. Права и службы / groups and services =="
for g in video input audio render; do
    grep -q "^$g:" /etc/group || continue
    id -Gn "$OWNER" | tr ' ' '\n' | grep -Fxq "$g" || addgroup "$OWNER" "$g"
done
# службы пользователя живут без открытого входа: иначе оболочка гаснет, как только закрывается SSH
mkdir -p /var/lib/systemd/linger && touch "/var/lib/systemd/linger/$OWNER"
# журнал — не больше 150 МБ
mkdir -p /etc/systemd/journald.conf.d
printf '[Journal]\nSystemMaxUse=150M\n' > /etc/systemd/journald.conf.d/90-naomi-size.conf
# звук ведёт PulseAudio; службы PipeWire, если пакет остался зависимостью, не запускать
systemctl --global mask pipewire.socket pipewire-pulse.socket wireplumber.service \
    call-audio-idle-suspend-workaround.service >/dev/null 2>&1 || true
if [ -d /run/systemd/system ]; then
    systemctl daemon-reload
    systemctl restart systemd-journald || true
fi

apk info -v 2>/dev/null | sort > "$KEEP/packages.after"
chown -R "$OWNER" "$KEEP"
echo "== ГОТОВО / DONE: пакетов $(wc -l < "$KEEP/packages.after") (было $(wc -l < "$KEEP/packages.before")). Перезагрузите телефон / reboot the phone. =="
