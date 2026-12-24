#!/usr/bin/env python3
"""Переход окна браузера стола «в панель» и обратно (tools/desk-dock): click — на телефоне, show и sheet — на Mac."""
import glob, json, os, sys, time


def click(out, url, film):
    import dbus, shutil
    bus = dbus.SessionBus()
    p = dbus.Interface(bus.get_object('org.naomi.DeskTest', '/probe'), 'org.naomi.DeskTest')
    i = dbus.Interface(bus.get_object('org.naomi.DeskTest', '/input'), 'org.naomi.DeskTest')
    if out.startswith('/tmp/') and os.path.isdir(out):
        shutil.rmtree(out)
    os.makedirs(out, exist_ok=True)

    def scene():
        p.Scene(out + '/scene.json')
        return json.load(open(out + '/scene.json'))

    def state(s):
        it = s['items']
        web = [x for x in it if x['t'] == 'WebWindow']
        page = [x for x in it if x['t'] == 'WebSurface']
        return {'desk': s['desk'], 'web': web[0]['r'] if web else None, 'page': page[0]['r'] if page else None}

    def button(s):
        it = s['items']
        b = [x for x in it if x['t'] == 'WinButton' and x.get('p', {}).get('glyph') == 'panel'
             and 'WebWindow' in x.get('f', '')]
        if not b:   # режим панели: «в окно» на панели стола
            b = [x for x in it if x.get('id') == 'windowItem']
        return b[0]['r'] if b else None

    if url:
        tabs = json.loads(p.Web(''))
        p.Web(json.dumps({'type': 'navigate', 'id': tabs['active'], 'text': url}))
        time.sleep(2)
        for _ in range(60):
            if not any(t['loading'] for t in json.loads(p.Web(''))['tabs']):
                break
            time.sleep(.5)
        time.sleep(4)
    s = scene()
    before = state(s)
    r = button(s)
    if not before['web'] or not r:
        sys.exit('окна браузера или кнопки на столе нет: tools/desk-late setup')
    x, y = (r[0] + r[2] / 2) / s['desk'][0], (r[1] + r[3] / 2) / s['desk'][1]

    # что делают оболочка и процессы браузера в переходе: время на процессоре каждого потока и сколько он ждал очереди
    def cpu():
        r = {}
        for pid in os.listdir('/proc'):
            if not pid.isdigit():
                continue
            try:
                cmd = open('/proc/%s/cmdline' % pid).read().replace('\0', ' ')
                if 'naomi-web' not in cmd and 'naomi-shell' not in cmd and 'QtWebEngineProcess' not in cmd:
                    continue
                kind = ('shell' if 'naomi-shell' in cmd else 'web' if '--type=' not in cmd
                        else cmd.split('--type=')[1].split()[0])
                for tid in os.listdir('/proc/%s/task' % pid):
                    f = open('/proc/%s/task/%s/stat' % (pid, tid)).read()
                    name = f[f.index('(') + 1:f.rindex(')')]
                    w = open('/proc/%s/task/%s/schedstat' % (pid, tid)).read().split()
                    r[(kind, pid, tid, name)] = (int(w[0]) / 1e6, int(w[1]) / 1e6)
            except (OSError, ValueError):
                pass
        return r

    i.Pointer(0, x, y)
    time.sleep(1.2)      # курсор на кнопке, подсветка улеглась
    p.Trace(out + '/trace', True)
    if film:
        p.Film(out + '/film', 150, 4)
    prof = os.environ.get('PROF') == '1'
    if prof:
        p.Sample(out + '/samp')
    time.sleep(.15)
    c0 = cpu()
    t = time.clock_gettime(time.CLOCK_MONOTONIC)
    i.Pointer(1, x, y)
    time.sleep(.03)
    i.Pointer(0, x, y)
    time.sleep(.8)
    c1 = cpu()
    time.sleep(1.4)
    frames = p.Film('', 0, 0) if film else 0
    if prof:
        p.Sample('')
    p.Trace('', False)
    with open(out + '/web', 'w') as f:
        for k in sorted(c1, key=lambda k: -(c1[k][0] - c0.get(k, (0, 0))[0])):
            run, wait = c1[k][0] - c0.get(k, (0, 0))[0], c1[k][1] - c0.get(k, (0, 0))[1]
            if run >= 3:
                f.write('%s %s/%s %s %.0f %.0f\n' % (k[0], k[1], k[2], k[3].replace(' ', '_'), run, wait))
    print(json.dumps({'click': int(t * 1e6), 'before': before, 'after': state(scene()), 'frames': int(frames)}))


def load(base):
    info = json.loads(open(base + '.info').read().strip().splitlines()[-1])
    t0 = info['click']
    rows = []
    for l in open(base + '.trace'):
        f = l.rstrip('\n').split(',', 2)
        try:
            rows.append((f[0], (int(f[1]) - t0) / 1000, f[2] if len(f) > 2 else ''))
        except ValueError:
            pass
    return info, rows


def pagesize(c):
    for part in c.split(';'):
        if part.startswith('WebSurface#page'):
            return part[part.rindex('(') + 1:-1].split(' ')[-1]
    return None


