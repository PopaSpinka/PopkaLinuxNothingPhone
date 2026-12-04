# сервер проверочных страниц браузера: раздаёт папку (с докачкой по частям — нужна видео) и принимает отчёты
import http.server, os, sys, json
ROOT = os.path.dirname(os.path.abspath(__file__))
class H(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **k): super().__init__(*a, directory=ROOT, **k)
    def log_message(self, *a): pass
    def do_POST(self):
        n = int(self.headers.get('Content-Length', 0)); body = self.rfile.read(n)
        with open(os.path.join(ROOT, 'report.jsonl'), 'ab') as f: f.write(body + b'\n')
        self.send_response(204); self.end_headers()
    def send_head(self):   # докачка по частям (Range)
        path = self.translate_path(self.path); rng = self.headers.get('Range')
        if not rng or not os.path.isfile(path): return super().send_head()
        size = os.path.getsize(path); a, _, b = rng.replace('bytes=', '').partition('-')
        a = int(a or 0); b = min(int(b) if b else size - 1, size - 1)
        f = open(path, 'rb'); f.seek(a)
        self.send_response(206); self.send_header('Content-Type', self.guess_type(path))
        self.send_header('Content-Range', f'bytes {a}-{b}/{size}'); self.send_header('Content-Length', str(b - a + 1))
        self.send_header('Accept-Ranges', 'bytes'); self.end_headers()
        self._left = b - a + 1
        return f
    def copyfile(self, src, dst):
        left = getattr(self, '_left', None)
        if left is None: return super().copyfile(src, dst)
        while left > 0:
            chunk = src.read(min(65536, left))
            if not chunk: break
            dst.write(chunk); left -= len(chunk)
        self._left = None
http.server.ThreadingHTTPServer(('127.0.0.1', 8765), H).serve_forever()
