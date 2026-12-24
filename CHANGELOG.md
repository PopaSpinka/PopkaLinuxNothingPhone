# Changelog

## v0.8.0 — December 24, 2026

**The desktop.** The phone now shows a separate desktop on a monitor: a menu bar, windows, a mouse and a keyboard,
while the phone's own screen keeps working. This phone has no video output over the cable in hardware, so the
desktop is drawn off-screen, compressed by the phone's hardware encoder (HEVC) and sent over Wi-Fi or the USB cable
to a Raspberry Pi 5 plugged into the monitor. It runs at 75 frames per second on a 2560 × 1440 monitor.
How it works and every measurement: [docs/DESKTOP.md](docs/DESKTOP.md) (in Russian). Needs the `r117` kernel
attached to this release.

Only the phone side is in this repository. The receiver for the Raspberry Pi is a separate project,
[PopkaDisplay](https://github.com/PopaSpinka/PopkaDisplay); its part for this phone is not published yet.

- **Desktop**: ported from my previous phone — the desktop scene with a menu bar, the browser with tabs and
  bookmarks, Files, Preview (pictures, text, PDF, video), Terminal, desktop Settings and a system monitor.
  Games and Android apps are not ported.
- **Desktop**: everything on it is in Russian and English, like the rest of the shell.
- **Desktop**: video in the browser and in Preview is decoded by the phone's video hardware while the same
  hardware encodes the desktop. Seeking in Preview stays on the hardware decoder.
- **Desktop**: the browser window changes its look ("to panel" and back, full desktop) without garbage frames:
  the previous page picture is held, stretched to the new place, until the page has really redrawn.
- **Desktop**: over the cable the picture, the frame tick and the mouse position take a direct path; if the cable
  goes away the receiver switches to Wi-Fi within about a third of a second.
- **Kernel**: seeking no longer crashes the video decoder's firmware, and a video in the browser now reaches its
  end instead of stopping a few frames short (patches `0031`–`0033`).
- **Network**: internet over the USB cable. When the computer on the other end of the cable shares its connection
  (a Raspberry Pi dock set up as a router), the phone checks that the internet really answers through the cable and
  then uses it instead of Wi-Fi; if it stops answering, the phone goes back to Wi-Fi within a minute. Wi-Fi stays on
  as the fallback. The switch is in Settings → Network → "Internet over cable".
- **Battery**: the phone no longer runs down while plugged into a computer's USB port. The charging firmware
  only took 0.1 A from such a port; the charge service now raises the input limit to 0.5 A once the computer has
  recognised the phone, and to 0.9 A if the battery is still draining.
- **Opening an app**: an app now opens out of its icon on the home screen — it spreads from the icon in a growing
  circle with a soft edge, while the home screen fades and blurs behind it. Before, it slid in from the side.
- **Back gesture**: swiping in from the left edge to leave an app now has the same effect as the home gesture —
  the app fades, shrinks slightly and blurs — but moves to the right, following your finger, instead of up.
  This applies to every app.
- **Home screen**: the dot clock no longer stalls the interface for about 50 ms once a minute. The clock and the
  weather icons were one drawing that was redone in full every minute; now only the clock digits are redrawn.
- **Desktop**: dragging a window on the external monitor is now steady at the monitor's 75 Hz: about one replaced
  frame in four minutes instead of several per second. The video encoder no longer produces an oversized frame every
  few frames (it now keeps a fixed quality level instead of chasing near-lossless on easy frames), JavaScript
  memory cleanup waits until motion stops, the CPU frequency floor is held while the desktop is moving, a
  dragged window snaps to whole pixels of the frame, handling a mouse step no longer gets slower the longer you
  drag, and the threads a desktop frame passes through no longer wait in the common CPU queue. The default desktop sharpness is now three quarters of the
  monitor width (2048 × 1152 on a 2560 × 1440 monitor); full width is still available in Settings → Display.
- **Desktop**: the streaming thread no longer waits behind a busy browser page (it asks the scheduler for a short
  time slice), and the battery icon stops polling while a window is being dragged.
- **Shell**: the shell no longer gets killed and restarted while the phone screen is off and something still
  draws (seen with the desktop on a monitor). After a refused frame Qt kept appending to the same display request;
  it grew until one submission took 40–100 ms of uninterrupted work in the real-time render thread and the kernel
  killed the process. The request is now trimmed after a refusal, and the "drop priority" safety net works.
- **Desktop**: waking the phone screen no longer freezes the desktop on the monitor for a quarter of a second —
  the panel is now switched on from its own thread.
- **Desktop**: a window dragged with the viewer's mouse no longer moves in jerks. Mouse positions arriving over
  SSH were held back for up to 40 ms and delivered three at a time; the stream service now acknowledges them at
  once, and over a cable it also accepts the mouse position on the direct path, just ahead of the frame tick.
- **Kernel**: the hardware video encoder has a low-latency setting (one stage per frame), off by default.
  With it a 2048×1152 HEVC frame at 75 fps is encoded in about 9 ms instead of 12.
- **Kernel**: networking over the USB cable no longer stalls after a large burst of data. Before, the last few
  kilobytes of a burst could stay unsent for a second or more until other traffic pushed them out.
- **Kernel**: the phone's video decoder no longer crashes when a video is closed. Before, switching between videos
  in the browser crashed the decoder firmware; after a few crashes it stayed dead until a reboot, and
  videos took about 2 seconds longer to start and were decoded by the CPU. Videos now start in about 1.5 seconds.

## v0.7.0 — December 8, 2026

**Video decoded by the phone's video hardware.** The browser engine now decodes video with the phone's hardware
decoder, so YouTube plays at 1080p by default with little CPU load.

To update a phone that runs v0.6.1: update the repository, `tools/phone build`, `tools/phone install`, then put the
two attached `qt6-qtwebengine-…-6.140.0-r113.apk` packages into `images/webengine/` and run
`tools/webengine install`. The kernel and libcamera packages are the same as in v0.6.0 and v0.6.1.

- **Browser engine `r113`** (`docs/WEB.md`, Russian): video is decoded by the phone's video hardware (V4L2). Tested
  with YouTube's VP9: 1080p60 takes about 11 % of the CPU, down from about 20 % for 720p60 H.264 in software, with 1
  dropped frame in 1758. The hardware also takes H.264 (not measured separately). YouTube is offered VP9 instead of
  AV1, which the hardware cannot decode. AC-3/E-AC-3 audio is now reported as supported (not tested with a real
  file). HEVC is not supported yet: Chromium 140 has no HEVC path for this kind of
  decoder. Set `NAOMI_WEB_HWVIDEO=0` to go back to software decoding.
- YouTube in the browser starts at 1080p (or the best quality below it) instead of the size-based
  choice of the player.
- Home screen: apps are laid out four per row; a fifth would start a second row above the first.

## v0.6.1 — December 7, 2026

**The browser engine is rebuilt for Qt 6.12.1, and the Update button no longer breaks on a new Qt.** Nura moved to
Qt 6.12.1 on the day of v0.6.0, and the engine attached to that release was built for 6.12.0. The attached
`qt6-qtwebengine-6.140.0-r112` is built for 6.12.1 and tested on my phone: scrolling is as smooth as before. The
kernel and libcamera packages are the same as in v0.6.0.

To update a phone that runs v0.6.0: update the repository, `tools/phone build`, `tools/phone install`, then
install the system updates with the button (Settings → System → Updates) and reboot. After that follow the "Новый
Qt" section of `docs/UPDATE.md` with the attached engine in `images/webengine/` (skip its first step, the build).

- System updates: Qt is no longer installed by the Update button. Like the kernel, a new Qt needs the browser
  engine and the shell rebuilt on the Mac, so the button updates everything else and the screen shows a
  "Qt · build on mac" row. The steps are in `docs/UPDATE.md`, section "Новый Qt" (Russian).
- Before the fix the update script tried to rebuild the shell on the phone after a Qt update, but the phone has
  had no compilers since v0.6.0, so the update would have ended in an error with the new Qt already installed.
- `tools/webengine build` keeps the previous packages and also saves the `-dev` package the twin needs.
- `docs/WEB.md` says how much memory the engine build needs after a Qt change and what to do about it.
- Home screen: the app list is now a row of four round buttons with dot-matrix icons and labels in the weather
  widget's monospace font; the weather widget is slightly larger so the hourly row has equal margins on both sides.

## v0.6.0 — December 7, 2026

**The phone now runs a system of its own size, and the install guide is rewritten for it.** Nura installs about
1240 packages with the Phosh shell and the GNOME apps. This shell needs about 600 of them. Everything else is
gone from my phone, the compilers too, and one command does the same on a freshly flashed phone. Also new since
v0.5.0: a dot-matrix clock with the weather on the home screen, and my PopkaWatch watches talk to the phone.

To get it on a phone that already runs an earlier release: update the repository, then `tools/phone slim check`
to see what would go and `tools/phone slim` to do it (it asks for the sudo password and a confirmation), reboot,
`tools/twin make`, `tools/phone build`, `tools/phone install`, `tools/phone run`. After `slim` the phone no longer
answers to the name `nothing.local`; use its address (`docs/INSTALL.en.md`, step 6). A new install: follow
`docs/INSTALL.en.md` from the top. The attached packages are the same as in v0.5.0: kernel `7.2.9-r110`, four
libcamera packages `99990.8.0-r110`, two browser engine packages `qt6-qtwebengine` r111. The engine is built for
Qt 6.12.0; the Nura repository has Qt 6.12.1 since December 7, and the engine is not tested with it
(`docs/INSTALL.en.md`, step 9).

The system:

- **`tools/phone slim`** turns a fresh Nura with Phosh into this system. The phone's package list becomes
  `device/base/world` and nothing else: Phosh, the GNOME apps, Firefox, Flatpak, CUPS, PipeWire, tuned, Avahi and
  the Nura bundle `postmarketos-base-ui` go. The settings that came with that bundle (Wi-Fi with a stable address,
  the camera memory rule, sensors, the Wi-Fi frequency table in the boot image) are now files in `device/base/`.
  On my phone: 1279 packages → 603, the system 6.1 GB → 1.6 GB, memory after boot 570 MB → 424 MB, system
  services 35 → 29, packages waiting in the updater 159 → 67. Scrolling is as smooth as before (2–3 dropped
  frames in about 5690).
- **The shell is built on the computer, not on the phone** (`tools/twin`). The "twin" is a copy of the phone's
  system files plus the compilers, inside the same Lima virtual machine that builds the image. A full build takes
  41 seconds, one changed file reaches the phone in 10–12 seconds. `tools/phone build` uses the twin by itself
  and refuses to build if the twin's package versions differ from the phone's. This needs a Mac with an Apple
  chip; on another computer `tools/phone build` still builds on the phone (`docs/INSTALL.en.md`, step 8).
- `tools/libcamera install` and `tools/webengine install` put only the runtime packages on the phone. The
  `-dev` packages stay on the computer for the twin.
- Tested: on my phone, step by step, with a reboot after each step. The single command was run in a virtual
  machine on a copy of the original Nura image and gave the same 603 packages; the shell then built from scratch
  there against Qt 6.12.1. Not tested: a from-zero install on a second phone. Not tested after the cleanup:
  Bluetooth headphones, internet sharing, the proximity sensor.
- No calls or SMS for now: the Nura apps for them are removed, mine are not written yet.

The shell:

- Settings → Watch: the phone talks to PopkaWatch watches over Bluetooth LE, like the iPhone app — it waits for
  the watch's visits, sends the time and the weather, shows the watch's battery, pairs and unpairs
  (`docs/WATCH.md`). One phone per watch at a time.
- Settings home is shorter: Desktop and Browser moved into System, and About phone is now part of System. System
  opens scrolled to its buttons; the phone details are above.
- The screen fades out to black when it turns off and fades in when it turns on. It no longer flashes the screen you
  locked it on before showing home.
- Settings → Themes: a brightness slider for the home wallpaper (20–100 %). The "blur when going home" effect now
  blurs the wallpaper too, not only the buttons. The home buttons sit lower, as far from the bottom as from the left.
- The swipe home no longer stalls and then jumps at the start when "blur when going home" is on: the blur layers
  are prepared when the finger touches the bottom edge, not in the first frame of the swipe.
- Home screen: a big dot-matrix clock and the weather under the camera strip, in the Nothing style — now, feels
  like, today's high and low, and the next six hours with icons and the chance of rain. At night the icon is the
  moon in its real phase, behind clouds when it is cloudy. The camera strip shows the date and the place instead of
  the time. Settings → System → Weather: type a ZIP code or a city and pick a place from the list. Weather data:
  Open-Meteo; US ZIP code points: Zippopotam.us.

## v0.5.0 — December 7, 2026

**The hardware video encoder works on a mainline kernel, and the phone records video.** On this phone
the mainline driver's encoder was unusable: the first frame given to it rebooted the whole phone. The cause is
found and fixed, and the fix is in this release as plain kernel patches and a
ready kernel package, so you can put it on your own phone. The camera got a Photo | Video switch, the gallery
plays what you record, and everything in the camera since v0.4.0 (autofocus, exposure, start-up) is here too.

To get it: install the attached kernel package `7.2.9-r110` (`docs/INSTALL.en.md`, step 8) and reboot; install
the four attached libcamera packages `99990.8.0-r110` (`tools/libcamera install`); add the `ffmpeg-dev` package
on the phone; then update the shell (`tools/phone build`, `tools/phone install`). The encoder firmware
(`vpu20_1v.mbn`) is not in this repository: it already comes with the system, in the `firmware-nothing-spacewar`
package. The browser engine packages (`qt6-qtwebengine` r111) are attached again, unchanged since v0.3.0.

How the encoder was brought up (`docs/CAMERA.md`, «Видео: что возможно», and `docs/KERNEL.md`):

- **The reboot.** Guessing did not help, so I booted the phone's stock Android kernel once (kernel only, Android
  itself never ran), recorded every message it sends to the video firmware and compared with ours
  (`docs/DIAG.md`). The difference: the firmware reads one of the encoder's service buffers through a *protected*
  memory stream. Our driver allocated it as ordinary memory, and the hypervisor reset the phone 1–5 ms after the
  first frame. Patches `0023` (memory protection unit), `0024` (`iris` driver) and `0025` (device tree) do what
  Android does. `0020` clears a message that went to the firmware with garbage in two fields; `0022` carries
  four encoder-related differences from the 7.4 `iris` driver; `0028` marks the video block `dma-coherent`.
