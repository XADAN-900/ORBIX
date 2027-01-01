#!/usr/bin/env python3
"""orbixd — ORBIX OS arka uç servisi.

Web arayüzünü (shell/) sunar ve arayüzün gerçek sistemle konuşmasını sağlar:
dosyalar, terminal (pty), uygulama listesi/başlatma, pencere listesi, ses/parlaklık, güç.
Yalnızca standart Python kütüphanesi kullanır. Sadece 127.0.0.1 dinler.

Güvenlik: her açılışta rastgele bir token üretilir ve yalnızca index.html içine gömülür.
/api/* istekleri bu token'ı ister; Host başlığı da denetlenir (DNS rebinding'e karşı).
"""
import codecs, fcntl, glob, json, mimetypes, os, pty, re, secrets, select, shlex, shutil
import signal, struct, subprocess, sys, termios, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, unquote, urlparse

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.realpath(os.environ.get('ORBIX_SHELL') or os.path.join(HERE, '..', 'shell'))
PORT = int(os.environ.get('ORBIX_PORT', '7777'))
TOKEN = secrets.token_urlsafe(24)
HOME = os.path.expanduser('~')
VERSION = '1.0'
ALLOWED_HOSTS = {f'127.0.0.1:{PORT}', f'localhost:{PORT}'}


def sh(cmd, timeout=4):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout).stdout
    except Exception:
        return ''


# ---------------------------------------------------------------- sistem bilgisi
_cpu_prev = [0, 0]


def cpu_percent():
    try:
        v = [int(x) for x in open('/proc/stat').readline().split()[1:]]
        idle, total = v[3] + v[4], sum(v)
        di, dt = idle - _cpu_prev[0], total - _cpu_prev[1]
        _cpu_prev[0], _cpu_prev[1] = idle, total
        return max(0.0, min(100.0, 100.0 * (1 - di / dt))) if dt > 0 else 0.0
    except Exception:
        return 0.0


def sysinfo():
    mem = {}
    try:
        for l in open('/proc/meminfo'):
            k, v = l.split(':')
            mem[k] = int(v.split()[0]) * 1024
    except Exception:
        pass
    total = mem.get('MemTotal', 1)
    used = total - mem.get('MemAvailable', 0)
    du = shutil.disk_usage('/')
    bat = None
    for b in glob.glob('/sys/class/power_supply/BAT*/capacity'):
        try:
            bat = int(open(b).read().strip())
            break
        except Exception:
            pass
    try:
        up = int(float(open('/proc/uptime').read().split()[0]))
        load = ' '.join(open('/proc/loadavg').read().split()[:3])
    except Exception:
        up, load = 0, ''
    return {'cpu': cpu_percent(), 'mem_used': used, 'mem_total': total, 'disk_used': du.used,
            'disk_total': du.total, 'uptime': up, 'load': load, 'kernel': os.uname().release, 'battery': bat}


def is_live():
    try:
        return 'boot=live' in open('/proc/cmdline').read() or os.path.exists('/run/live/medium')
    except Exception:
        return False


# ---------------------------------------------------------------- .desktop uygulamaları
CATMAP = [('Network', 'Ağ'), ('WebBrowser', 'Ağ'), ('Office', 'Ofis'), ('AudioVideo', 'Ses ve Video'), ('Audio', 'Ses ve Video'),
          ('Video', 'Ses ve Video'), ('Graphics', 'Grafik'), ('Development', 'Geliştirme'), ('Game', 'Oyunlar'),
          ('Settings', 'Sistem'), ('System', 'Sistem'), ('Utility', 'Araçlar')]
_apps = {'t': 0, 'list': [], 'by': {}}


def parse_desktop(path):
    d, sec = {}, None
    try:
        for line in open(path, encoding='utf-8', errors='replace'):
            line = line.strip()
            if line.startswith('['):
                sec = line
                continue
            if sec == '[Desktop Entry]' and '=' in line and not line.startswith('#'):
                k, v = line.split('=', 1)
                d.setdefault(k, v)
    except Exception:
        return None
    return d


