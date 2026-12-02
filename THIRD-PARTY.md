# Third-party parts

Everything in this repository is under the [MIT License](LICENSE), except the parts below.
They keep their own licenses.

| What | Where | License |
|---|---|---|
| Kernel patch for battery charge control and kernel config changes | `device/kernel/` | GPL-2.0, like the Linux kernel they modify |
| Google Sans, Google Sans Flex fonts | `assets/fonts/` | SIL Open Font License 1.1 (`assets/fonts/OFL-GoogleSansFlex.txt`; the same license text applies to Google Sans, see the license field inside the font file) |
| Material Symbols Rounded font | `assets/fonts/` | Apache License 2.0 (<https://github.com/google/material-design-icons>) |
| Qt WebEngine API headers | `shell/apps/web/third_party/` | LGPL-3.0 / GPL-2.0 / GPL-3.0 (SPDX line in each file) |
| `libretro.h` | `shell/apps/game/third_party/` | MIT (text at the top of the file) |

The kernel package attached to a release is built from the Nura (postmarketOS) kernel recipe
`linux-postmarketos-qcom-sc7280` plus the files in `device/kernel/`. `tools/kernel build` rebuilds it from source.

Nothing and Nothing Phone (1) are trademarks of Nothing Technology Limited. This is an independent hobby project,
not affiliated with or endorsed by Nothing, Google, Qt, Nura / postmarketOS or Anthropic.