- **A black band** 16 pixels wide at the right and bottom: the driver told the firmware the padded buffer size
  instead of the picture size. Patch `0026`.
- **Files ten to thirty times too big.** The target bitrate was ignored whatever was set. Cause: the driver
  passed frame times in nanoseconds, the firmware paces its rate control by them and expects microseconds (the
  Android trace shows a step of 33333 between frames). Patch `0027`. After it a 4 Mbit/s request gives 4.99, and
  16 gives 13.5.

Measured on the phone:

| Recording in the camera (7.4 s clips, no frames dropped) | Size | Frames per second | Bitrate |
|---|---|---|---|
| Main (IMX766) | 1392 × 1840 | 23.2 | 14.5 Mbit/s |
| Ultra-wide (S5KJN1) | 1536 × 2032 | 29.7 | 15.8 Mbit/s |
| Front (IMX471) | 1728 × 2288 | 24.2 | 15.0 Mbit/s |

| Encoder alone, fed as fast as it takes (`tools/enc-probe.c -R`) | Codec | Frames per second |
|---|---|---|
| 1920 × 1080 | H.264 | 108 |
| 2560 × 1440 | H.264 | 70 |
| 2880 × 1620 | H.264 | 57 |
| 3200 × 1800 | H.264 | 47.5 |
| 3840 × 2160 | H.264 | 34.5 |
| 3840 × 2160 | HEVC | 35.7 |

