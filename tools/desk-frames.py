#!/usr/bin/env python3
"""Сводка enc-probe -D … -M … при равномерной подаче кадров."""
import argparse
import csv
import math

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("files", nargs="+")
parser.add_argument("--fps", type=int, default=75)
parser.add_argument("--frames", type=int, help="ожидаемое число кадров в каждом файле")
args = parser.parse_args()
if args.fps <= 0:
    parser.error("частота должна быть положительной")
period = 1000 / args.fps


def report(title, values):
    values.sort()
    percentiles = [values[math.ceil(len(values)*q/100)-1] for q in (50, 95, 99, 100)]
    print(title, " ".join(f"{v:.2f}" for v in percentiles))


for path in args.files:
    with open(path, newline="") as stream:
        rows = list(csv.DictReader(stream))
    if len(rows) < 2 or (args.frames is not None and len(rows) != args.frames):
        parser.error(f"{path} — неполный замер ({len(rows)} кадров)")
    ready = []
    latency = []
    for i, row in enumerate(rows):
        submit, end = float(row["submit_ms"]), float(row["ready_ms"])
        if (int(row["frame"]) != i or int(row["pts_us"]) != i*1000000//args.fps
                or int(row["bytes"]) <= 0 or int(row["flags"]) & 64
                or not 0 <= submit <= end or (ready and end <= ready[-1])):
            parser.error(f"{path} — ошибка в кадре {i}")
        ready.append(end)
        latency.append(end - submit)
    gaps = [b-a for a, b in zip(ready, ready[1:])]
    print(f"{path} — {len(rows)} кадров, {(len(rows)-1)*1000/(ready[-1]-ready[0]):.3f} к/с")
    print("Время в мс, P50 P95 P99 максимум")
    report("От подачи до готовности", latency)
    report("От расчётного такта до готовности", [t-i*period for i, t in enumerate(ready)])
    report("Между готовыми кадрами", gaps)
    print("Интервалов дольше двух тактов", sum(g > 2*period for g in gaps))
