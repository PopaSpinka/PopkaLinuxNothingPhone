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
- Приложения GNOME (терминал, файлы, Firefox, калькулятор и другие) — оставлены как тестовые
  программы для своего композитора. Удаляются отдельно, когда не нужны.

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