So the encoder handles about 270–290 million pixels per second whatever the codec: **1440p is its ceiling at
60 frames per second, 4K fits at 30.** The driver advertises 4K at up to 65 frames per second; that number is
not reached in practice.

Known problems: video has no sound (microphones do not work yet); the gallery decodes video on the processor,
not with the hardware decoder; the camera records at the sensors' current 23–30 frames per second, there is no
60 fps sensor mode yet; recordings longer than 13 seconds, heat and battery use while recording were not
measured; the recording was checked by scripted taps on the real phone and by looking at the frames, not yet by
hand in everyday use; the encoder probe hangs at 1 Mbit/s with real-time timestamps (cause not found).


- **Video recording.** The camera has a Photo | Video switch; in video mode the shutter turns red and starts and
  stops a recording. All three cameras record: H.264 by the phone's hardware encoder into MP4, about 15 Mbit/s,
  portrait, roughly 1400–1700 pixels wide at the sensor's own 23–30 frames per second. No sound yet. The gallery
  shows videos with a play mark, plays and pauses them and has a seek bar. Two kernel fixes made the encoder usable
  (patches `0026`, `0027`): it no longer adds a black band at the right and bottom edges, and it now obeys the
  target bitrate — the driver gave the firmware frame times in nanoseconds where microseconds were expected, so
  files came out ten to thirty times too big.
