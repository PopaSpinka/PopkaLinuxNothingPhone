# Система на телефоне (PopkaLinuxNothingPhone)

Версии базовой системы зафиксированы после первого обновления 2 декабря 2026. Ядро обновлено 6 декабря.

## Что это за дистрибутив

**Nura** — это postmarketOS, переименованный в сентябре 2026. База — Alpine Linux (musl вместо glibc,
пакетный менеджер `apk`). Канал — `edge` (скользящий релиз, свежие пакеты, иногда ломается).

Почему Nura: это единственный дистрибутив, где для `spacewar` есть поддерживаемые пакеты устройства,
ядра и прошивок. Для Mobian, Fedora, Arch готовой поддержки не нашли.

Пакеты устройства (в `pmaports`, ветка `main`):

- `device/testing/device-nothing-spacewar` — настройки устройства;
- `device/community/linux-postmarketos-qcom-sc7280` — ядро;
- `device/testing/firmware-nothing-spacewar` — закрытые прошивки чипов из Nothing OS 3.2.

Категория порта — `testing`: готовых образов нет, собираем сами.

## Версии

| | |
|---|---|
| Ядро | `7.2.9-r109`, своя сборка с управлением Glyph, стереоканалами динамиков и драйвером вибромотора. Установлено и закреплено 6 декабря 2026. [KERNEL.md](KERNEL.md) |
| systemd | 263_rc1 (с 2 декабря 2026; до того 262.2) |
| Qt в репозитории | 6.12.0 (оболочка LinuxPhone писалась под 6.10) |
| Звуковой сервер | PulseAudio |
| Сеть | NetworkManager + wpa_supplicant 2.12.1; устройство Wi-Fi — `wld0` |
| Модем | ModemManager |
| Пользователь | задаётся при сборке образа (`pmbootstrap config user`), uid 10000, есть `sudo` |
| Память / диск | 11 ГБ ОЗУ, корень 219 ГБ |

## Обновление системы

Из оболочки: «Настройки» → «Система» → «Обновления» — всё, кроме ядра, с копией для возврата ([UPDATE.md](UPDATE.md)).
Ядро — только `tools/kernel` ([KERNEL.md](KERNEL.md)). Руками — `sudo apk upgrade` (без `-a`: как `-a` ведёт себя с закреплённым ядром, не проверяли).

## Оболочка: Phosh удалён

Телефон изначально собран с оболочкой Phosh (иначе Wi-Fi было не настроить: сеть по кабелю не работает).
1 декабря 2026 Phosh удалён, чтобы строить свою оболочку с чистого листа.

Ниже — как это делалось по шагам, для истории. При новой установке всё это делает одна команда `tools/phone slim`
(раздел «Одной командой» ниже).

**Важно:** Wi-Fi, звук, Bluetooth, модем и датчики в Nura числятся зависимостями пакета оболочки.
Простое `apk del postmarketos-ui-phosh` снесло бы 322 пакета вместе с сетью. Поэтому сначала
системные пакеты закреплены как самостоятельные:

```bash
sudo apk add postmarketos-base-ui postmarketos-base-ui-networkmanager postmarketos-base-ui-wifi-wpa_supplicant \
  postmarketos-base-ui-audio postmarketos-base-ui-audio-backend-pulseaudio postmarketos-base-ui-modemmanager \
  postmarketos-base-ui-qt-wayland postmarketos-base-ui-qt-tweaks postmarketos-usb-moded \
  networkmanager-cli networkmanager-wifi networkmanager-wwan networkmanager-bluetooth wpa_supplicant \
  bluez pulseaudio-bluez iio-sensor-proxy libssc avahi chrony util-linux bash iproute2 alsa-utils \
  wireless-regdb openssh udisks2
```

И только потом удалена оболочка (197 пакетов: Phosh, композитор phoc, экран входа greetd,
клавиатура stevia, настройки GNOME, порталы, Xwayland):

```bash
sudo apk del postmarketos-ui-phosh phosh-mobile-settings phosh-tour postmarketos-tweaks-setting-definitions
```