def load_apps(force=False):
    if not force and time.time() - _apps['t'] < 60 and _apps['list']:
        return _apps
    dirs = ['/usr/share/applications', '/usr/local/share/applications', os.path.join(HOME, '.local/share/applications')]
    seen, out, by = set(), [], {}
    for dr in dirs:
        for f in sorted(glob.glob(dr + '/*.desktop')):
            d = parse_desktop(f)
            if not d or d.get('Type') != 'Application' or d.get('NoDisplay') == 'true' or d.get('Hidden') == 'true':
                continue
            only = d.get('OnlyShowIn')
            if only and 'ORBIX' not in only:
                continue
            name = d.get('Name[tr]') or d.get('Name') or os.path.basename(f)
            if name in seen or 'Exec' not in d:
                continue
            seen.add(name)
            aid = os.path.basename(f)[:-8]
            cats = d.get('Categories', '').split(';')
            cat = next((tr for k, tr in CATMAP if k in cats), 'Uygulamalar')
            exe = os.path.basename(shlex.split(d['Exec'])[0]) if d['Exec'].strip() else ''
            ent = {'id': aid, 'name': name, 'icon': d.get('Icon', ''), 'cat': cat, 'exec': d['Exec'],
                   'wm': (d.get('StartupWMClass') or '').lower(), 'bin': exe.lower()}
            out.append(ent)
            by[aid] = ent
    out.sort(key=lambda e: (e['cat'], e['name'].lower()))
    _apps.update(t=time.time(), list=out, by=by)
    return _apps


def public_app(e):
    return {k: e[k] for k in ('id', 'name', 'icon', 'cat')}


def launch_app(aid):
    e = load_apps()['by'].get(aid)
    if not e:
        raise ValueError('uygulama yok')
    cmd = re.sub(r'%[fFuUdDnNickvm]', '', e['exec']).replace('%%', '%')
    subprocess.Popen(shlex.split(cmd), start_new_session=True, stdin=subprocess.DEVNULL,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=HOME)


_icon_cache = {}
ICON_DIRS = [os.path.join(HOME, '.local/share/icons/hicolor'), '/usr/share/icons/hicolor', '/usr/share/icons/Adwaita',
             '/usr/share/icons/gnome', '/usr/share/icons/Papirus', '/usr/share/icons/breeze']
SIZES = ['scalable', '256x256', '128x128', '96x96', '64x64', '48x48', '512x512', '32x32']


def find_icon(name):
    if name in _icon_cache:
        return _icon_cache[name]
    res = None
    if name.startswith('/') and os.path.isfile(name):
        res = name
    elif re.fullmatch(r'[\w.+-]+', name or ''):
        for base in ICON_DIRS:
            for sz in SIZES:
                for ext in ('svg', 'png'):
                    p = f'{base}/{sz}/apps/{name}.{ext}'
                    if os.path.isfile(p):
                        res = p
                        break
                if res: break
            if res: break
        if not res:
            for ext in ('svg', 'png', 'xpm'):
                p = f'/usr/share/pixmaps/{name}.{ext}'
                if os.path.isfile(p):
                    res = p
                    break
    _icon_cache[name] = res
    return res


# ---------------------------------------------------------------- pencereler
def native_windows():
    out, apps = [], load_apps()['list']
    for line in sh(['wmctrl', '-lx']).splitlines():
        p = line.split(None, 4)
        if len(p) < 5 or p[1] == '-1':
            continue
        wid, cls, title = p[0], p[2], p[4]
        if 'orbix-shell' in cls.lower():
            continue
        c0, c1 = [x.lower() for x in (cls.split('.') + [''])[:2]]
        ent = next((a for a in apps if a['wm'] and a['wm'] in (c0, c1)), None) or next((a for a in apps if a['bin'] and a['bin'] in (c0, c1)), None)
        out.append({'id': wid, 'title': title, 'cls': cls, 'appid': ent['id'] if ent else '', 'icon': ent['icon'] if ent else ''})
    return out