- **Delete a photo from the viewer.** A trash button in the bottom right corner of the full-screen view erases the
  file from the phone at once, with no confirmation and no recycle bin. The next photo takes its place.
- **Calmer autofocus that does not get stuck.** The ultra-wide camera kept refocusing, and sometimes stayed
  blurred whatever it was pointed at. Measured causes: the sharpness figure barely told sharp from blurred (1.4
  times, most of it sensor noise), any change of it restarted a sweep from the blurred far end, and a blurred
  scene that happened to measure like the previous sharp one never triggered a search. Now (own libcamera patch
  `0110`, packages `99990.8.0-r110`) sharpness is measured by squared differences (8 times between sharp and
  blurred), a changed scene is also recognised by how light is spread over the frame, and continuous autofocus
  no longer sweeps: it probes with a tiny lens step to each side, climbs towards the sharper one, and falls back
  to infinity when nothing is in focus. Tap to focus used to start measuring before the lens had moved and
  could park it at the far end; fixed. The main camera's lens actuator turned out to creep for about a second after
  a jump; autofocus now probes once more when it has arrived.
- **The camera opens without flashes and hunting.** Every time a camera started, the picture flashed dark and
  bright, the colour drifted for a couple of seconds and the lens swept through its range. One cause behind all of
  it: each start began from scratch. Auto-exposure wrote made-up defaults into the sensor (which still held the
  right settings from last time), the very first frame was processed without gamma, white balance crept from
  neutral, and autofocus sent the lens to the far end before scanning. Now the camera carries on from where it was
  closed (own libcamera patch `0109`, packages `99990.8.0-r108`): reopening or switching cameras gives a steady
  picture from the first frame, and the lens only moves when the scene has changed. If the light changed a lot
  while the camera was closed, brightness now rises in measured steps instead of overshooting.