Перед любым `apk del` сначала смотреть, что уйдёт: `apk del -s <пакеты>`.

### Что осталось

- Вся системная часть: сеть, звук, модем, Bluetooth, датчики, SSH.
- Приложения GNOME оставались как тестовые программы для своего композитора; удалены 7 декабря 2026 (ниже).

## Чистка от программ Nura (этап 1, 7 декабря 2026)

Было 1279 пакетов (6,1 ГБ), стало 874 (5,2 ГБ). Сначала закреплено то, что иначе ушло бы следом, а нужно оболочке:

```bash
sudo apk add --no-network modemmanager upower
```

Потом удалено (405 пакетов вместе с зависимостями):

```bash
sudo apk del --no-network calls chatty cups decibels firefox-esr mobile-config-firefox flatpak fprintd g4music \
  gnome-calculator gnome-calendar gnome-clocks gnome-console gnome-contacts gnome-maps \
  gnome-text-editor gnome-user-share gnome-weather gvfs-full loupe lpa-gtk nautilus papers \
  rygel showtime snapshot vvmplayer kmscube lang udisks2 ttyescape
```

Вместе с ними ушли службы: CUPS, udisks2, gvfs, связка ключей GNOME, MMS и голосовая почта, hkdm, поиск по файлам.
Звонков и СМС на телефоне после этого нет — до своих программ.

Журнал systemd ограничен 150 МБ: `/etc/systemd/journald.conf.d/90-naomi-size.conf` (`SystemMaxUse=150M`).

**Откат.** На телефоне в `~/naomi-clean1/` лежат `world.before` (список закреплённых пакетов до чистки),
`packages.before`, `packages.after` и `del.log`. Вернуть программу — `sudo apk add <имя>` (нужна сеть); вернуть всё —
поставить имена из команды выше. Ядро, libcamera и движок браузера при этом не трогать (версии закреплены).

### Этап 2 (7 декабря 2026)

```bash
sudo apk del --no-network tuned-ppd          # tuned и 10 его зависимостей; 874 → 862 пакета
sudo systemctl disable --now avahi-daemon.service avahi-daemon.socket
sudo systemctl --global mask pipewire.socket pipewire-pulse.socket wireplumber.service \
  call-audio-idle-suspend-workaround.service
```

tuned на этом телефоне только ставил режим частот `schedutil`, который ядро ставит само; после удаления режим тот же.
Откат: `sudo apk add tuned-ppd`, `sudo systemctl enable --now avahi-daemon.service`, `sudo systemctl --global unmask <служба>`.
`call-audio-idle-suspend-workaround.service` (пакет `soc-qcom-pulseaudio`) вернуть, когда появятся свои звонки.

Итог двух этапов: системных служб 35 → 29, занято памяти 570 → 436 МБ, пакетов 1279 → 862 (после своей связки — 820).

### Своя связка вместо `postmarketos-base-ui` (7 декабря 2026)

В Nura сеть, звук и вход в систему числятся зависимостями пакета-списка `postmarketos-base-ui`; он же тянет
PipeWire, fwupd, chrony, haveged. Теперь список свой — `device/base/world`, а настройки, которые приходили с пакетами
связки, лежат в `device/base/` и ставятся `device/install-system.sh` (`tools/phone install`).

```bash
sudo apk add --no-network $(grep -v '^#' ~/naomi/device/base/world)
sudo install -D -m 644 ~/naomi/device/base/10-naomi-regdb.files /etc/mkinitfs/files/10-naomi-regdb.files
sudo apk del --no-network postmarketos-base-ui postmarketos-base-ui-audio \
  postmarketos-base-ui-audio-backend-pulseaudio postmarketos-base-ui-modemmanager \
  postmarketos-base-ui-networkmanager postmarketos-base-ui-qt-tweaks postmarketos-base-ui-qt-wayland \
  postmarketos-base-ui-wifi-wpa_supplicant chrony avahi
sudo sh ~/naomi/device/install-system.sh ~/naomi/build
```

