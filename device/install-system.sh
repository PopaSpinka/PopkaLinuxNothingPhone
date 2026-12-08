#!/bin/sh
# Системная часть на телефоне (от root): служба naomid, правило шины, яркость, кнопка питания.
# Зовётся tools/phone install; файлы лежат рядом, сборка — в ~/naomi/build.
set -eu
HERE=$(dirname "$0")
BUILD=${1:?каталог сборки}
[ -x "$BUILD/naomid/naomid" ] || { echo "нет $BUILD/naomid/naomid — сначала tools/phone build" >&2; exit 1; }
# Пользователь телефона (чья оболочка и сборка): в файлах ниже он записан как @NAOMI_USER@ и подставляется здесь.
OWNER=${NAOMI_USER:-${SUDO_USER:-$(stat -c %U "$BUILD")}}
[ -n "$OWNER" ] && [ "$OWNER" != root ] && id "$OWNER" >/dev/null 2>&1 || { echo "не понял, кто пользователь телефона: задайте NAOMI_USER=имя" >&2; exit 1; }
# Сеанс оболочки работает без logind-seat. PulseAudio читает /dev/snd через группу audio.
if ! id -Gn "$OWNER" | tr ' ' '\n' | grep -Fxq audio; then
    addgroup "$OWNER" audio
    echo "Доступ к звуковой карте появится после перезагрузки телефона."
fi
put() { # put права откуда куда — поставить файл, подставив имя пользователя
    sed "s/@NAOMI_USER@/$OWNER/g" "$2" > "$3.new" && chmod "$1" "$3.new" && chown root:root "$3.new" && mv "$3.new" "$3"
}
systemctl stop naomid.service 2>/dev/null || true
trap 'systemctl start naomid.service || true' EXIT
mkdir -p /usr/local/lib/naomi
install -D -m 755 "$BUILD/naomid/naomid" /usr/local/lib/naomi/naomid
put 755 "$HERE/naomi-update" /usr/local/lib/naomi/naomi-update
install -D -m 644 "$HERE/naomi-update-check.service" /etc/systemd/system/naomi-update-check.service
put 644 "$HERE/org.naomi.Phone.conf" /etc/dbus-1/system.d/org.naomi.Phone.conf
put 644 "$HERE/naomid.service" /etc/systemd/system/naomid.service
install -D -m 644 "$HERE/72-naomi-spacewar-haptics.rules" /etc/udev/rules.d/72-naomi-spacewar-haptics.rules
install -D -m 644 "$HERE/90-naomi-backlight.rules" /etc/udev/rules.d/90-naomi-backlight.rules
install -D -m 644 "$HERE/91-naomi-spacewar-audio.rules" /etc/udev/rules.d/91-naomi-spacewar-audio.rules
install -D -m 644 "$HERE/90-naomi-logind.conf" /etc/systemd/logind.conf.d/90-naomi.conf
install -D -m 644 "$HERE/90-naomi-iio-restart.conf" /etc/systemd/system/iio-sensor-proxy.service.d/90-naomi-restart.conf
# Настройки, которые в Nura приходят со связкой postmarketos-base-ui (docs/SYSTEM.md, «Своя связка»)
sh "$HERE/base/files.sh"
udevadm control --reload
udevadm trigger --action=add --subsystem-match=backlight
udevadm trigger --settle --action=change --sysname-match=udmabuf
udevadm trigger --settle --action=change --subsystem-match=sound --attr-match=id=NP1
for event in /sys/class/input/event*; do
    [ -r "$event/device/name" ] || continue
    if [ "$(cat "$event/device/name")" = qcom-spmi-haptics ]; then
        udevadm trigger --settle --action=change "$event"
    fi
done
systemctl daemon-reload
systemctl reload dbus 2>/dev/null || systemctl reload dbus-broker 2>/dev/null || true
systemctl kill -s HUP systemd-logind 2>/dev/null || true
systemctl enable naomid.service naomi-update-check.service >/dev/null 2>&1
systemctl start iio-sensor-proxy.service 2>/dev/null || true   # упала — поднять (90-naomi-iio-restart.conf)
systemctl restart naomid.service
trap - EXIT
echo "naomid: $(systemctl is-active naomid)"