- **Camera brightness no longer swings.** The main camera's exposure kept jumping up and down. Four causes,
  all measured on the phone: wrong gain formula for the IMX766 sensor, sensor settings written at random moments
  (now at the end of every frame), a stale sensor mode in the software ISP, and auto-exposure running four times
  slower than intended (own libcamera patch `0108`, packages `99990.8.0-r105`). Brightness now settles and stays;
  it follows a brighter scene in about 0.4 s. All three cameras benefit.
- **Autofocus finds focus.** Measured how sharpness changes across the lens travel of the ultra-wide and main
  cameras and rewrote the contrast autofocus to match (own libcamera patch `0107`, packages `99990.8.0-r104`): it
  looks at the middle of the frame, uses only fresh measurements, scans from infinity towards close-up and settles
  on the peak in about 0.7 s on the ultra-wide (before: up to 6 s, often missing). With nothing to focus on it
  rests at infinity. Manual lens position, which never reached the lens before, now works.
- **Tap to focus.** Tap the viewfinder and the camera focuses there and stays there; tap elsewhere to refocus. A
  frame shows the spot: white while searching, accent colour when in focus, red when there is nothing to focus on.
- **The screen stays on while the camera is open.** The power button still turns it off.
- **Fullscreen video in the browser turns with the phone.** Hold the phone sideways while a video plays full
  screen and the video turns to landscape; the status bar hides while a video is full screen.
- The sensor service no longer stays dead after a crash, and the phone service no longer triggers that crash by releasing
  and claiming the accelerometer in quick succession. Auto-brightness and motion wake-up keep working.
- **Bluetooth headphones play.** Headphones that connect over Bluetooth LE only (Soundcore AeroFit 2 does this)
  now get their music channel (A2DP) connected automatically a few seconds later; before, the sound stayed in the
  speakers. Checked after taking the earbuds out of the case.