# ---------------------------------------------------------------- terminal
class Term:
    def __init__(self, cols, rows, cwd):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            try:
                os.chdir(cwd if os.path.isdir(cwd) else HOME)
            except Exception:
                pass
            env = dict(os.environ, TERM='xterm-256color', COLORTERM='truecolor')
            shell = os.environ.get('SHELL') or '/bin/bash'
            os.execvpe(shell, [shell], env)
        self.buf, self.dead = b'', False
        self.cv = threading.Condition()
        self.dec = codecs.getincrementaldecoder('utf-8')(errors='replace')
        self.resize(cols, rows)
        threading.Thread(target=self._reader, daemon=True).start()

    def _reader(self):
        while True:
            try:
                d = os.read(self.fd, 65536)
            except OSError:
                d = b''
            with self.cv:
                if not d:
                    self.dead = True
                    self.cv.notify_all()
                    return
                self.buf += d
                self.cv.notify_all()

    def read(self, timeout=20):
        with self.cv:
            if not self.buf and not self.dead:
                self.cv.wait(timeout)
            d, self.buf = self.buf, b''
        return self.dec.decode(d), (self.dead and not d)

    def write(self, s):
        os.write(self.fd, s.encode('utf-8', 'replace'))

    def resize(self, cols, rows):
        try:
            fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack('HHHH', int(rows), int(cols), 0, 0))
        except Exception:
            pass

    def close(self):
        try:
            os.kill(self.pid, signal.SIGHUP)
            os.waitpid(self.pid, os.WNOHANG)
        except Exception:
            pass
        try:
            os.close(self.fd)
        except Exception:
            pass


TERMS, TERM_N, TLOCK = {}, [0], threading.Lock()

# ---------------------------------------------------------------- sistem ayarları
def get_levels():
    r = {}
    m = re.search(r'(\d+)%', sh(['pactl', 'get-sink-volume', '@DEFAULT_SINK@']))
    if m: r['vol'] = min(100, int(m.group(1)))
    cur, mx = sh(['brightnessctl', 'get']).strip(), sh(['brightnessctl', 'max']).strip()
    if cur.isdigit() and mx.isdigit() and int(mx): r['bri'] = round(int(cur) * 100 / int(mx))
    return r


def set_level(key, value):
    if key == 'vol':
        sh(['pactl', 'set-sink-volume', '@DEFAULT_SINK@', f'{max(0, min(100, int(value)))}%'])
    elif key == 'bri':
        sh(['brightnessctl', 'set', f'{max(5, min(100, int(value)))}%'])
    elif key == 'wifi':
        sh(['nmcli', 'radio', 'wifi', 'on' if value else 'off'])
    elif key == 'bt':
        sh(['rfkill', 'unblock' if value else 'block', 'bluetooth'])