Порядок важен: список базы частот Wi-Fi кладётся **до** `apk del` — удаление пересобирает загрузочный образ, и без
списка база частот в него не попадёт. Проверка: `zcat /boot/initramfs | cpio -t | grep -c regulatory` — 2.

| Файл в `device/base/` | Куда ставится | Зачем |
|---|---|---|
| `51-naomi-udmabuf.rules` | `/etc/udev/rules.d/` | память для кадров камеры — группе `video`. Номер 51: после системного `50-udev-default.rules` (тот отдаёт `kvm`) |
| `90-naomi-iio-proximity.rules` | `/etc/udev/rules.d/` | акселерометр и датчик приближения через сопроцессор |
| `90-naomi-network.conf` | `/etc/NetworkManager/conf.d/` | постоянный адрес Wi-Fi (иначе сменится IP), проверка интернета, маршруты мобильной сети |
| `90-naomi-modem-suspend.conf` | `/etc/systemd/system/ModemManager.service.d/` | ModemManager с быстрым засыпанием |
| `90-naomi-iio-stop.conf` | `/etc/systemd/system/iio-sensor-proxy.service.d/` | служба датчиков не задерживает выключение |
| `naomi-run-lock.conf` | `/etc/tmpfiles.d/` | каталог замков для `alsactl` |
| `naomi.pa` | `/etc/pulse/default.pa.d/` | приглушать музыку на звуках событий (только если нет файла Nura) |
| `10-naomi-regdb.files` | `/etc/mkinitfs/files/` | база частот Wi-Fi в загрузочном образе |

Итог: 862 → 820 пакетов. Оставлены сознательно: заставка загрузки (`postmarketos-bootsplash` — чтобы не менять состав
загрузочного образа), `dnsmasq` (раздача интернета), правила сетевого экрана Nura.

**Откат:** `sudo apk add postmarketos-base-ui postmarketos-base-ui-audio postmarketos-base-ui-audio-backend-pulseaudio
postmarketos-base-ui-modemmanager postmarketos-base-ui-networkmanager postmarketos-base-ui-qt-tweaks
postmarketos-base-ui-qt-wayland postmarketos-base-ui-wifi-wpa_supplicant` (нужна сеть), затем
`sudo rm /etc/pulse/default.pa.d/naomi.pa`. Список «до» — `~/naomi-clean1/world.before3`. Не загружается —
прошить из загрузчика прежний образ: `fastboot flash boot images/boot-before-base-2026-12-07.img`.

### Компиляторы убраны с телефона (7 декабря 2026)

Оболочка собирается на Mac в двойнике (`docs/PORT.md`, «Сборка на Mac»), поэтому компиляторы и заголовки с телефона
убраны: 820 → 603 пакета, система 5,2 → 1,6 ГБ. Части Qt, нужные оболочке при работе, закреплены в `device/base/world`.

```bash
sudo apk add --no-network $(grep -v '^#' ~/naomi/device/base/world)
sudo apk del --no-network build-base cmake samurai pkgconf eudev-dev libcamera-dev libdrm-dev libinput-dev mesa-dev \
  qt6-qtbase-dev qt6-qtbase-private-dev qt6-qtdeclarative-dev qt6-qtdeclarative-private-dev qt6-qtshadertools-dev \
  qt6-qtwayland-dev qt6-qtwayland-private-dev qt6-qtwebengine-dev wayland-dev
```

**Возврата «одной командой» нет.** В запасе пакетов телефона не хватает 21 пакета из 217, а репозиторий отдаёт уже
более новый Qt. Вернуть сборку на телефон можно после обновления системы:
`sudo apk add $(grep -v '^#' ~/naomi/device/base/build-world)` плюс наши `libcamera-dev` и `qt6-qtwebengine-dev` из
`images/`. Что было установлено — `~/naomi-clean1/removed4.txt`, `world.before4`.
Копия двойника (единственной сборочной среды) — `images/naomi-twin-2026-12-07.tar.zst`; вернуть в виртуалку:
`zstd -dc <файл> | sudo tar -C /opt/naomi-twin -xpf -`.

