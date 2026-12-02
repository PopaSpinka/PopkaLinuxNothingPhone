# Changelog

## v0.1.1 — December 2, 2026

No code changes. The project is developed by one person: issues and pull requests are turned off, and the
README now says so. Forks are welcome.

## v0.1.0 "Start" — December 2, 2026

The first public release. The phone arrived on December 1; this is what two days of work look like.

- **Own shell** on Nura (postmarketOS) with mainline drivers, no Android layer: Qt 6 Wayland compositor,
  starts at boot, 120 Hz, touch with inertial scrolling, double tap to wake, Always-On Display.
- **Settings** with live phone data: Network (Wi-Fi, Bluetooth, modem), Display, Sound, Themes, Desktop,
  Battery, System, About phone. Two looks for the Settings home screen, three accent colors.
- **Home screen wallpaper**: pick, move and zoom with fingers.
- **Two languages**: Russian and American English, switched on the fly.
- **Battery care with a patched kernel**: the charge is held in a range (for example 45–55 % when the phone lives
  on a cable like a desktop computer), heat protection, calibration, battery health page.
- **System updates from the shell**: everything except the kernel, with a backup to roll back to.
- **`naomid` hardware service**: battery, charge control, Wi-Fi, Bluetooth, modem, ambient light.
- **Tools**: `tools/phone` (build, install, run, screenshot, touch over SSH, smoothness benchmark),
  `tools/kernel` (build and install the patched kernel).

Not working yet: sound output, calls, vibration, fingerprint, USB networking. See [docs/HARDWARE.md](docs/HARDWARE.md).
