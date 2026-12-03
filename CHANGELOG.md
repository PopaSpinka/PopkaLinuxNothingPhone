# Changelog

## v0.2.0 — December 2, 2026

Camera and Gallery. All three cameras of the phone take photos. To get the cameras, install the attached kernel
package first, reboot, then the four attached libcamera packages (`docs/INSTALL.en.md`, step 8).

Known problems: on the main camera exposure jumps and autofocus is unreliable; autofocus on the ultrawide hunts;
colors of the main and front cameras are not calibrated; no video, no tap to focus.

- **Camera**: a viewfinder and photo capture for the rear ultrawide (12.5 MP frames) and the front camera, with a
  button to switch between them. Photos are saved as JPEG with the capture date to `~/Pictures/Camera` and show
  up in Gallery. Needs the new kernel patch: without it no camera starts at all. See the entries below for the
  main rear camera, autofocus and color fixes.
- **Main rear camera** (Sony IMX766) works: a work-in-progress sensor driver, its device tree description and
  focus actuator are added as kernel patches `0006`–`0008`. The Camera app now starts with it; the switch button
  cycles main → ultrawide → front. Colors are not calibrated yet and there is no stabilization.
- Rear ultrawide camera: continuous autofocus. Needs two more kernel patches (lens actuator) and a patched
  libcamera build — new `tools/libcamera` builds and installs it. Exposure is steadier too: libcamera now knows
  the sensor's gain model.
- Front camera: fixed the purple/green tint. The sensor driver reported the wrong color pattern (kernel patch
  `0003`), and the camera now has a calibration file with a fixed black level.
- Page titles in Settings and Gallery sit right under the status bar instead of far below it.
- Gallery: tiles scrolling under the title get a progressive blur — sharp at the lower edge, stronger toward the
  top — instead of fading to black.
- The swipe-up-to-home gesture now works on top of a long scrolling page; before, the page scrolled instead.
- **Gallery**: photos and videos from `~/Pictures` and `~/Videos` as a grid of tiles. Pinch with two fingers to
  go from 3 to 6 tiles per row with a smooth transition; tap a tile to see the photo full screen with its date,
  swipe sideways for the next one, swipe from the left edge to go back. Videos are listed but do not play yet.
- Settings open from the home screen with the same sideways transition as a section inside Settings. On the way
  back the Settings button on the home screen stays in place.
- Buttons in Settings and the Settings button on the home screen light up when the finger is lifted, together
  with the transition, instead of the moment they are touched.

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
