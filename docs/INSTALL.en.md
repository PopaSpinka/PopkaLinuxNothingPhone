# Install: Nura and the shell on a Nothing Phone (1)

This is what I did on December 1–2, 2026, written down step by step. I used a Mac. On Linux you can skip the
virtual machine and run `pmbootstrap` directly.

**Everything on the phone is erased. You do this at your own risk.**

What you need: a Nothing Phone (1) (model A063, code name `spacewar`), a USB cable, Wi-Fi, about 15 GB of free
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
limactl start --name=nura --vm-type=vz --cpus=8 --memory=8 --disk=25 --mount-writable template://debian-13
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

Phosh is only needed for the first boot, to connect Wi-Fi on the screen. It is removed in step 7.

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

The phone boots Nura with the Phosh shell. With the system kernel, networking over the USB cable does not work yet
(our kernel from step 8 fixes it), so:

1. Connect Wi-Fi on the phone screen.
2. Log in from the computer:

```bash
ssh <login>@nothing.local
```

3. Change the temporary password: `passwd`.

If the name `nothing.local` is not found, use the address of the phone (on the phone: `ip -4 -br addr`) and pass
it to the tools like this: `NAOMI_PHONE=<login>@<phone address> tools/phone …`.

## 7. Remove Phosh and install the shell

On the phone, over SSH, in this order.

First mark the system packages as wanted on their own. In Nura, Wi-Fi, sound, Bluetooth and the modem are
dependencies of the shell package. Without this step, removing Phosh also removes the network:

```bash
sudo apk add postmarketos-base-ui postmarketos-base-ui-networkmanager postmarketos-base-ui-wifi-wpa_supplicant \
  postmarketos-base-ui-audio postmarketos-base-ui-audio-backend-pulseaudio postmarketos-base-ui-modemmanager \
  postmarketos-base-ui-qt-wayland postmarketos-base-ui-qt-tweaks postmarketos-usb-moded \
  networkmanager-cli networkmanager-wifi networkmanager-wwan networkmanager-bluetooth wpa_supplicant \
  bluez pulseaudio-bluez iio-sensor-proxy libssc avahi chrony util-linux bash iproute2 alsa-utils \
  wireless-regdb openssh udisks2
```

Look at what would be removed before removing anything (`-s` only shows the list):

```bash
sudo apk del -s postmarketos-ui-phosh phosh-mobile-settings phosh-tour postmarketos-tweaks-setting-definitions
```

Then remove Phosh:

```bash
sudo apk del postmarketos-ui-phosh phosh-mobile-settings phosh-tour postmarketos-tweaks-setting-definitions
```

Packages for building the shell:

```bash
sudo apk add build-base cmake samurai rsync pkgconf qt6-qtbase-dev qt6-qtbase-private-dev \
  qt6-qtdeclarative-dev qt6-qtdeclarative-private-dev qt6-qtwayland-dev qt6-qtwayland-private-dev \
  qt6-qtshadertools-dev qt6-qtbase-sqlite wayland-dev mesa-dev mesa-gbm mesa-egl mesa-gles \
  libdrm-dev libinput-dev eudev-dev libcamera-dev libcamera-tools v4l-utils ffmpeg-dev qt6-qtwebengine-dev
```

Access to the screen, touch, and sound card without root, and services that keep running after SSH closes:

```bash
sudo addgroup <login> video
```

```bash
sudo addgroup <login> input
```

```bash
sudo addgroup <login> audio
```

```bash
sudo loginctl enable-linger <login>
```

```bash
sudo reboot
```

Now on the computer, from the project folder:

```bash
tools/phone build
```

```bash
tools/phone install
```

```bash
tools/phone run
```

`build` copies the sources to the phone and compiles them there (a few minutes the first time). `install` asks
for the sudo password of the phone and installs the services. `run` starts the shell. After that it starts by
itself at every boot.

The tools assume the phone login is the same as your user name on the computer. If it is not, set
`NAOMI_PHONE=<login>@nothing.local` before each command.

## 8. Kernel with battery charge control and cameras (optional)

The shell works without it, but the Battery page cannot control charging and no camera starts. A ready kernel package is attached
to the GitHub release (`linux-postmarketos-qcom-sc7280-…-r110.apk`). Put it into `images/` and run:

```bash
NAOMI_SUDO=<password> tools/kernel install
```

Then reboot the phone and check:

```bash
tools/kernel status
```

To build it yourself: `tools/kernel build` (about 17 minutes, needs the virtual machine from step 3). The package
only fits the system version it was built for. If your system is newer, build it yourself.

The shell's own updater (Settings → System → Updates) updates everything except the kernel, and the kernel
version is pinned, so a system update does not replace it.

**libcamera with autofocus.** The cameras also need a patched libcamera build (autofocus, sensor data for this
phone). Its four packages are attached to the release (`libcamera-…-r101.apk`, `libcamera-ipa`, `libcamera-dev`,
`libcamera-tools`). Put them into `images/libcamera/`, install the kernel first and reboot, then:

```bash
NAOMI_SUDO=<password> tools/libcamera install
tools/phone build
tools/phone run
```

Check with `tools/libcamera status`. To build it yourself: `tools/libcamera build` (a few minutes). Details are in
[CAMERA.md](CAMERA.md) (Russian). Not tested on a second phone.

**Browser engine at 120 Hz.** The browser runs on the system's Qt WebEngine, but smooth scrolling needs our build
of it (frames in step with the display, images prepared by the GPU). Two packages are attached to the release
(`qt6-qtwebengine-…-r111.apk` and `qt6-qtwebengine-dev-…`). Put them into `images/webengine/`, then:

```bash
tools/webengine install
```

It asks for the phone's sudo password and pins the version, so a system update will not replace it. Check with
`tools/webengine status`; go back to the system's engine with `tools/webengine restore`. Building it yourself
takes hours (`tools/webengine build`). A system update that brings a new Qt needs a rebuild. Details are in
[WEB.md](WEB.md) and [SMOOTH.md](SMOOTH.md) (Russian). Not tested on a second phone.

## Pitfalls

- **In the bootloader the Mac does not see the phone until you replug the cable.** Every time.
- **Do not press power on the `FASTBOOT MODE` screen.** START is selected and it boots the system.
- **The "The boot loader is unlocked…" screen is not the bootloader.** It is a warning at every boot and it
  goes away by itself. To get into `FASTBOOT MODE`: reboot and hold "volume down" right away.
- **A kernel can be booted once without flashing:** `fastboot boot <image>`. It lasts until the next reboot.
- **Disk:** the virtual machine and images take about 15 GB.

## What is tested

Steps 1–5 and 8 are written down from the real install. Steps 6–7 are the same actions I did, but I have not
run the whole chain from zero on a second phone.

## Going back to Android

Full factory images are in the same archive, `spike0en/nothing_archive`. I have not tried it.
