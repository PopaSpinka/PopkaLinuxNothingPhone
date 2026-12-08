# Install: Nura and the shell on a Nothing Phone (1)

This is what I did on December 1–2, 2026, and the system cleanup of December 7, 2026, written down step by step.
I used a Mac with an Apple chip. On Linux you can run `pmbootstrap` directly, without the virtual machine; for
building the shell see "Another computer" in step 8.

Steps 1–5 install Nura with the Phosh shell. Steps 6–8 turn it into our system and install our shell. Step 9 adds
the kernel, camera and browser engine with my patches.

**Everything on the phone is erased. You do this at your own risk.**

What you need: a Nothing Phone (1) (model A063, code name `spacewar`), a USB cable, Wi-Fi, about 20 GB of free
disk space, `adb` and `fastboot` on your computer.

Wherever you see `<login>`, put the user name you choose for the phone in step 3.

## 1. Update Android to the latest version

Do this before flashing. Nura takes its chip firmware from Nothing OS 3.2, and the low-level firmware of the
phone stays from Android. It cannot be updated from Linux later.

- Needed: **Nothing OS 3.2, build `V3.2-260618-1045`**.
- Settings → System → System update, many times in a row (mine went 1.1 → 2.5.2 → … → 3.2). The server gives
  updates with pauses. If it says "no updates" before 3.2, wait and check again.
- Backup way if the server stops: official packages from <https://github.com/spike0en/nothing_archive>,
  installed with the dialer code `*#*#682#*#*`. I did not need it.

Check the version from the computer:

```bash
adb shell getprop ro.build.display.id
```

## 2. Turn on debugging and allow unlocking

1. Settings → About phone → tap "Build number" 7 times.
2. Developer options → "OEM unlocking".
3. Developer options → "USB debugging", confirm the prompt on the screen.

## 3. Build the system image

`pmbootstrap` only runs on Linux. On a Mac it lives in a Lima virtual machine:

```bash
limactl start --name=nura --vm-type=vz --cpus=8 --memory=8 --disk=40 --mount-writable template://debian-13
```

Inside the virtual machine (`limactl shell nura`):

```bash
sudo apt-get install -y git python3 openssl kpartx xz-utils e2fsprogs dosfstools
git clone --depth=1 https://gitlab.nura.eco/nura/pmbootstrap.git ~/pmbootstrap
ln -sf ~/pmbootstrap/pmbootstrap.py ~/.local/bin/pmbootstrap
yes "" | pmbootstrap init
```

Settings:

```bash
pmbootstrap config device nothing-spacewar
pmbootstrap config ui phosh
pmbootstrap config service_manager systemd
pmbootstrap config hostname nothing
pmbootstrap config user <login>
pmbootstrap config ssh_keys True
pmbootstrap config extra_packages nano,htop
```

`ssh_keys True` copies your public SSH key from `~/.ssh/` of the virtual machine into the image. Put the public
key of your computer there first. The tools in this repository log in with a key, without a password.

Phosh is only needed for the first boot, to connect Wi-Fi on the screen. Step 7 removes it.

Build and export:

```bash
yes "" | pmbootstrap install --password <temporary PIN>
pmbootstrap export /tmp/exp
cp -L /tmp/exp/boot.img /tmp/exp/nothing-spacewar.img <project folder>/images/
```

The build took about 3 minutes.

## 4. Unlock the bootloader

```bash
adb reboot bootloader
```

```bash
fastboot flashing unlock
```

On the phone choose "UNLOCK THE BOOTLOADER" with the volume keys and confirm with power. The phone is erased
and boots clean Android. Do not go through setup. Go straight back to the bootloader: power off, then hold
"volume down" + "power".

## 5. Flash

From the `images/` folder, with the phone in `FASTBOOT MODE`:

```bash
fastboot -w
```

```bash
fastboot erase dtbo
```

```bash
fastboot flash boot boot.img
```

```bash
fastboot flash userdata nothing-spacewar.img
```

```bash
fastboot reboot
```

## 6. First login

The phone boots Nura with the Phosh shell. You only need it to connect Wi-Fi: with the system kernel, networking
over the USB cable does not work yet (our kernel from step 9 fixes it).

1. Connect Wi-Fi on the phone screen.
2. Log in from the computer (your key is already in the image, step 3):

```bash
ssh <login>@nothing.local
```