- **Volume buttons work with the screen off** while something is playing. When nothing plays, they do nothing, so
  presses in a pocket change nothing.
- **The volume buttons take a photo** while the camera is open (either button; holding one takes a single
  photo). Elsewhere they still change the volume.
- **Camera brightness changes smoothly.** The picture no longer brightens and darkens in visible steps: each
  exposure correction is spread over the frames between two light measurements (own libcamera patch `0106`,
  packages `99990.8.0-r102`).
- Headphones no longer switch to the low-quality headset mode by themselves when an app opens the microphone.

## v0.4.0 — December 6, 2026

Hardware. The Glyph lights on the back, the built-in speakers, the vibration motor and networking over the USB
cable all work now. Everything comes with one kernel package, `7.2.9-r109`.

To get everything, install the attached kernel package `7.2.9-r109` (`docs/INSTALL.en.md`, step 8), reboot, then
update the shell and its services (`tools/phone build`, `tools/phone install`): the Glyph page, the speaker output
and the vibration rule live there. The browser engine packages (`qt6-qtwebengine` r111) and the four libcamera
packages are attached again, unchanged since v0.3.0.

Known problems: Glyphs are controlled by hand in Settings only, they do not react to calls or notifications yet;
microphones and calls still do not work, and sound goes only to the speakers (no route for wired headphones yet); USB networking was tested with a Mac only (not with
Linux or Windows), and USB flash drives through an OTG adapter were not tested.

- **Glyphs.** Settings → Glyphs turns on and dims each of the four main white Glyphs and each of the eight
  segments of the lower strip, plus the small red recording light under the upper diagonal strip. The kernel
  gets the open AW21018 LED driver and a frame format with separate brightness per zone; channel numbers come
  from Nothing's own open-source driver (`docs/GLYPH.md`). The lights go out when you leave the page or the
  screen turns off.
- **Sound from the speakers.** Music and other app audio plays through the built-in stereo speakers (top and
  bottom). The kernel gives the two TFA9873 amplifiers separate channels, and the shell's sound service gets its
  own speaker output (`naomi.speaker`, 48 kHz stereo). Settings → Sound controls volume and mute
  (`docs/HARDWARE.md`, «Звук из приложений»).
- **Vibration.** The vibration motor (PM8350B haptics) works through the standard `feedbackd` service, so apps
  can ask for haptic feedback. The kernel gets the Qualcomm SPMI haptics driver and the motor's parameters
  (`docs/HARDWARE.md`, «Вибромотор»).
- **Networking over the USB cable.** Plug the phone into a computer and it shows up as a network card: SSH to
  the phone over the cable, about 300 Mbit/s each way with a 2 ms ping, against 100–230 Mbit/s and a jumpy ping
  over 5 GHz Wi-Fi. It survives reboots and replugging. The cause of the old failure: the link worked for the
  first seconds of boot, then the charger firmware (ADSP) started and the USB controller never recovered. Our
  kernel patch now restarts the USB block when the cable has power but the computer has not finished connecting
  (`docs/HARDWARE.md`, «Сеть по кабелю»; `device/kernel/0019-…`). A handy way in when Wi-Fi is down.
- Kernel package `7.2.9-r109`: patches `0010`–`0019` (Glyph, stereo amplifiers, vibration, USB) on top of the
  battery, camera and 5 GHz Wi-Fi patches from earlier releases (`docs/KERNEL.md`).

## v0.3.0 — December 3, 2026

Browser. The phone gets its own browser on Qt WebEngine (Chromium) with mobile sites, downloads, an optional ad
blocker and scrolling at 120 Hz, and the whole shell got smoother along the way. Wi-Fi now works on 5 GHz.

To get everything, install the attached packages in this order (`docs/INSTALL.en.md`, step 8): the kernel
package `7.2.9-r104` (it carries the 5 GHz fix; `r103` from earlier releases does not), reboot, then the two
`qt6-qtwebengine` packages (`tools/webengine install`). Without our engine build the browser still works, but
draws at 60 Hz and scrolls in jerks. The four libcamera packages are attached again, unchanged since v0.2.0.