def show(base):
    info, rows = load(base)
    b, a = info['before'], info['after']
    way = 'в панель' if b['page'][1] - b['web'][1] > 1 else 'в окно'
    print('== %s: %s; страница %d × %d → %d × %d точек' % (os.path.basename(base), way, b['page'][2], b['page'][3],
                                                             a['page'][2], a['page'][3]))
    frames = []      # (мс, длилось мс, что сменилось, части)
    changed = ''
    for k, ms, rest in rows:
        if k == 'd':
            changed = rest
        elif k == 'r':
            frames.append((ms, sum(int(v) for v in rest.split(',')) / 1000, changed, rest))
            changed = ''
    first = next((f for f in frames if f[0] > 0 and ('WebWindow' in f[2] or 'DeskBar' in f[2])), None)
    pages = [(f[0], pagesize(f[2])) for f in frames if f[0] > 0 and pagesize(f[2])]
    old = '%.1fx%.1f' % (b['page'][2] * 1.5, b['page'][3] * 1.5)
    new = next((p for p in pages if p[1] != old), None)
    if first:
        print('  стол перестроился:               %6.1f мс после щелчка (кадр стола %.1f мс)' % (first[0], first[1]))
    if new:
        wait = new[0] - first[0] if first else 0
        print('  первый кадр страницы %-11s %6.1f мс%s' % (new[1] + ':', new[0],
              '  (%.0f мс окно нового вида со старой страницей)' % wait if wait > 1 else ''))
    last = 300
    if pages:
        # страница успокоилась: последний её кадр, после которого 250 мс тишины
        last = pages[0][0]
        for ms, _ in pages:
            if ms - last > 250 and last > (new[0] if new else 0):
                break
            last = ms
        seen = [ms for ms, _ in pages if ms <= last + 1]
        print('  страница успокоилась:            %6.1f мс; её кадры: %s' % (last, ' '.join('%.0f' % ms for ms in seen)))
        gaps = [(seen[k + 1] - seen[k], seen[k]) for k in range(len(seen) - 1)]
        if gaps:
            print('  самый долгий разрыв между кадрами страницы: %.0f мс (с %.0f мс)' % max(gaps))
    end = last + 30
    for k, ms, rest in rows:
        if k == 'w' and 0 < ms < 1500:
            print('  %6.1f мс  %s' % (ms, rest))
    for f in frames:
        if -5 < f[0] < end and f[1] > 8:
            v = [int(x) / 1000 for x in f[3].split(',')]
            print('  долгий кадр стола на %6.1f мс: %.1f мс (подготовка %.1f, сцена %.1f, отрисовка %.1f)' % (
                f[0], f[1], v[0], v[1], v[2]))
    for k, ms, rest in rows:
        if k != 's' or not -5 < ms < end:
            continue
        f = rest.split(',')
        if int(f[2]) != 1 or int(f[0]) < 4000 or 'StreamService' in f[6]:   # кадр стола — выше
            continue
        print('  событие потока интерфейса на %6.1f мс: %.1f мс (на ядре %.1f, ждал ядро %.1f) %s %s' % (
            ms, int(f[0]) / 1000, int(f[1]) / 1000, max(0, int(f[3])) / 1000, f[5], f[6][:60]))
    if os.path.exists(base + '.web'):
        top = [l.split() for l in open(base + '.web')][:8]
        print('  процессор за 0,8 с после щелчка, работал/ждал очереди, мс: ' +
              '; '.join('%s:%s %s/%s' % (t[0], t[2], t[3], t[4]) for t in top))
    n = len(glob.glob(base + '.film/*.jpg'))
    print('  кино: %d кадров в %s.film/ (одной картинкой — tools/desk-dock sheet %s)' % (n, base, os.path.basename(base)))


def sheet(base, a, b):
    # склейка — ffmpeg (на Mac он есть, PIL — нет); подписи — списком времён: кадры идут слева направо, сверху вниз
    import shutil, subprocess, tempfile
    info, _ = load(base)
    files = sorted(glob.glob(base + '.film/*.jpg'), key=lambda f: int(os.path.basename(f)[:-4]))
    pick = [(f, (int(os.path.basename(f)[:-4]) - info['click']) / 1000) for f in files]
    pick = [p for p in pick if a <= p[1] <= b]
    if not pick:
        sys.exit('в этом отрезке кадров нет')
    cols = 3
    rows = (len(pick) + cols - 1) // cols
    with tempfile.TemporaryDirectory() as tmp:
        for n, (f, _) in enumerate(pick):
            shutil.copy(f, '%s/%03d.jpg' % (tmp, n))
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', tmp + '/%03d.jpg', '-vf',
                        'tile=%dx%d:padding=6:color=red' % (cols, rows), '-frames:v', '1', '-q:v', '3',
                        base + '.sheet.jpg'], check=True)
    print(base + '.sheet.jpg — кадры на (мс после щелчка):', ' '.join('%+.0f' % ms for _, ms in pick))


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'click':
        click(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else '', os.environ.get('FILM', '1') != '0')
    elif cmd == 'show':
        show(sys.argv[2])
    elif cmd == 'sheet':
        sheet(sys.argv[2], float(sys.argv[3]), float(sys.argv[4]))
    else:
        sys.exit(__doc__)
