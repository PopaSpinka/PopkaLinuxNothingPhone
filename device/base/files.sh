#!/bin/sh
# Настройки, которые в Nura приходят со связкой postmarketos-base-ui; у нас связка заменена своим списком
# (device/base/world, docs/SYSTEM.md). Зовут device/base/slim.sh (до удаления связки) и device/install-system.sh.
# При живой связке Nura повторы безвредны. От root.
set -eu
B=$(dirname "$0")
rm -f /etc/udev/rules.d/50-naomi-udmabuf.rules   # прежнее имя: шло раньше системного правила и перебивалось
install -D -m 644 "$B/51-naomi-udmabuf.rules" /etc/udev/rules.d/51-naomi-udmabuf.rules
install -D -m 644 "$B/90-naomi-iio-proximity.rules" /etc/udev/rules.d/90-naomi-iio-proximity.rules
install -D -m 644 "$B/naomi-run-lock.conf" /etc/tmpfiles.d/naomi-run-lock.conf
install -D -m 644 "$B/90-naomi-iio-stop.conf" /etc/systemd/system/iio-sensor-proxy.service.d/90-naomi-stop.conf
install -D -m 644 "$B/90-naomi-modem-suspend.conf" /etc/systemd/system/ModemManager.service.d/90-naomi-suspend.conf
install -D -m 644 "$B/90-naomi-network.conf" /etc/NetworkManager/conf.d/90-naomi-network.conf
# база частот Wi-Fi в загрузочном образе: должна лечь ДО удаления связки (удаление пересобирает образ)
install -D -m 644 "$B/10-naomi-regdb.files" /etc/mkinitfs/files/10-naomi-regdb.files
# эти два — только если нет файла Nura: повтор загрузил бы модули звука дважды
[ -e /etc/pulse/default.pa.d/postmarketos.pa ] || install -D -m 644 "$B/naomi.pa" /etc/pulse/default.pa.d/naomi.pa
[ -e /etc/environment ] || printf 'ENV=/etc/profile\n' > /etc/environment