Known problems: when a finger catches a page that is still gliding, the page stands for 20–75 ms before it
follows the finger; at very high scroll speed images may look striped (cause not found); no Netflix (no DRM);
the large-blocks memory setting has not been watched over long uptimes. The kernel package `r104` is built from
the same recipe as the `r103` running on the author's phone; only the number differs.


- **Browser** on the home screen: our own browser on Qt WebEngine (Chromium). Sites get their mobile versions,
  the address bar sits at the bottom, the shell keyboard types addresses and searches (DuckDuckGo), a swipe from the
  left edge goes back. YouTube plays. Needs `qt6-qtwebengine-dev` to build (`docs/WEB.md`). No Netflix yet.
- **Browser draws at 120 Hz.** Qt WebEngine never told Chromium the display's refresh rate, so pages ran at 60
  frames per second. Our build of `qt6-qtwebengine` (one small patch, `device/webengine/`, built and installed
  with `tools/webengine`) passes the rate and keeps the frame clock in step with the window: a test page went from
  60.0 to about 117 frames per second. The package is pinned; a system update with a new Qt needs a rebuild.
- **Scrolling in the browser no longer judders while frames are on time.** Frames arrived every 8.35 ms, but
  the page moved by uneven steps. Two causes. The engine's frame clock was re-phased in jumps (and the panel runs
  at about 119.75 Hz, not 120), which shook a flung page; and the time of each touch never reached the page: Qt
  Quick held touches back until its next frame, Qt Wayland stamped them with the time of forwarding, and Qt
  dropped the kernel's time when reading the touchscreen. Now touches go out at once with the kernel's time, the
  shell measures the real refresh rate and publishes the display's real vsync, and the engine follows it. On a
  ruler test page: jerks after a fling went from 8–12 per 100 frames to 0.6–2, under the finger from about 50 to
  3–5 (`docs/SMOOTH.md`, section 8). Needs the second version of our engine patch (`qt6-qtwebengine` r105).
- **The shell no longer waits 2 ms before every frame.** Qt delays each window update "in case more arrives"
  (5 ms, scaled to 2 ms at 120 Hz); from a program handing over its frame to the shell starting its own took
  2.3 ms, now 0.2 ms (`QT_QPA_UPDATE_IDLE_TIME=0` in the shell's service). On a heavy real site jerks after a
  fling went from about 6–8 per 100 frames to 4–6; the rest is not fixed yet (`docs/SMOOTH.md`, section 9).
- Shell: frames for app windows now start on the display tick and the UI thread no longer waits for the display —
  touches reach apps in 0.4 ms instead of 2–3 ms; browser scrolling after a fling is about three times smoother.
- Browser: finished page frames are queued one per display tick (engine switch on by default).
- **Browser: scrolling under the finger through new content is smoother.** Two causes found. The engine built the
  mip chain of every new image on the CPU, on the thread that presents frames, in one uninterruptible command
  (10–28 ms per image); our engine patch `0004-gpu-mips.patch` (package r110) lets the GPU build it. And the main
  threads of the shell and the browser, which pass touches on, were pushed back by the browser's boosted threads;
  they now run ahead of them. On a heavy news site, scrolling down: 18–20 jerks per 100 frames under the finger
  instead of 27–32, the engine drops 1.3–1.7 % of frames instead of 2.5–4.1 % (`docs/SMOOTH.md`, section 14).
- **Browser: new content no longer stalls frame output.** The kernel built every new GPU buffer out of 4 KB pages
  at the moment a frame was submitted (15–50 ms with the finished frame waiting). The phone service now lets the
  kernel use large blocks for shared memory (`transparent_hugepage/shmem_enabled=within_size`): frame-output
  stalls on a heavy site dropped from about 200 ms to 55 ms per five flings, jerks under the finger from 19–21 to
  15 per 100 frames (`docs/SMOOTH.md`, section 15). Opt out with an empty `/etc/naomi/no-big-pages`.
- Browser: a five-second housekeeping scan of the process list no longer runs on the main thread (it paused touch
  and frames for 20–40 ms every five seconds while scrolling).
- New diagnostic `tools/phone hand`: records while a person scrolls and lists picture freezes with the engine thread
  that was busy.
- Engine package r111: one more experimental switch (`QTWEBENGINE_END_FENCE=flush`), off; it did not help.
- New diagnostics: `device/naomi-perfnames` (CPU profile of the engine with function names, from the new
  `qt6-qtwebengine-syms` side package) and `device/naomi-jerks` (what stood still at each jerk); `naomi-eye` can
  scroll downward only (`NAOMI_EYE_DOWN=1`).
- Engine package r108: three more experimental switches (GPU memory purge delay, kept frame texture, raster tile
  size), all off; measured, none of them reduced scroll jerks.
- Engine package r107: trace marks inside the frame hand-over and three experimental switches, all off; behaves
  as r105. `tools/phone ktrace` now also records the GPU queue (`naomi-ktrace gpu`).
- **Diagnostics** (`docs/DIAG.md`): `tools/phone eye` reads a ruler page off the screen frame by frame and counts
  what the eye sees — repeated frames, double steps, uneven steps; `tools/phone webtrace` records the browser
  engine from inside; `tools/phone ktrace` records the kernel's scheduling (who held the CPU, who waited, and
  which thread worked longer than usual before a late frame). `tools/phone eye -s` measures any real page, not
  only the ruler.