3. Change the temporary password: `passwd`.
4. Find the address of the phone and write it down: `ip -4 -br addr` (the line with `wl…`).

**From here on the phone is reached by its address only.** The name `nothing.local` is announced by the Avahi
service, and step 7 removes it with the rest. So set the address once in your terminal window on the computer.
All `tools/…` commands read it:

```bash
export NAOMI_PHONE=<login>@<phone address>
```

Set it again in every new terminal window. The address comes from your router. To keep it from changing, reserve
it for the phone in the router settings.

## 7. Our system instead of Phosh

In Nura, Wi-Fi, sound, Bluetooth and the modem are dependencies of the shell package, so simply removing Phosh
would take the network with it. One command does the cleanup instead. It leaves only our list
(`device/base/world`) in the phone's package list: first it pins what our shell needs and installs the settings
that used to come with the Nura bundle, and only then removes the rest — Phosh, the GNOME apps, Firefox, Flatpak,
printing, PipeWire.

First look at what it will do (this changes nothing):

```bash
tools/phone slim check
```

Then run it. It asks for the phone's sudo password and for a confirmation (`yes`):

```bash
tools/phone slim
```

About 1240 packages (2.2 GB) go down to about 600 (1.6 GB). It needs the network, because it downloads Qt. The
screen goes dark after this and stays dark until step 8. That is expected. Reboot:

```bash
ssh -t $NAOMI_PHONE sudo reboot
```

After a minute check that the phone is back: `tools/phone ssh` (leave with `exit`).

What exactly is removed, what each settings file is for and how to go back is in [SYSTEM.md](SYSTEM.md)
(Russian). The command saves the "before" list on the phone in `~/naomi-slim/`. To bring Phosh back:
`sudo apk add postmarketos-ui-phosh`.

## 8. Build and install the shell

There are no compilers on the phone. The shell is built on the computer, in a "twin" of the phone: a copy of its
system files inside the same Lima virtual machine as in step 3 ([PORT.md](PORT.md), Russian). This needs a Mac
with an Apple chip, because the virtual machine must have the same architecture as the phone (arm64).

Make the twin (it copies about 1.6 GB from the phone and installs the compilers into the copy; a few minutes):

```bash
tools/twin make
```

