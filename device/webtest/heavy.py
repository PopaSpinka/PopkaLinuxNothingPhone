#!/usr/bin/env python3
# Картинки для тяжёлой страницы замеров (heavy.html, docs/DIAG.md): 36 PNG 900×620 в папку heavy/ рядом.
# Всегда одни и те же (счётчик случайных чисел с постоянным зерном) — страница от загрузки к загрузке не меняется.
# Запускает `tools/phone webtest`, если папки ещё нет. Чистый Python: на телефоне нет библиотек для картинок.
import os, random, struct, zlib

W, H, N = 900, 620, 36
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'heavy')

def png(path, rows):
    raw = b''.join(b'\x00' + r for r in rows)
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))

def image(i):
    rnd = random.Random(1000 + i)
    top = [rnd.randrange(256) for _ in range(3)]; bottom = [rnd.randrange(256) for _ in range(3)]
    boxes = [(rnd.randrange(W - 200), rnd.randrange(H - 150), rnd.randrange(80, 320), rnd.randrange(60, 260),
              bytes(rnd.randrange(256) for _ in range(3))) for _ in range(7)]
    grain = [rnd.randbytes(W * 3) for _ in range(16)]   # зерно, как у фотографии: файл не сжимается в ноль
    rows = []
    for y in range(H):
        k = y / (H - 1)
        row = bytearray(bytes(int(top[c] + (bottom[c] - top[c]) * k) for c in range(3)) * W)
        for (x, by, w, h, col) in boxes:
            if by <= y < by + h:
                row[x * 3:(x + w) * 3] = col * w
        g = grain[y % 16]
        rows.append(bytes((a & 0xf0) | (b & 0x0f) for a, b in zip(row, g)))
    return rows

os.makedirs(OUT, exist_ok=True)
for i in range(N):
    png(os.path.join(OUT, '%02d.png' % i), image(i))
print('картинок:', N, 'в', OUT)