- **Single dropped frames are mostly gone.** The panel takes 7.75 ms of each 8.35 ms period to receive a frame,
  which leaves about a millisecond to hand over the next one; a late hand-over cost a whole extra period. Now the
  CPU cores stay out of deep sleep while frames are moving, the two shell threads on that path get priority, and
  the hand-over to the kernel runs in the shell's own thread (`shell/kmsflip`). A shell-wide run went from 108
  dropped frames in 12,499 to 23 in 13,917; a hard fling in the browser from 60 in 751 to 5 in 846. No clock
  speeds were raised. `tools/phone frames` shows which stage drops a frame (`docs/SMOOTH.md`, section 7).
- **Browser: file picker, screen stays on for video, sites in your language.** A site asking for a file gets the
  browser's own picker (Photos, Downloads, Storage, thumbnails) instead of a desktop dialog that left the browser
  stuck on its splash; the shell now also keeps an app's first window when it opens a second one. The screen no
  longer turns off while a video is playing. Sites get the shell's language (Russian or English) instead of
  always English.
- **Browser: phone-sized lists and dialogs, PDF, download notice, copy buttons.** A site's drop-down list opens as a
  sheet with large rows; `alert`, `confirm` and `prompt` use the browser's own sheet instead of a grey desktop
  window. PDF files open in the page. A download shows a notice above the bar (progress, cancel, done). "Copy"
  buttons on sites work; the newer clipboard API asks you first, since it also lets the site read the clipboard.
- **Browser: Downloads, dark theme for sites, a complete phone identity.** A Downloads button appears in the bar
  once something is saved: tap a file to open it in the browser, press and hold to delete. Sites are told the
  system is dark, so those with a dark theme use it. Client hints, `navigator.platform` and pointer media queries
  now say "Android phone with a touch screen", matching the user agent.
- **Settings → Browser: block ads and trackers.** Off by default. Turning it on downloads EasyList, EasyPrivacy
  and RU AdList and keeps the whole-domain rules (about 104,000 addresses); the list refreshes weekly. The browser
  picks the switch up at once; reload the page. Ads a site serves from its own address are not removed.
- **Apps stop drawing while the screen is off.** A windowed app kept sending frames to a blanked screen; after
  wake-up the output could get stuck at 4–5 frames per second until the shell restarted.
- **Apps in their own window now draw on the GPU.** The shell answered apps with an old protocol version that does
  not say which GPU to use, so Mesa silently fell back to drawing on the CPU. The browser was the first to show it:
  pages scrolled in jerks. One key in the shell service fixes it; CPU time for the same scroll of a news site went
  from 44–48 s to 9–10 s (`docs/SMOOTH.md`).
- **Wi-Fi on 5 GHz** works. The kernel loaded a generic radio calibration, so the access point could not hear the
  phone on 5 GHz and it always fell back to 2.4 GHz. Kernel patch `0009` names the phone's own calibration, which
  the system already ships. Measured download speed went from 50–65 to 325–440 Mbit/s. Needs the new kernel package.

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
