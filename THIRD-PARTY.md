# Third-party parts

Everything in this repository is under the [MIT License](LICENSE), except the parts below.
They keep their own licenses.

| What | Where | License |
|---|---|---|
| Kernel patch for battery charge control and kernel config changes | `device/kernel/` | GPL-2.0, like the Linux kernel they modify |
| Kernel patch `0003-imx471-bayer-order-rggb.patch` (front camera color order), by Eduardo García-Mádico Portabella, from <https://github.com/woodyst/spacewar-pmos> | `device/kernel/` | GPL-2.0 |
| Kernel patches `0004`, `0005` (ultrawide lens actuator DW9800W), by Danila Tikhonov, from the linux-media mailing list via <https://github.com/woodyst/spacewar-pmos> | `device/kernel/` | GPL-2.0 |
| Kernel patches `0006`–`0008` (Sony IMX766 sensor driver by Danila Tikhonov, main camera device tree, focus actuator), from <https://github.com/woodyst/spacewar-pmos> | `device/kernel/` | GPL-2.0 |
| Kernel patches `0010`–`0011` (AW21018 Glyph driver and device tree), by Eduardo García-Mádico Portabella, from [spacewar-pmos](https://github.com/woodyst/spacewar-pmos/tree/9e4d01d36ca7c869d1371228c0e493ec6e195e68/kernel) | `device/kernel/` | GPL-2.0 (the device tree binding also offers BSD-2-Clause) |
| Kernel patches `0012` and `0013` (Linux tools header fix and manual Glyph frames). The Glyph channel order comes from the [Nothing Phone (1) kernel driver](https://github.com/NothingOSS/android_kernel_msm-5.4_nothing_sm7325/blob/a7ff48d32caa6f85c2a228304411f515ca8a27fc/drivers/leds/leds_aw210xx.c). | `device/kernel/` | GPL-2.0 |
| Kernel patch `0015` (TFA9873 stereo device tree), by Eduardo García-Mádico Portabella, from [spacewar-pmos](https://github.com/woodyst/spacewar-pmos/blob/9e4d01d36ca7c869d1371228c0e493ec6e195e68/kernel/0007-arm64-dts-qcom-sm7325-nothing-spacewar-tfa9873-stereo.patch) | `device/kernel/` | GPL-2.0, like the kernel it modifies |
| Kernel patches `0016`–`0018` (Qualcomm SPMI haptics driver by Fenglin Wu, PM8350B device tree and force-feedback support by Eduardo García-Mádico Portabella), from [spacewar-pmos](https://github.com/woodyst/spacewar-pmos/tree/9e4d01d36ca7c869d1371228c0e493ec6e195e68/kernel) | `device/kernel/` | GPL-2.0-only for the driver. The board device tree is BSD-3-Clause. |
| Main camera calibration file, based on the one from <https://github.com/woodyst/spacewar-pmos> | `device/camera/softisp/imx766.yaml` | CC0-1.0 |
| libcamera patches 0101–0105 (software autofocus, lens control, sensor helpers), from <https://github.com/woodyst/spacewar-pmos> | `device/libcamera/010[1-5]*` | LGPL-2.1-or-later |
| Rear camera calibration file, from the postmarketOS libcamera package | `device/camera/softisp/s5kjn1.yaml` | CC0-1.0 |
| Front camera calibration file, based on the one from <https://github.com/woodyst/spacewar-pmos> | `device/camera/softisp/imx471.yaml` | CC0-1.0 |
| System settings carried over from the Nura (postmarketOS) `postmarketos-base-ui` packages: udev rules, NetworkManager, ModemManager and PulseAudio snippets | `device/base/` | GPL-3.0-or-later |
| Google Sans, Google Sans Flex fonts | `assets/fonts/` | SIL Open Font License 1.1 (`assets/fonts/OFL-GoogleSansFlex.txt`; the same license text applies to Google Sans, see the license field inside the font file) |
| Material Symbols Rounded font | `assets/fonts/` | Apache License 2.0 (<https://github.com/google/material-design-icons>) |
| Qt WebEngine API headers | `shell/apps/web/third_party/` | LGPL-3.0 / GPL-2.0 / GPL-3.0 (SPDX line in each file) |
| `libretro.h` | `shell/apps/game/third_party/` | MIT (text at the top of the file) |

The weather on the home screen and on the watch comes from [Open-Meteo](https://open-meteo.com/) (data under
CC BY 4.0). Places are found with the Open-Meteo geocoding API (GeoNames data, CC BY 4.0) and, for US ZIP codes,
[Zippopotam.us](https://www.zippopotam.us/). The phone asks these services directly; nothing is bundled.

The kernel package attached to a release is built from the Nura (postmarketOS) kernel recipe
`linux-postmarketos-qcom-sc7280` plus the files in `device/kernel/`. `tools/kernel build` rebuilds it from source.

Nothing and Nothing Phone (1) are trademarks of Nothing Technology Limited. This is an independent hobby project,
not affiliated with or endorsed by Nothing, Google, Qt, Nura / postmarketOS or Anthropic.