def set_struts(mode):
    """Arayüz moduna göre openbox'ın ayırdığı üst/alt boşluğu (maksimize pencereler için) günceller."""
    top, bottom = {'aero': (30, 92), 'minimal': (30, 0), 'classic': (0, 44)}.get(mode, (30, 0))
    rc = os.path.join(HOME, '.config/openbox/rc.xml')
    try:
        s = open(rc).read()
        s = re.sub(r'<top>\d+</top>', f'<top>{top}</top>', s)
        s = re.sub(r'<bottom>\d+</bottom>', f'<bottom>{bottom}</bottom>', s)
        open(rc, 'w').write(s)
        subprocess.Popen(['openbox', '--reconfigure'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    except Exception:
        pass


def power(action):
    if action == 'shutdown':
        subprocess.Popen(['systemctl', 'poweroff'])
    elif action == 'reboot':
        subprocess.Popen(['systemctl', 'reboot'])
    elif action == 'logout':
        sid = os.environ.get('XDG_SESSION_ID')
        subprocess.Popen(['loginctl', 'terminate-session', sid] if sid else ['pkill', '-u', str(os.getuid()), 'openbox'])


# ---------------------------------------------------------------- dosya işlemleri
def safe(p):
    p = os.path.realpath(os.path.expanduser(p))
    return p


def trash(p):
    p = safe(p)
    tdir = os.path.join(HOME, '.local/share/Trash')
    os.makedirs(tdir + '/files', exist_ok=True); os.makedirs(tdir + '/info', exist_ok=True)
    base = os.path.basename(p.rstrip('/')); dst, n = os.path.join(tdir, 'files', base), 1
    while os.path.exists(dst):
        n += 1; dst = os.path.join(tdir, 'files', f'{base}.{n}')
    shutil.move(p, dst)
    open(os.path.join(tdir, 'info', os.path.basename(dst) + '.trashinfo'), 'w').write(
        f'[Trash Info]\nPath={p}\nDeletionDate={time.strftime("%Y-%m-%dT%H:%M:%S")}\n')


# ---------------------------------------------------------------- HTTP
class H(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    server_version = 'orbixd'

    def log_message(self, *a):
        pass

    def _send(self, code, body=b'', ctype='application/json', extra=None):
        if isinstance(body, (dict, list)):
            body = json.dumps(body, ensure_ascii=False).encode()
        elif isinstance(body, str):
            body = body.encode()
        self.send_response(code)
        self.send_header('Content-Type', ctype)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Content-Type-Options', 'nosniff')
        for k, v in (extra or {}).items():
            self.send_header(k, v)
        self.end_headers()
        if self.command != 'HEAD':
            self.wfile.write(body)

    def _host_ok(self):
        return self.headers.get('Host', '') in ALLOWED_HOSTS

    def _auth(self, q):
        t = self.headers.get('X-Orbix-Token') or (q.get('t') or [''])[0]
        return secrets.compare_digest(t, TOKEN)

    def do_GET(self):
        self.route('GET')

    def do_POST(self):
        self.route('POST')

    def route(self, method):
        if not self._host_ok():
            return self._send(403, 'host', 'text/plain')
        u = urlparse(self.path)
        q = parse_qs(u.query)
        path = unquote(u.path)
        try:
            if path.startswith('/api/'):
                if not self._auth(q):
                    return self._send(401, 'token', 'text/plain')
                body = {}
                if method == 'POST':
                    n = int(self.headers.get('Content-Length') or 0)
                    if n > 20_000_000:
                        return self._send(413, 'büyük', 'text/plain')
                    raw = self.rfile.read(n) if n else b'{}'
                    body = json.loads(raw or b'{}')
                return self.api(path[5:], q, body)
            return self.static(path)
        except (BrokenPipeError, ConnectionResetError):
            pass
        except Exception as e:
            try:
                self._send(400, str(e), 'text/plain')
            except Exception:
                pass

    def static(self, path):
        if path in ('/', ''):
            path = '/index.html'
        fp = os.path.realpath(os.path.join(ROOT, path.lstrip('/')))
        if not (fp == ROOT or fp.startswith(ROOT + os.sep)) or not os.path.isfile(fp):
            return self._send(404, 'yok', 'text/plain')
        data = open(fp, 'rb').read()
        if fp.endswith('index.html'):
            data = data.replace(b'__ORBIX_TOKEN__', TOKEN.encode())
        ct = mimetypes.guess_type(fp)[0] or 'application/octet-stream'
        if ct.startswith('text/') or ct in ('application/javascript', 'application/json'):
            ct += '; charset=utf-8'
        self._send(200, data, ct)

    def api(self, ep, q, b):
        g = lambda k, d='': (q.get(k) or [d])[0]
        if ep == 'info':
            return self._send(200, {'hostname': os.uname().nodename, 'user': os.environ.get('USER') or os.path.basename(HOME),
                                    'home': HOME, 'version': VERSION, 'kernel': os.uname().release, 'live': is_live()})
        if ep == 'sys':
            return self._send(200, sysinfo())
        if ep == 'apps':
            return self._send(200, {'apps': [public_app(a) for a in load_apps()['list']]})
        if ep == 'launch':
            launch_app(b.get('id', ''))
            return self._send(200, {'ok': 1})
        if ep == 'icon':
            p = find_icon(g('name'))
            if not p:
                return self._send(404, 'yok', 'text/plain')
            return self._send(200, open(p, 'rb').read(), mimetypes.guess_type(p)[0] or 'image/png', {'Cache-Control': 'max-age=3600'})
        if ep == 'windows':
            return self._send(200, native_windows())
        if ep == 'focus':
            if re.fullmatch(r'0x[0-9a-fA-F]+', b.get('id', '')):
                sh(['wmctrl', '-ia', b['id']])
            return self._send(200, {'ok': 1})
        if ep == 'open':
            subprocess.Popen(['xdg-open', safe(b['path'])], start_new_session=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            return self._send(200, {'ok': 1})
        if ep == 'level':
            if b.get('key') == 'get':
                return self._send(200, get_levels())
            if b.get('key') in ('vol', 'bri', 'wifi', 'bt'):
                set_level(b['key'], b.get('value'))
            return self._send(200, {'ok': 1})
        if ep == 'ui':
            set_struts(b.get('mode', 'aero'))
            return self._send(200, {'ok': 1})
        if ep == 'wifi':
            nets, seen = [], set()
            for l in sh(['nmcli', '-t', '-f', 'SSID,SIGNAL,SECURITY', 'dev', 'wifi', 'list'], 8).splitlines():
                p = l.rsplit(':', 2)
                if len(p) == 3 and p[0] and p[0] not in seen:
                    seen.add(p[0]); nets.append({'ssid': p[0].replace('\\:', ':'), 'signal': p[1], 'security': p[2]})
            return self._send(200, nets)
        if ep == 'power':
            if b.get('action') in ('shutdown', 'reboot', 'logout'):
                power(b['action'])
            return self._send(200, {'ok': 1})
        # --- dosya sistemi
        if ep == 'fs/list':
            p, items = safe(g('path', HOME)), []
            for e in os.scandir(p):
                if e.name.startswith('.'):
                    continue
                try:
                    d = e.is_dir()
                    items.append({'name': e.name, 'dir': d, 'size': 0 if d else e.stat().st_size})
                except OSError:
                    pass
            return self._send(200, {'items': items})
        if ep == 'fs/read':
            p = safe(g('path'))
            if os.path.getsize(p) > 2_000_000:
                raise ValueError('dosya çok büyük')
            return self._send(200, {'text': open(p, encoding='utf-8', errors='replace').read()})
        if ep == 'fs/raw':
            p = safe(g('path'))
            return self._send(200, open(p, 'rb').read(), mimetypes.guess_type(p)[0] or 'application/octet-stream')
        if ep == 'fs/write':
            open(safe(b['path']), 'w', encoding='utf-8').write(b.get('text', ''))
            return self._send(200, {'ok': 1})
        if ep == 'fs/mkdir':
            os.makedirs(safe(b['path']), exist_ok=False)
            return self._send(200, {'ok': 1})
        if ep == 'fs/rename':
            dst = safe(b['to'])
            if os.path.exists(dst):
                raise ValueError('bu ad zaten var')
            os.rename(safe(b['path']), dst)
            return self._send(200, {'ok': 1})
        if ep == 'fs/trash':
            trash(b['path'])
            return self._send(200, {'ok': 1})
        # --- terminal
        if ep == 'term/open':
            with TLOCK:
                TERM_N[0] += 1; tid = str(TERM_N[0])
                TERMS[tid] = Term(b.get('cols', 80), b.get('rows', 24), b.get('cwd') or HOME)
            return self._send(200, {'id': tid})
        t = TERMS.get(str(b.get('id') or g('id')))
        if ep.startswith('term/'):
            if not t:
                return self._send(200, {'data': '', 'dead': True})
            if ep == 'term/write':
                t.write(b.get('data', ''))
                return self._send(200, {'ok': 1})
            if ep == 'term/read':
                d, dead = t.read(20)
                if dead:
                    t.close(); TERMS.pop(str(g('id')), None)
                return self._send(200, {'data': d, 'dead': dead})
            if ep == 'term/resize':
                t.resize(b.get('cols', 80), b.get('rows', 24))
                return self._send(200, {'ok': 1})
            if ep == 'term/close':
                t.close(); TERMS.pop(str(b.get('id')), None)
                return self._send(200, {'ok': 1})
        return self._send(404, 'yok', 'text/plain')


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def main():
    cpu_percent()
    srv = Server(('127.0.0.1', PORT), H)
    print(f'orbixd {VERSION}: http://127.0.0.1:{PORT}/  (kabuk: {ROOT})', flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
