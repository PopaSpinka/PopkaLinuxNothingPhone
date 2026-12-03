# Third-party parts

Everything in this repository is under the [MIT License](LICENSE), except the parts below.
They keep their own licenses.

| What | Where | License |
|---|---|---|
| Kernel patch for battery charge control and kernel config changes | `device/kernel/` | GPL-2.0, like the Linux kernel they modify |
| Kernel patch `0003-imx471-bayer-order-rggb.patch` (front camera color order), by Eduardo García-Mádico Portabella, from <https://github.com/woodyst/spacewar-pmos> | `device/kernel/` | GPL-2.0 |
| Kernel patches `0004`, `0005` (ultrawide lens actuator DW9800W), by Danila Tikhonov, from the linux-media mailing list via <https://github.com/woodyst/spacewar-pmos> | `device/kernel/` | GPL-2.0 |
| Kernel patches `0006`–`0008` (Sony IMX766 sensor driver by Danila Tikhonov, main camera device tree, focus actuator), from <https://github.com/woodyst/spacewar-pmos> | `device/kernel/` | GPL-2.0 |
| Main camera calibration file, based on the one from <https://github.com/woodyst/spacewar-pmos> | `device/camera/softisp/imx766.yaml` | CC0-1.0 |
| libcamera patches (software autofocus, lens control, sensor helpers), from <https://github.com/woodyst/spacewar-pmos> | `device/libcamera/` | LGPL-2.1-or-later |
| Rear camera calibration file, from the postmarketOS libcamera package | `device/camera/softisp/s5kjn1.yaml` | CC0-1.0 |
| Front camera calibration file, based on the one from <https://github.com/woodyst/spacewar-pmos> | `device/camera/softisp/imx471.yaml` | CC0-1.0 |
| Google Sans, Google Sans Flex fonts | `assets/fonts/` | SIL Open Font License 1.1 (`assets/fonts/OFL-GoogleSansFlex.txt`; the same license text applies to Google Sans, see the license field inside the font file) |
| Material Symbols Rounded font | `assets/fonts/` | Apache License 2.0 (<https://github.com/google/material-design-icons>) |
| Qt WebEngine API headers | `shell/apps/web/third_party/` | LGPL-3.0 / GPL-2.0 / GPL-3.0 (SPDX line in each file) |
| `libretro.h` | `shell/apps/game/third_party/` | MIT (text at the top of the file) |

The kernel package attached to a release is built from the Nura (postmarketOS) kernel recipe
`linux-postmarketos-qcom-sc7280` plus the files in `device/kernel/`. `tools/kernel build` rebuilds it from source.

Nothing and Nothing Phone (1) are trademarks of Nothing Technology Limited. This is an independent hobby project,
not affiliated with or endorsed by Nothing, Google, Qt, Nura / postmarketOS or Anthropic.