Build (about a minute the first time), install the services (asks for the phone's sudo password), start:

```bash
tools/phone build
```

```bash
tools/phone install
```

```bash
tools/phone run
```

After `run` the shell is on the screen, and it starts by itself at every boot. The usual loop after a code change
is `tools/phone build && tools/phone run`.

**If `tools/twin make` says «ДВОЙНИК НЕ ОБНОВЛЁН» (twin not updated).** The compilers come from the Nura
repository, and it only keeps the latest versions. If the repository moved on between building the image and this
step, the versions no longer match. Update the phone (`ssh -t $NAOMI_PHONE sudo apk upgrade`) and run
`tools/twin make` again.

**Another computer (Linux, Intel Mac).** There is no twin, so build on the phone itself. Install the compilers on
it once (about 1 GB):

```bash
ssh -t $NAOMI_PHONE 'sudo apk add $(grep -v "^#" ~/naomi/device/base/build-world) libcamera-dev qt6-qtwebengine-dev'
```

Then run the same three commands. `tools/phone build` sees there is no twin and builds on the phone (a few
minutes the first time). This is how the project was built until December 7, 2026.

The tools print their messages in Russian.

## 9. Kernel, camera and browser engine (optional)

The shell works without this step, but with the system kernel there is no charge control, no cameras, no video
recording, no sound from the speakers, no vibration, no glyphs and no network over the cable. Ready packages are
attached to the [latest release](https://github.com/PopaSpinka/PopkaLinuxNothingPhone/releases/latest). Install
them in this order.

**Kernel.** Put `linux-postmarketos-qcom-sc7280-7.2.9-r110.apk` into `images/` and run:

```bash
NAOMI_SUDO=<password> tools/kernel install
```

Reboot the phone and check with `tools/kernel status`. The version is pinned, so a system update does not replace
the kernel. To build it yourself: `tools/kernel build` (about 17 minutes). The package is built for the Nura
kernel 7.2.9 (on December 7, 2026 the system has `7.2.9-r3`). If Nura already has a newer kernel, build it
yourself. Details and rules are in [KERNEL.md](KERNEL.md) (Russian).

**libcamera with autofocus.** Put the four `libcamera-…-99990.8.0-r110.apk` packages into `images/libcamera/`,
then:

```bash
NAOMI_SUDO=<password> tools/libcamera install
```

Check with `tools/libcamera status`. To build it yourself: `tools/libcamera build` (a few minutes). Details are
in [CAMERA.md](CAMERA.md) (Russian).

**Browser engine at 120 Hz.** The browser runs on the system's Qt WebEngine, but smooth scrolling needs our build
of it. Put the two `qt6-qtwebengine-…-6.140.0-r113.apk` packages into `images/webengine/`, then:

```bash
tools/webengine install
```

Check with `tools/webengine status`; go back to the system's engine with `tools/webengine restore`. **The package
is built for Qt 6.12.1, which the Nura repository has had since December 7, 2026, and it is tested with it on my
phone. On a phone that still has Qt 6.12.0, update the system first.** When Nura moves to the next Qt the package
will be out of date. If the browser does not open after the install, run `tools/webengine restore` and either stay
on the system's engine or build it yourself (`tools/webengine build`, hours). Details are in [WEB.md](WEB.md) and
[SMOOTH.md](SMOOTH.md) (Russian).

**After libcamera and the engine, remake the twin and rebuild.** Only the runtime parts go to the phone; the twin
takes the headers for building from `images/`:

```bash
tools/twin make
```

```bash
tools/phone build && tools/phone run
```

## 10. After that: updates and advice

- **Update the system from the shell:** Settings → System → Updates. It updates everything except the kernel and
  makes a copy to go back to before installing.
- **After every system update run `tools/twin make` within the hour**, then `tools/phone build` and
  `tools/phone run`. The shell uses internal parts of Qt: built for one Qt version, it does not start on another.
  If you installed our browser engine, a new Qt means rebuilding it (`tools/webengine build`).
- **Do not install or update the kernel, libcamera or the engine with `apk`.** Use only `tools/kernel`,
  `tools/libcamera`, `tools/webengine`. Their versions are pinned in `/etc/apk/world`.
- **Charge from a wall charger.** From a computer port (0.4 A) the phone discharges with the screen on. The
  charging rules are in [BATTERY.md](BATTERY.md) (Russian).
- **Backup way in if Wi-Fi is gone** (with our kernel only): plug in the cable, wait a few seconds, then
  `ssh <login>@172.16.42.1`.
- **No calls or SMS yet.** The Nura apps for them are removed and mine are not written yet. What works is in
  the README.
- **Keep `images/boot.img` and `images/nothing-spacewar.img`.** With them step 5 takes two minutes to repeat.

## Pitfalls

- **In the bootloader the Mac does not see the phone until you replug the cable.** Every time.
- **Do not press power on the `FASTBOOT MODE` screen.** START is selected and it boots the system.
- **The "The boot loader is unlocked…" screen is not the bootloader.** It is a warning at every boot and it
  goes away by itself. To get into `FASTBOOT MODE`: reboot and hold "volume down" right away.
- **A kernel can be booted once without flashing:** `fastboot boot <image>`. It lasts until the next reboot.
- **After step 7 the name `nothing.local` is not found.** Use the address (`NAOMI_PHONE`, step 6).
- **After flashing the system again** repeat steps 6–9. The kernel, libcamera and engine packages stay in `images/`.
- **Disk:** the virtual machine with the twin and the images take about 20 GB.

## What is tested

- Steps 1–5 are written down from the real install on December 1–2, 2026.
- Step 7 was done on my phone in parts (Phosh on December 1, the rest on December 7). As the single command
  `tools/phone slim` it was run on December 7, 2026 in a virtual machine, on a copy of the original Nura image
  with Phosh. The result was the same set of packages as on my phone (603, the names match). Not tested on a
  second phone.
- Step 8: on my phone the shell has been built in the twin since December 7, 2026. Making a twin for a fresh
  system (compilers from the repository) was checked in the same virtual machine: the shell built from scratch in
  50 seconds with Qt 6.12.1 and the system's libcamera and engine. On December 7, 2026 I went the same way on my own phone when it
  moved to Qt 6.12.1: a twin with compilers from the repository, a build, a run. It works.
- Step 9: all three packages are on my phone. A trial install on a copy of today's system showed that the
  dependencies resolve. The `r113` engine (Qt 6.12.1, hardware video decoding) runs on my phone (December 8, 2026).

## Going back to Android

Full factory images are in the same archive, `spike0en/nothing_archive`. I have not tried it.
