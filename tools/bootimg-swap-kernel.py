#!/usr/bin/env python3
"""Собрать boot.img с другим ядром: всё остальное (initramfs, dtb, строка запуска) — из готового образа.
   tools/bootimg-swap-kernel.py <старый boot.img> <ядро: vmlinuz с приклеенным dtb> <новый boot.img> [dtb]
   Четвёртый довод — описание железа (dtb) в отдельную часть образа: нужен, когда правка ядра меняет само описание.
   Формат — Android boot image, заголовок версии 2 (docs/BATTERY.md, «Ядро на пробу»)."""
import hashlib, struct, sys

src, kernel_path, dst = sys.argv[1:4]
img = open(src, "rb").read()
assert img[:8] == b"ANDROID!", "не boot.img"
(ksz, kaddr, rsz, raddr, ssz, saddr, tags, page, hver, oslvl) = struct.unpack_from("<10I", img, 8)
assert hver == 2, f"заголовок версии {hver}, а нужен 2"
rec_sz, rec_off, hdr_sz, dtb_sz, dtb_addr = struct.unpack_from("<IQIIQ", img, 1632)
pad = lambda n: (n + page - 1) // page * page
off = page
kernel = img[off:off + ksz]; off += pad(ksz)
ramdisk = img[off:off + rsz]; off += pad(rsz)
second = img[off:off + ssz]; off += pad(ssz)
recdtbo = img[off:off + rec_sz]; off += pad(rec_sz)
dtb = img[off:off + dtb_sz]
new_kernel = open(kernel_path, "rb").read()
if len(sys.argv) > 4:
    dtb = open(sys.argv[4], "rb").read()
print(f"ядро {ksz} -> {len(new_kernel)} байт; initramfs {rsz}; dtb {dtb_sz}; страница {page}")

hdr = bytearray(img[:page])
struct.pack_into("<I", hdr, 8, len(new_kernel))
struct.pack_into("<I", hdr, 1648, len(dtb))
sha = hashlib.sha1()
for part in (new_kernel, ramdisk, second, recdtbo, dtb):
    sha.update(part); sha.update(struct.pack("<I", len(part)))
hdr[576:608] = sha.digest().ljust(32, b"\0")
out = bytearray(hdr)
for part in (new_kernel, ramdisk, second, recdtbo, dtb):
    out += part + b"\0" * (pad(len(part)) - len(part))
open(dst, "wb").write(out)
print(f"готово: {dst}, {len(out)} байт")
