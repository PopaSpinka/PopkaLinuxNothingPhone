# PopkaLinuxNothingPhone

**A Nothing Phone (1) running real Linux with a shell written from scratch.** No Android underneath: mainline
drivers, Nura (postmarketOS), and my own interface on top.

[Русская версия](README.ru.md) · [Install](docs/INSTALL.en.md) · [Changelog](CHANGELOG.md) ·
[YouTube](https://www.youtube.com/@PopaSpinka) · [Telegram](https://t.me/+Ekb7_o51208wNWE6)

![Always-On Display, home screen, Settings, Battery and Updates](docs/screens/hero.png)

## What this is

I am building my own Linux phone. I picked the Nothing Phone (1) because I like how it looks and because it is
a good base for a full Linux phone. The phone arrived on December 1, 2026. One day later it was running Linux
and my shell. This repository is that start, and I am not going to drop it.

The goal is a phone I can use every day, and around it my own ecosystem: **phone, watch and desktop computer,
all on Linux, all connected, all driven by my own agent.**

## Read this first

- **I am a vibe coder.** I do not understand code. Everything here is written by Claude from Anthropic
  (Opus 5.5 and Fable 5.2). I describe what I want, the AI writes it, I test it on the real phone.
  These models are what make this dream possible for me.
- **I do not vouch for the security of this system.** Do not keep anything important on a phone running it.
- **No banking apps, no Uber, no other service apps.** It is a unique system, they will never run here.
  That is fine with me: I keep a second phone (an iPhone) for banks. This phone gets its own SIM card and
  accounts with nothing valuable in them, so a break-in would not hurt.
- **It is early.** Flashing erases the phone. You do it at your own risk.

## What works today

| Works | Not yet |
|---|---|
| Own shell at boot, 120 Hz, touch, inertial scrolling | Microphone input |
| Always-On Display, double tap to wake | Calls |
| Settings with live data: network, display, sound, themes, battery, system | Fingerprint unlock |
| Wi-Fi and Bluetooth (status, lists) | Phone as a flash drive or file transfer over USB; USB flash drives and keyboards (OTG, not tested) |
| Wallpaper you move and zoom with your fingers | GPS, NFC (not tested) |
| Gallery: photo grid you pinch from 3 to 6 per row, full-screen viewer; videos play with pause and a seek bar | Sound in video; hardware video decoding in the gallery |
| Browser on Chromium (Qt WebEngine): mobile sites, 120 Hz scrolling, downloads, PDF, optional ad blocking, YouTube in 1080p by default; VP9 video is decoded by the phone's video hardware (engine `r113`) | Netflix and other DRM video; HEVC video; tabs are basic |
| Camera: photos with all three cameras (main, ultrawide, front), autofocus on the rear ones tuned to measurements of the lens travel, tap to focus; the screen stays on while the camera is open | Color calibration; tap to focus on the main camera takes about 5 s |
| **Video recording with the hardware encoder** (H.264, about 15 Mbit/s, all three cameras) — the encoder was brought up on a mainline kernel with my own patches; measured ceiling 1440p at 60 fps and 4K at 30. Needs the `r110` kernel. [How it was done](docs/CAMERA.md) | Sound in recordings; 60 fps recording (the sensors give 23–30 fps for now) |
| Manual [Glyph control](docs/GLYPH.md) in Settings, including the red recording light with the `r107` kernel and updated `naomid` | |
| [Audio playback through the built-in speakers](docs/HARDWARE.md#звук-из-приложений) with the `r108` kernel or later and updated services from `tools/phone install` | |
| [Vibration through `feedbackd`](docs/HARDWARE.md#вибромотор) with the `r109` kernel and the device rule from `tools/phone install`. Confirmed on the phone after reboot. | |
| [Networking over the USB cable](docs/HARDWARE.md#сеть-по-кабелю): SSH and about 300 Mbit/s to the computer, survives reboots and replugging. Needs the `r109` kernel | |
| Russian and English, switched on the fly | Games and Android apps from my previous project (not ported yet) |
| **[A desktop on a monitor](docs/DESKTOP.md)**: menu bar, windows, mouse and keyboard, 75 fps at 2560 × 1440, over Wi-Fi or the USB cable through a Raspberry Pi 5. Browser, Files, Preview, Terminal. Needs the `r117` kernel | The receiver for the Raspberry Pi ([PopkaDisplay](https://github.com/PopaSpinka/PopkaDisplay)): its part for this phone is not published yet |
| System updates from the shell, with rollback | |
| Home screen: a big dot-matrix clock and the weather (now, feels like, the next six hours) | |
| [PopkaWatch watches](docs/WATCH.md) over Bluetooth LE: the phone sends the time and the weather, shows the watch's battery, pairs and unpairs | |
| **A system of its own size**: about 600 packages instead of Nura's 1240 — no Phosh, no GNOME apps, no compilers on the phone. One command does it ([Install](docs/INSTALL.en.md), step 7) | |
| **Desktop-computer mode for the battery**: the phone lives on the cable and holds 45–55 % so the battery does not wear out. Done with my own patched kernel | |

Details, honestly marked as "tested" and "not tested": [docs/STATUS.md](docs/STATUS.md) and
[docs/HARDWARE.md](docs/HARDWARE.md) (in Russian).

**The desktop on a monitor** — drawn by the phone, shown through a Raspberry Pi 5 at 75 fps
([how it works](docs/DESKTOP.md)):

![Desktop on a monitor: the browser and the system monitor](docs/screens/17-desktop.jpg)

![Desktop on a monitor: Files in front of the browser](docs/screens/18-desktop-files.jpg)

<details>
<summary><b>All screens</b></summary>

![All screens of the shell](docs/screens/all-screens.png)

</details>

## Roadmap

- [x] **Desktop on a monitor.** This phone has no video output over the cable in hardware, so the desktop is
      streamed to a Raspberry Pi 5, over Wi-Fi or the USB cable: [docs/DESKTOP.md](docs/DESKTOP.md). Still to do:
      publish the receiver, port games and Android apps.
- [ ] **My watch.** ESP32-S3 watches fully supported and synced with the phone. The editor I build watch
      screens with: [PopkaStudio](https://github.com/PopaSpinka/PopkaStudio).
- [ ] **My desktop computer** in the same ecosystem, everything talking to everything.
- [ ] **My own agent** that controls all of it.
- [ ] **My own apps** for the phone.
- [ ] **Hardware support**: microphones, calls, and camera improvements.
- [ ] **Power use**: make the battery last.
- [ ] A ready-to-flash image, so nobody has to build anything.

Everything will live in this one repository and grow here.

## Install

Short version. The full step-by-step guide is in [docs/INSTALL.en.md](docs/INSTALL.en.md).

1. Update the phone to Nothing OS 3.2 and unlock the bootloader. **This erases the phone.**
2. Build the Nura image for `nothing-spacewar` with `pmbootstrap` and flash it with `fastboot`.
3. Connect the phone to Wi-Fi and log in over SSH.
4. From this repository on your computer. `slim` removes Phosh and the Nura apps and leaves only what the shell
   needs (about 600 packages instead of 1240); `twin make` prepares the build environment on the computer:
   ```bash
   tools/phone slim
   ```
   ```bash
   tools/twin make
   ```
   ```bash
   tools/phone build
   ```
   ```bash
   tools/phone install
   ```
   ```bash
   tools/phone run
   ```
5. Optional, for charge control, cameras, sound, vibration and glyphs: install the patched kernel from the
   [latest release](https://github.com/PopaSpinka/PopkaLinuxNothingPhone/releases/latest) with `tools/kernel install`,
   then libcamera and the browser engine from the same release.

I did all of this from a Mac. The docs describe exactly what I did, including what went wrong.

## How this repository is updated

Work happens privately. This public repository receives finished releases only: each release is one commit
with a checked snapshot, so there is no day-to-day commit history here. The code is not hidden, every release
contains all of it.

## Support the project

If you like the idea:

- **Star the repository.** It really helps.
- **Subscribe on YouTube:** <https://www.youtube.com/@PopaSpinka>
- **Join the Telegram group:** <https://t.me/+Ekb7_o51208wNWE6>
- **Donate** towards the AI subscription:
  [GitHub Sponsors](https://github.com/sponsors/PopaSpinka) ·
  [Buy Me a Coffee](https://buymeacoffee.com/popaspinka) ·
  [Boosty](https://boosty.to/popaspinka)

Why donations: all of this is written with an AI subscription. The $100 a month plan is not enough for me,
I run out of it. The $200 plan gives twice as much, which means the project moves at least twice as fast.
Every donation goes into that subscription and nothing else.

The project is free and has no commercial side. Take it, fork it, adapt it to your own phone.

## Contributions

I develop this project alone. Issues and pull requests are turned off, and I do not take suggestions or
patches. If you want something different, fork it and make it yours. That is exactly what the license is for.

## License

[MIT](LICENSE): do whatever you want, just keep the author's name. Fonts, kernel patches and a few
third-party headers keep their own licenses: [THIRD-PARTY.md](THIRD-PARTY.md).

Made by [PopaSpinka](https://github.com/PopaSpinka). Not affiliated with Nothing.