В `/etc/apk/world` теперь только нужное для работы: основа Nura и устройства, сеть, звук, Bluetooth, датчики, Qt и
движок, libcamera, шрифты, GStreamer, SSH и несколько утилит (`htop`, `nano`, `perf`, `rsync`, `v4l-utils`).

### Одной командой: `tools/phone slim` (7 декабря 2026)

Всё, что выше делалось по частям, для новой установки собрано в `device/base/slim.sh` (зовёт `tools/phone slim`;
[INSTALL.md](INSTALL.md), шаг 7). Порядок внутри тот же, что был найден руками:

1. сравнить `/etc/apk/world` со своим списком `device/base/world` и показать, что добавится и что уйдёт
   (`tools/phone slim check` — только это, без root и без изменений);
2. поставить настройки из `device/base/` (`files.sh`) — **до** удаления: удаление связки пересобирает загрузочный
   образ, база частот Wi-Fi должна уже лежать;
3. `apk add` — закрепить своё (сеть, звук, Qt; нужна сеть);
4. `apk del` — убрать из списка всё остальное: Phosh, программы GNOME, связку `postmarketos-base-ui`, tuned;
5. ещё раз `files.sh` (два файла ставятся, только когда файлов Nura уже нет), группы `video`, `input`, `audio`,
   `render`, службы пользователя без входа, журнал 150 МБ, запрет служб PipeWire.

Ядро, `libcamera`, `libcamera-tools` и `qt6-qtwebengine` команда не трогает, если они уже записаны в списке (с
версией или без). Списки «до» и «после» — на телефоне в `~/naomi-slim/`.

**Проверено 7 декабря 2026** в виртуалке на копии исходного образа Nura с Phosh, обновлённой до версий этого дня:
1237 пакетов → 603, имена совпали с телефоном (сначала разошёлся один: `icu-data-full` — вписан в список).
Повторный запуск ничего не меняет. На телефоне: `tools/phone slim check` показывает одно расхождение —
`icu-data-full` не записан в списке (пакет стоит как зависимость; запись добавит следующий `tools/phone slim`).
**Не проверено:** загрузка телефона после такой чистки «с нуля» — второго телефона нет; служебные действия
(`systemctl`) в виртуалке не выполнялись.

### Что вместо Phosh

Своя оболочка (`naomi-shell`) и служба железа (`naomid`) стартуют при загрузке — см. PORT.md.
От Phosh пока ничем не заменены: уведомления сторонних программ, запрос паролей администратора.

### Как вернуть Phosh

```bash
sudo apk add postmarketos-ui-phosh
```

## Известные мелочи

- `plymouth-start.service` падает при загрузке (заставка). Ни на что не влияет.
- Настройка `pmbootstrap` в виртуалке всё ещё `ui = phosh`. При пересборке образа с нуля
  получится система с Phosh; удаление надо повторить или сменить `ui`.
- Пароль пользователя сменён 1 декабря 2026 (при сборке образа задаётся временный). Сменить: `passwd`.
- Wi-Fi-подключение сохранено на уровне системы (`/etc/NetworkManager/system-connections/`),
  поднимается при загрузке без оболочки. Сети не должны быть привязаны к имени устройства (строка
  `interface-name=` в файле сети): из-за такой привязки 2 декабря 2026 после обновления пропал Wi-Fi (UPDATE.md).
  Проверить: `sudo grep interface-name /etc/NetworkManager/system-connections/*` — пусто. Снять:
  `sudo nmcli connection modify "<сеть>" connection.interface-name ""`.
- Репозитории пакетов — `/etc/apk/repositories`: Nura (`mirror.nura.eco/postmarketos`, основной и `extra-repos/systemd`)
  и Alpine edge (`main`, `community`, `testing`). Запас скачанных пакетов — `/var/cache/apk`.
