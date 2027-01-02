#!/usr/bin/env python3
"""orbixd — ORBIX OS arka uç servisi.

Web arayüzünü (shell/) sunar ve arayüzün gerçek sistemle konuşmasını sağlar:
dosyalar, terminal (pty), uygulama listesi/başlatma, pencere listesi, ses/parlaklık, güç.
Yalnızca standart Python kütüphanesi kullanır. Sadece 127.0.0.1 dinler.

Güvenlik: her açılışta rastgele bir token üretilir ve yalnızca index.html içine gömülür.
/api/* istekleri bu token'ı ister; Host başlığı da denetlenir (DNS rebinding'e karşı).
"""
import base64, codecs, ctypes, fcntl, glob, hashlib, json, mimetypes, os, pty, re, secrets, select, shlex, shutil
import signal, struct, subprocess, sys, termios, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, unquote, urlparse

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.realpath(os.environ.get('ORBIX_SHELL') or os.path.join(HERE, '..', 'shell'))
PORT = int(os.environ.get('ORBIX_PORT', '7777'))
TOKEN = secrets.token_urlsafe(24)
HOME = os.path.expanduser('~')
VERSION = '1.2'
LANG = (os.environ.get('LC_ALL') or os.environ.get('LC_MESSAGES') or os.environ.get('LANG') or 'en_US.UTF-8')
if LANG in ('C', 'POSIX') or LANG.startswith('C.'):
    LANG = 'en_US.UTF-8'
LL = LANG.split('.')[0].split('@')[0]            # tr_TR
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
CATMAP = [('WebBrowser', 'Internet'), ('Network', 'Internet'), ('Office', 'Office'), ('AudioVideo', 'Multimedia'), ('Audio', 'Multimedia'),
          ('Video', 'Multimedia'), ('Graphics', 'Graphics'), ('Development', 'Development'), ('Game', 'Games'),
          ('Settings', 'System'), ('System', 'System'), ('Utility', 'Utilities')]
# arayüzün kendi terminali/izleyicisi var; menüyü kalabalık eden teknik girdiler gösterilmez
SKIP_APPS = {'openbox', 'debian-xterm', 'debian-uxterm', 'xterm', 'uxterm', 'lightdm-gtk-greeter-settings', 'htop', 'calamares', 'calamares-install-debian'}


def loc(d, key):
    return d.get(f'{key}[{LL}]') or d.get(f'{key}[{LL[:2]}]') or d.get(key) or ''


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
            name = loc(d, 'Name') or os.path.basename(f)
            aid = os.path.basename(f)[:-8]
            if name in seen or 'Exec' not in d or aid in SKIP_APPS:
                continue
            if d.get('TryExec') and not shutil.which(d['TryExec']):
                continue
            seen.add(name)
            cats = d.get('Categories', '').split(';')
            cat = next((tr for k, tr in CATMAP if k in cats), 'Other')
            exe = os.path.basename(shlex.split(d['Exec'])[0]) if d['Exec'].strip() else ''
            ent = {'id': aid, 'name': name, 'icon': d.get('Icon', ''), 'cat': cat, 'desc': loc(d, 'Comment') or loc(d, 'GenericName'), 'term': d.get('Terminal') == 'true', 'exec': d['Exec'],
                   'wm': (d.get('StartupWMClass') or '').lower(), 'bin': exe.lower()}
            out.append(ent)
            by[aid] = ent
    out.sort(key=lambda e: (e['cat'], e['name'].lower()))
    _apps.update(t=time.time(), list=out, by=by)
    return _apps


def public_app(e):
    return {k: e[k] for k in ('id', 'name', 'icon', 'cat', 'desc', 'term')}


def app_args(aid):
    e = load_apps()['by'].get(aid)
    if e:
        return shlex.split(re.sub(r'%[fFuUdDnNickvm]', '', e['exec']).replace('%%', '%'))
    for d in ('/usr/bin/', '/usr/games/'):          # .desktop dosyası olmayan terminal aracı
        if re.fullmatch(r'[A-Za-z0-9][\w+.-]+', aid) and os.path.exists(d + aid):
            return [d + aid]
    raise ValueError('app not found')


def launch_app(aid):
    args = app_args(aid)
    if load_apps()['by'].get(aid, {}).get('term'):
        args = ['xterm', '-e'] + args
    subprocess.Popen(args, start_new_session=True, stdin=subprocess.DEVNULL,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=HOME)


_icon_cache = {}
ICON_DIRS = [os.path.join(HOME, '.local/share/icons/hicolor'), '/usr/share/icons/hicolor', '/usr/share/icons/Adwaita',
             '/usr/share/icons/AdwaitaLegacy', '/usr/share/icons/gnome', '/usr/share/icons/Papirus', '/usr/share/icons/breeze']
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
    for line in sh(['wmctrl', '-lGx']).splitlines():
        p = line.split(None, 8)
        if len(p) < 9 or p[1] == '-1':
            continue
        wid, cls, title = p[0], p[6], p[8]
        if 'orbix-shell' in cls.lower():
            continue
        c0, c1 = [x.lower() for x in (cls.split('.') + [''])[:2]]
        ent = next((a for a in apps if a['wm'] and a['wm'] in (c0, c1)), None) or next((a for a in apps if a['bin'] and a['bin'] in (c0, c1)), None)
        out.append({'id': wid, 'title': title, 'cls': cls, 'appid': ent['id'] if ent else '', 'icon': ent['icon'] if ent else '', 'g': [int(v) for v in p[2:6]]})
    return out


# ---------------------------------------------------------------- kabuk penceresi: tam ekran, öne çıkarma, olaylar
class XRect(ctypes.Structure):
    _fields_ = [('x', ctypes.c_short), ('y', ctypes.c_short), ('w', ctypes.c_ushort), ('h', ctypes.c_ushort)]


class XShape:
    """libXext ile pencereye şekil verir: yalnız verilen dikdörtgenler görünür ve tıklanır."""
    def __init__(self):
        self.x = ctypes.CDLL('libX11.so.6'); self.e = ctypes.CDLL('libXext.so.6')
        self.x.XOpenDisplay.restype = ctypes.c_void_p
        self.h = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)(lambda d, e: 0)
        self.x.XSetErrorHandler(self.h)               # pencere o an kapanırsa süreç ölmesin
        self.d = self.x.XOpenDisplay(None)
        if not self.d:
            raise OSError('display')
        self.x.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
        self.e.XShapeCombineRectangles.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int]
        self.e.XShapeCombineMask.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_ulong, ctypes.c_int]

    def set(self, wid, rects):
        if rects is None:
            self.e.XShapeCombineMask(self.d, wid, 0, 0, 0, 0, 0)
        else:
            a = (XRect * len(rects))(*[XRect(max(-9999, x), max(-9999, y), max(1, min(w, 16000)), max(1, min(h, 16000))) for x, y, w, h in rects])
            self.e.XShapeCombineRectangles(self.d, wid, 0, 0, 0, ctypes.byref(a), len(rects), 0, 0)
        self.x.XSync(self.d, 0)


COVER = threading.Event()


def cover():
    """Arayüz ilk karesini çizene kadar ekranı açılış rengiyle örter (tarayıcının boş sayfası görünmesin)."""
    try:
        X = ctypes.CDLL('libX11.so.6')
        X.XOpenDisplay.restype = ctypes.c_void_p
        d = X.XOpenDisplay(None)
        if not d:
            return
        V, L, I, U = ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_uint
        X.XDefaultRootWindow.argtypes = [V]; X.XDefaultRootWindow.restype = L
        X.XCreateSimpleWindow.argtypes = [V, L, I, I, U, U, U, L, L]; X.XCreateSimpleWindow.restype = L
        X.XStoreName.argtypes = [V, L, ctypes.c_char_p]
        for f in (X.XMapRaised, X.XRaiseWindow, X.XDestroyWindow): f.argtypes = [V, L]
        X.XSync.argtypes = [V, I]; X.XCloseDisplay.argtypes = [V]

        class Attr(ctypes.Structure):       # XSetWindowAttributes: yalnız override_redirect kullanılır
            _fields_ = [('a', L * 4), ('b', I * 4), ('c', L * 2), ('save_under', I), ('ev', ctypes.c_long * 2), ('override', I), ('cmap', L), ('cur', L)]
        X.XChangeWindowAttributes.argtypes = [V, L, L, V]
        w = X.XCreateSimpleWindow(d, X.XDefaultRootWindow(d), 0, 1, 16000, 16000, 0, 0, 0x05060a)
        at = Attr(); at.override = 1
        X.XChangeWindowAttributes(d, w, 1 << 9, ctypes.byref(at))
        X.XMapRaised(d, w)      # en üst 1 piksel açık: tümüyle örtülen pencereyi Chromium çizmeyi bırakıyor
        t = time.time()
        while not COVER.wait(.04) and time.time() - t < 15:
            X.XRaiseWindow(d, w); X.XSync(d, 0)
        X.XDestroyWindow(d, w); X.XSync(d, 0); X.XCloseDisplay(d)
    except Exception:
        pass


OV = {'lock': threading.Lock(), 'x': None, 'up': False}


def shell_wid():
    for l in sh(['wmctrl', '-lx']).splitlines():
        p = l.split(None, 3)
        if len(p) > 2 and 'orbix-shell' in p[2].lower():
            return p[0]
    return None


def overlay(rects):
    """rects: None = kabuk en altta; 'full' = tümüyle önde; liste = önde ama yalnız bu dikdörtgenler görünür."""
    with OV['lock']:
        wid = shell_wid()
        if not wid:
            return
        if OV['x'] is None:
            OV['x'] = XShape()
        up = rects is not None
        if isinstance(rects, list):
            rects = [[int(v) for v in r[:4]] for r in rects[:3000]]
        # önce şekil, sonra yükselt; inerken tersi: arada masaüstü parlaması olmaz
        if up:
            OV['x'].set(int(wid, 16), None if rects == 'full' else rects)
            if not OV['up']:
                sh(['wmctrl', '-i', '-r', wid, '-b', 'remove,below'])
            sh(['xdotool', 'windowraise', wid])
            if not OV['up'] and rects != 'full':      # openbox katman değişince şekli sıfırlar: yeniden uygula
                OV['x'].set(int(wid, 16), None); OV['x'].set(int(wid, 16), rects)
        elif OV['up']:
            sh(['wmctrl', '-i', '-r', wid, '-b', 'add,below'])
            OV['x'].set(int(wid, 16), None)
        OV['up'] = up
        OV['gen'] = gen = OV.get('gen', 0) + 1
    if up and rects != 'full':
        # Chromium pencere durumu değişince şekli kendisi sıfırlayabiliyor: kısa süre sonra bir daha uygula
        def again():
            for t in (.12, .3):
                time.sleep(t)
                with OV['lock']:
                    if OV['gen'] != gen:
                        return
                    OV['x'].set(int(wid, 16), rects)
        threading.Thread(target=again, daemon=True).start()


def set_wallpaper(png):
    """Kök pencereye arayüzdekiyle aynı duvar kağıdını koyar: kabuk şekilliyken ve açılırken arada siyahlık olmaz."""
    f = os.path.join(HOME, '.cache/orbix/wallpaper.png')
    os.makedirs(os.path.dirname(f), exist_ok=True)
    open(f, 'wb').write(png)
    sh(['feh', '--no-fehbg', '--bg-scale', f], 10)


def fit_shell(geo=None):
    """Kabuğu ekranın tamamına oturtur (openbox kenar payı uygular; çözünürlük sonradan değişebilir)."""
    if not geo:
        m = re.search(r'(\d+), *(\d+)', sh(['xprop', '-root', '_NET_DESKTOP_GEOMETRY']))
        geo = m.groups() if m else None
    if not geo:
        return
    for l in sh(['wmctrl', '-lGx']).splitlines():
        p = l.split(None, 7)
        if len(p) > 6 and 'orbix-shell' in p[6].lower() and ([int(v) for v in p[4:6]] != [int(geo[0]), int(geo[1])] or max(int(p[2]), int(p[3])) > 1):
            sh(['wmctrl', '-i', '-r', p[0], '-b', 'remove,maximized_vert,maximized_horz'])
            sh(['wmctrl', '-i', '-r', p[0], '-e', f'0,0,0,{geo[0]},{geo[1]}'])


EV = {'cv': threading.Condition(), 'n': 0, 'wins': {'ev': 'wins', 'wins': [], 'shell': True}, 'disks': 0, 'apps': 0, 'store': None, 'cmd': (0, '')}


def emit(**kw):
    with EV['cv']:
        EV.update(kw)
        EV['n'] += 1
        EV['cv'].notify_all()


def watch_windows():
    """Pencere listesi/odak/çözünürlük değişimini X'ten dinler; yoklama yok, işlemci harcamaz."""
    while True:
        try:
            p = subprocess.Popen(['stdbuf', '-oL', 'xprop', '-spy', '-root', '_NET_CLIENT_LIST', '_NET_ACTIVE_WINDOW', '_NET_DESKTOP_GEOMETRY'], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, bufsize=0)
        except OSError:
            return
        act, dirty, buf = '', False, b''
        while True:
            # art arda gelen olayları tek seferde işle
            r, _, _ = select.select([p.stdout], [], [], 0.05 if dirty else 5)
            if r:
                d = os.read(p.stdout.fileno(), 65536)
                if not d:
                    break
                dirty = True
                buf = (buf + d)[-20000:]
                m = re.findall(rb'_NET_ACTIVE_WINDOW[^\n]*?(0x[0-9a-f]+)[^\n]*\n', buf)
                if m: act = m[-1].decode()
                buf = buf[buf.rfind(b'\n') + 1:]
                continue
            if dirty:
                fit_shell()
            dirty = False
            wid = shell_wid()
            w = {'ev': 'wins', 'wins': native_windows(), 'shell': bool(wid and act and int(wid, 16) == int(act, 16)) or not act or int(act, 16) == 0}
            if w != EV['wins']:
                emit(wins=w)
        time.sleep(1)


def watch_disks():
    """Disk takma/çıkarma: yalnız /proc okunur (çok ucuz), değişince arayüze haber verilir."""
    last, amt = None, None
    while True:
        # uygulama kuruldu/kaldırıldı mı (mağazadan ya da terminalden apt ile)
        try:
            m = os.stat('/usr/share/applications').st_mtime_ns
        except OSError:
            m = 0
        if amt is not None and m != amt:
            load_apps(True); _icon_cache.clear(); emit(apps=EV['apps'] + 1)
        amt = m
        try:
            now = open('/proc/partitions').read() + ''.join(l.split(' - ')[0].split(' ', 4)[4] for l in open('/proc/self/mountinfo') if ' - ' in l)
        except Exception:
            now = ''
        if last is not None and now != last:
            emit(disks=EV['disks'] + 1)
        last = now
        time.sleep(1.5)


# ---------------------------------------------------------------- mağaza
STORE_DIR = os.environ.get('ORBIX_STORE', '/usr/share/orbix/store')
PKG_HELPER = ['pkexec', '/usr/local/lib/orbix/orbix-pkg'] if os.geteuid() else ['/usr/local/lib/orbix/orbix-pkg']
PKG_RE = re.compile(r'[a-z0-9][a-z0-9+.-]{1,80}')
SJ = {'cv': threading.Condition(), 'q': [], 'cur': None, 'on': False}
_dpkg = {'m': 0, 'v': {}}
AENV = dict(os.environ, LC_ALL='C.UTF-8')


def installed():
    """kurulu paketler {ad: sürüm}; dpkg durum dosyası değişmedikçe yeniden okunmaz"""
    try:
        m = os.stat('/var/lib/dpkg/status').st_mtime_ns
    except OSError:
        return {}
    if m != _dpkg['m']:
        v, name, ok = {}, None, False
        with open('/var/lib/dpkg/status', encoding='utf-8', errors='replace') as f:
            for l in f:
                if l.startswith('Package: '): name, ok = l[9:-1], False
                elif l.startswith('Status: '): ok = l.endswith(' installed\n')
                elif l.startswith('Version: ') and ok: v[name] = l[9:-1]
        _dpkg.update(m=m, v=v)
    return _dpkg['v']


def store_emit():
    c = SJ['cur']
    emit(store={'ev': 'store', 'job': dict(c) if c else None, 'queue': [dict(x) for x in SJ['q']]})


def store_worker():
    while True:
        with SJ['cv']:
            while not SJ['q']:
                SJ['cur'] = None
                if not SJ['cv'].wait(20):       # boşta kalınca iş parçacığı kapanır
                    if not SJ['q']:
                        SJ['on'] = False
                        return
            j = SJ['cur'] = SJ['q'].pop(0)
        j.update(pct=0, stage='wait'); store_emit()
        err = 'failed'
        try:
            p = subprocess.Popen(PKG_HELPER + [j['action']] + ([j['pkg']] + store_sides(j['pkg'], j['action']) if j['pkg'] else []), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, errors='replace')
            last = 0
            for l in p.stdout:
                f = l.split(None, 2)
                if f and f[0] == 'P' and len(f) > 2:
                    j.update(pct=int(f[1]), stage=f[2].strip())
                    if time.time() - last > .15: last = time.time(); store_emit()
                elif f and f[0] == 'E': err = f[1]; j['detail'] = f[2].strip() if len(f) > 2 else ''
                elif f and f[0] == 'OK': err = ''
            p.wait()
        except Exception as e:
            j['detail'] = str(e)
        j.update(done=True, error=err, pct=100)
        if j['action'] == 'refresh' or not err: _upd['t'] = 0
        load_apps(True); _icon_cache.clear()
        store_emit()
        emit(apps=EV['apps'] + 1)


def store_op(action, pkg):
    if action not in ('install', 'remove', 'upgrade', 'refresh') or (action in ('install', 'remove') and not PKG_RE.fullmatch(pkg)):
        raise ValueError('unknown action')
    with SJ['cv']:
        if not any(x['pkg'] == pkg and x['action'] == action for x in SJ['q'] + ([SJ['cur']] if SJ['cur'] and not SJ['cur'].get('done') else [])):
            SJ['q'].append({'pkg': pkg, 'action': action, 'pct': 0, 'stage': 'wait', 'id': time.time_ns()})
        if not SJ['on']:
            SJ['on'] = True
            threading.Thread(target=store_worker, daemon=True).start()
        SJ['cv'].notify_all()
    store_emit()


def have_lists():
    return bool(glob.glob('/var/lib/apt/lists/*_Packages*'))


def sdb(q, a=()):
    """paket veritabanı diskten okunur, bellekte tutulmaz"""
    import sqlite3
    try:
        db = sqlite3.connect('file:%s/paket.db?mode=ro&immutable=1' % STORE_DIR, uri=True)
    except sqlite3.Error:
        return []
    try:
        return db.execute(q, a).fetchall()
    except sqlite3.Error:
        return []
    finally:
        db.close()


def store_lang():
    l = LL[:2]
    return l if l in ('tr', 'de', 'fr', 'es') else ''


CARD = "SELECT k.id, k.cur, k.pkg, k.name, coalesce(c.sum, k.sum), k.cat, k.size, k.n FROM kart k LEFT JOIN cev c ON c.id = k.id AND c.lang = ? "


def cards(rows, hit=None):
    return [dict(zip(('cur', 'pkg', 'name', 'sum', 'cat', 'size', 'n'), r[1:]), hit=(hit or {}).get(r[0], '')) for r in rows]


def store_sides(pkg, action='install'):
    """Yükle'ye basınca uygulamayla birlikte gidecek yan paketler: veri, eklenti, tema ve sistem dilindeki dil paketi"""
    r = sdb('SELECT id, src FROM kart WHERE pkg = ?', (pkg,))
    if not r:
        return []
    inst, l = installed(), store_lang()
    own = [p for p, in sdb("SELECT pkg FROM pk WHERE card = ? AND ek = '1'", (r[0][0],))]
    dil = [p for p, e in sdb("SELECT pkg, ek FROM pk WHERE src = ? AND length(ek) = 2", (r[0][1],)) if e == l or action == 'remove']
    if action == 'remove':      # dil paketi aynı kaynaktan başka uygulama (ör. LibreOffice Calc) kuruluysa kalır
        if any(p in inst for p, in sdb('SELECT pkg FROM kart WHERE src = ? AND pkg != ?', (r[0][1], pkg))):
            dil = []
        return [p for p in own + dil if p in inst][:50]
    return [p for p in own + dil if p not in inst][:50]


def store_list(cat, off):
    n = sdb('SELECT count(*) FROM kart WHERE cat = ?', (cat,))
    return {'n': n[0][0] if n else 0, 'r': cards(sdb(CARD + 'WHERE k.cat = ? ORDER BY k.id LIMIT 60 OFFSET ?', (store_lang(), cat, max(0, off))))}


def store_mine():
    """kullanıcının kurduğu (bağımlılık olarak gelmemiş) programlar"""
    inst = installed()
    try:
        with open('/var/lib/apt/extended_states', encoding='utf-8') as f:
            auto = set(re.findall(r'^Package: (\S+)\n(?:Architecture: \S+\n)?Auto-Installed: 1', f.read(), re.M))
    except OSError:
        auto = set()
    return {'r': cards([r for r in sdb(CARD + "WHERE k.cur = '' AND k.cat NOT IN ('Libraries', 'System') ORDER BY k.name COLLATE NOCASE", (store_lang(),)) if r[2] in inst and r[2] not in auto])}


def store_search(q):
    """Bütün Debian paketlerinde arama; yan paket aranırsa ait olduğu uygulama bulunur. İnternet gerekmez."""
    words = re.findall(r'[\w+.-]+', q.lower())[:4]
    if not words:
        return {'r': []}
    w0, best, l = '-'.join(words), {}, store_lang()
    esc_ = lambda w: '%' + re.sub(r'([%_\\])', r'\\\1', w) + '%'
    cond = ' AND '.join(["(pkg LIKE ? ESCAPE '\\' OR sum LIKE ? ESCAPE '\\')"] * len(words)); arg = [esc_(w) for w in words for _ in (0, 1)]
    rows = [(c, p, 1) for c, p in sdb('SELECT card, pkg FROM pk WHERE ' + cond, arg)]
    if l:
        rows += [(c, '', 0) for c, in sdb('SELECT id FROM cev WHERE lang = ? AND ' + ' AND '.join(["sum LIKE ? ESCAPE '\\'"] * len(words)), [l] + [esc_(w) for w in words])]
    for c, p, _ in rows:
        k = (0 if p == w0 or p == words[0] else 1 if p.startswith(w0) else 2 if w0 in p else 3, len(p))
        if c not in best or k < best[c][0]:
            best[c] = (k, p)
    ids = sorted(best, key=lambda c: (best[c][0][0], c))[:90]
    if not ids:
        return {'r': []}
    R = {r[0]: r for r in sdb(CARD + 'WHERE k.id IN (%s)' % ','.join('?' * len(ids)), [l] + ids)}
    return {'n': len(best), 'r': cards([R[c] for c in ids if c in R], {c: best[c][1] for c in ids if best[c][0][0] < 3 and c in R and best[c][1] != R[c][2] and not R[c][2].startswith(words[0])})}


def store_card(pkg):
    """uygulama sayfası: açıklama + içindeki yan paketler"""
    import zlib
    l = store_lang()
    k = sdb(CARD + 'JOIN pk p ON p.card = k.id WHERE p.pkg = ?', (l, pkg))
    if not k:
        return None
    i, r, inst = k[0][0], cards(k)[0], installed()
    d = (sdb('SELECT d FROM cev WHERE id = ? AND lang = ? AND length(d) > 20', (i, l)) if l else []) or sdb('SELECT d FROM metin WHERE id = ?', (i,))
    x = sdb('SELECT isize, ver, url FROM kart WHERE id = ?', (i,))[0]
    with_ = set(store_sides(r['pkg']))
    r.update(desc=zlib.decompress(d[0][0]).decode('utf-8', 'replace') if d else '', isize=x[0], ver=x[1], url=x[2],
             sides=[{'pkg': p, 'sum': s, 'size': z, 'inst': p in inst, 'ek': p in with_ or e == 'd'} for p, s, z, e in sdb('SELECT pkg, sum, size, ek FROM pk WHERE card = ? AND pkg != ?', (i, r['pkg']))])
    return r


def store_info(pkg):
    if not PKG_RE.fullmatch(pkg):
        raise ValueError('not found')
    r = {'inst': installed().get(pkg), 'lists': have_lists(), 'size': 0, 'n': 0}
    if r['lists']:
        t = subprocess.run(['/usr/bin/apt-cache', 'show', '--no-all-versions', pkg], capture_output=True, text=True, timeout=20, env=AENV).stdout
        g = lambda k: (re.search(r'^%s: (.*)$' % k, t, re.M) or [0, ''])[1]
        r.update(ver=g('Version'), url=g('Homepage'), section=g('Section'), isize=int(g('Installed-Size') or 0) * 1024, sum=g('Description(?:-en)?'))
        if not r['inst']:     # bağımlılıklarla birlikte gerçek indirme boyutu
            u = subprocess.run(['/usr/bin/apt-get', '-qq', '-y', '--print-uris', 'install', pkg] + store_sides(pkg), capture_output=True, text=True, timeout=30, env=AENV).stdout
            z = re.findall(r"^'[^']+' \S+ (\d+)", u, re.M)
            if not z:
                u = subprocess.run(['/usr/bin/apt-get', '-qq', '-y', '--print-uris', 'install', pkg], capture_output=True, text=True, timeout=30, env=AENV).stdout
                z = re.findall(r"^'[^']+' \S+ (\d+)", u, re.M)
            r.update(size=sum(map(int, z)), n=len(z))
            # diskte kaplayacağı yer de yan paketler dahil hesaplanır
            nm = re.findall(r"^'[^']+' ([^_\s]+)_\S+ \d+", u, re.M)[:900]
            if nm:
                t = subprocess.run(['/usr/bin/apt-cache', 'show', '--no-all-versions'] + nm, capture_output=True, text=True, timeout=30, env=AENV).stdout
                r['isize'] = sum(map(int, re.findall(r'^Installed-Size: (\d+)', t, re.M))) * 1024
        else:
            own = [pkg] + [x for x, in sdb('SELECT p.pkg FROM pk p JOIN kart k ON k.id = p.card WHERE k.pkg = ?', (pkg,)) if x != pkg and x in installed()]
            t = subprocess.run(['dpkg-query', '-W', '-f', '${Installed-Size}\\n'] + own, capture_output=True, text=True, env=AENV).stdout
            r['isize'] = sum(int(x) for x in t.split() if x.isdigit()) * 1024
    # açılabilir mi: paketin .desktop dosyası ya da aynı adlı komutu
    if r['inst']:
        fl = subprocess.run(['dpkg', '-L', pkg], capture_output=True, text=True, env=AENV).stdout
        ids = [x for x in re.findall(r'/usr/share/applications/(\S+)\.desktop', fl) if x in load_apps()['by']]
        r['open'] = (pkg if pkg in ids else ids[0]) if ids else ''
        b = re.findall(r'^/usr/(?:bin|games)/(\S+)$', fl, re.M)      # adı farklı olan komutlar da açılabilsin
        r['cli'] = '' if ids or not b else pkg if pkg in b else min(b, key=lambda x: (x[:3] != pkg[:3], len(x)))
    return r


_upd = {'t': 0, 'r': []}


def store_updates():
    if time.time() - _upd['t'] > 300:
        t = subprocess.run(['/usr/bin/apt-get', '-s', '-qq', 'upgrade'], capture_output=True, text=True, timeout=60, env=AENV).stdout if have_lists() else ''
        _upd.update(t=time.time(), r=[{'pkg': a, 'old': b, 'new': c} for a, b, c in re.findall(r'^Inst (\S+) \[([^\]]+)\] \((\S+)', t, re.M)])
    return {'lists': have_lists(), 'r': _upd['r']}


# ---------------------------------------------------------------- terminal
class Term:
    def __init__(self, cols, rows, cwd, argv=None):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            for sg in (signal.SIGINT, signal.SIGQUIT, signal.SIGPIPE, signal.SIGXFSZ, signal.SIGTSTP):
                signal.signal(sg, signal.SIG_DFL)      # oturum betiği arka planda başlattığı için SIGINT yok sayılı gelir: Ctrl+C çalışsın
            try:
                os.chdir(cwd if os.path.isdir(cwd) else HOME)
            except Exception:
                pass
            env = dict(os.environ, TERM='xterm-256color', COLORTERM='truecolor')
            shell = os.environ.get('SHELL') or '/bin/bash'
            if argv:   # uygulama kapanınca kabuk açık kalsın
                os.execvpe(shell, [shell, '-c', shlex.join(argv) + '; exec ' + shlex.quote(shell)], env)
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
        bt_power(bool(value))


def user_dirs():
    r = {}
    try:
        for k, v in re.findall(r'^XDG_(\w+)_DIR="(.*)"', open(os.path.join(HOME, '.config/user-dirs.dirs'), encoding='utf-8').read(), re.M):
            r[k] = v.replace('$HOME', HOME)
    except Exception:
        pass
    d = {n: r.get(k) or os.path.join(HOME, f) for n, k, f in (('desk', 'DESKTOP', 'Desktop'), ('doc', 'DOCUMENTS', 'Documents'), ('down', 'DOWNLOAD', 'Downloads'), ('img', 'PICTURES', 'Pictures'))}
    return {k: v if os.path.isdir(v) else '' for k, v in d.items()}


def set_struts(mode):
    """Arayüz moduna göre openbox'ın ayırdığı üst/alt boşluğu (maksimize pencereler için) günceller."""
    top, bottom = {'aero': (30, 98), 'minimal': (30, 0), 'classic': (0, 44)}.get(mode, (30, 0))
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


# ---------------------------------------------------------------- Wi-Fi (NetworkManager)
def run(cmd, timeout=15):
    """(dönüş kodu, çıktı) — komut yoksa ya da zaman aşımında (127, '')."""
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
        return r.returncode, (r.stdout + ('\n' + r.stderr if r.returncode and r.stderr else '')).strip()
    except FileNotFoundError:
        return 127, 'command not found: ' + cmd[0]
    except subprocess.TimeoutExpired:
        return 124, 'timed out'
    except Exception as e:
        return 1, str(e)


def nm_split(line):
    """nmcli -t çıktısını ':' ile böler ('\\:' kaçışını korur)."""
    parts, cur, esc = [], '', False
    for ch in line:
        if esc:
            cur += ch; esc = False
        elif ch == '\\':
            esc = True
        elif ch == ':':
            parts.append(cur); cur = ''
        else:
            cur += ch
    parts.append(cur)
    return parts


def wifi_iface():
    rc, out = run(['nmcli', '-t', '-f', 'DEVICE,TYPE', 'dev'], 5)
    for l in out.splitlines():
        p = nm_split(l)
        if len(p) >= 2 and p[1] == 'wifi':
            return p[0]
    return None


def wifi_status():
    if not shutil.which('nmcli'):
        return {'available': False, 'enabled': False, 'active': None, 'nets': []}
    iface = wifi_iface()
    rc, out = run(['nmcli', 'radio', 'wifi'], 5)
    active = None
    rc, ac = run(['nmcli', '-t', '-f', 'NAME,TYPE', 'connection', 'show', '--active'], 5)
    for l in ac.splitlines():
        q = nm_split(l)
        if len(q) >= 2 and q[1] == '802-11-wireless':
            active = q[0]
    return {'available': iface is not None, 'enabled': out.strip() == 'enabled', 'iface': iface, 'active': active}


def wifi_list():
    st = wifi_status()
    st['nets'] = []
    if not st['available'] or not st['enabled']:
        return st
    rc, out = run(['nmcli', '-t', '-f', 'IN-USE,SSID,SIGNAL,SECURITY', 'dev', 'wifi', 'list', '--rescan', 'auto'], 20)
    best = {}
    for l in out.splitlines():
        p = nm_split(l)
        if len(p) < 4 or not p[1]:
            continue
        n = {'ssid': p[1], 'signal': int(p[2] or 0), 'security': p[3] if p[3] != '--' else '', 'active': p[0] == '*'}
        if n['ssid'] not in best or n['active'] or (n['signal'] > best[n['ssid']]['signal'] and not best[n['ssid']]['active']):
            best[n['ssid']] = n
    st['nets'] = sorted(best.values(), key=lambda n: (not n['active'], -n['signal']))
    st['active'] = next((n['ssid'] for n in st['nets'] if n['active']), st.get('active'))
    return st


def wifi_connect(ssid, password):
    if not ssid:
        raise ValueError('no network name')
    cmd = ['nmcli', '--wait', '30', 'dev', 'wifi', 'connect', ssid]
    if password:
        cmd += ['password', password]
    rc, out = run(cmd, 45)
    if rc:
        raise ValueError(out.splitlines()[-1] if out else 'could not connect')
    return {'ok': 1}


def wifi_disconnect():
    iface = wifi_iface()
    if not iface:
        raise ValueError('no Wi-Fi device')
    rc, out = run(['nmcli', 'dev', 'disconnect', iface], 15)
    if rc:
        raise ValueError(out)
    return {'ok': 1}


# ---------------------------------------------------------------- Bluetooth (BlueZ)
MAC = re.compile(r'^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$')
_bt_scan = {'on': False}


def bt_status():
    if not shutil.which('bluetoothctl'):
        return {'available': False, 'powered': False}
    rc, out = run(['bluetoothctl', 'show'], 6)
    if rc or 'Powered' not in out:
        return {'available': False, 'powered': False}
    return {'available': True, 'powered': 'Powered: yes' in out, 'scanning': _bt_scan['on']}


def bt_devices():
    rc, out = run(['bluetoothctl', 'devices'], 6)
    devs = []
    for l in out.splitlines()[:40]:
        m = re.match(r'Device\s+(\S+)\s+(.*)', l)
        if not m or not MAC.match(m.group(1)):
            continue
        rc2, info = run(['bluetoothctl', 'info', m.group(1)], 4)
        devs.append({'mac': m.group(1), 'name': m.group(2).strip(),
                     'paired': 'Paired: yes' in info, 'connected': 'Connected: yes' in info,
                     'icon': (re.search(r'Icon:\s*(\S+)', info) or [0, ''])[1]})
    devs.sort(key=lambda d: (not d['connected'], not d['paired'], d['name'].lower()))
    return devs


def bt_power(on):
    if on:
        run(['rfkill', 'unblock', 'bluetooth'], 5)
    run(['bluetoothctl', 'power', 'on' if on else 'off'], 8)


def bt_scan():
    if _bt_scan['on']:
        return
    _bt_scan['on'] = True

    def go():
        try:
            run(['bluetoothctl', '--timeout', '8', 'scan', 'on'], 14)
        finally:
            _bt_scan['on'] = False
    threading.Thread(target=go, daemon=True).start()


def bt_action(mac, action):
    if not MAC.match(mac or ''):
        raise ValueError('invalid address')
    if action == 'connect':
        run(['bluetoothctl', 'trust', mac], 6)
        rc, info = run(['bluetoothctl', 'info', mac], 4)
        if 'Paired: yes' not in info:
            rc, out = run(['bluetoothctl', 'pair', mac], 30)
            if rc and 'AlreadyExists' not in out:
                raise ValueError('could not pair: ' + (out.splitlines()[-1] if out else ''))
        rc, out = run(['bluetoothctl', 'connect', mac], 25)
        if rc:
            raise ValueError('could not connect: ' + (out.splitlines()[-1] if out else ''))
    elif action in ('disconnect', 'remove'):
        rc, out = run(['bluetoothctl', action, mac], 12)
        if rc:
            raise ValueError(out)
    else:
        raise ValueError('unknown action')
    return {'ok': 1}


# ---------------------------------------------------------------- diskler (lsblk + udisks2)
def disks():
    rc, out = run(['lsblk', '-J', '-b', '-o', 'NAME,PATH,SIZE,TYPE,FSTYPE,LABEL,MOUNTPOINTS,RM,HOTPLUG,MODEL,TRAN,PKNAME'], 6)
    try:
        tree = json.loads(out)['blockdevices']
    except Exception:
        return []
    res = []

    def walk(d, parent=None):
        mps = [m for m in (d.get('mountpoints') or []) if m]
        rem = bool(d.get('rm') in (True, '1', 1) or d.get('hotplug') in (True, '1', 1) or (parent or {}).get('_rem'))
        d['_rem'] = rem
        fs = d.get('fstype')
        kids = d.get('children') or []
        if d.get('type') in ('part', 'disk', 'crypt') and fs and fs not in ('swap', 'linux_raid_member', 'LVM2_member', 'crypto_LUKS', 'squashfs'):
            hidden = any(m == '/' or m.startswith('/boot') or m.startswith('/run/live') or m.startswith('/usr') or m.startswith('/var') or m == '[SWAP]' for m in mps)
            if not hidden:
                model = (d.get('model') or (parent or {}).get('model') or '').strip()
                res.append({'path': d['path'], 'name': d.get('label') or model or d['name'], 'size': int(d.get('size') or 0),
                            'fstype': fs, 'mount': mps[0] if mps else '', 'removable': rem, 'model': model,
                            'tran': d.get('tran') or (parent or {}).get('tran') or ''})
        for k in kids:
            walk(k, d)
    for d in tree:
        if d.get('type') in ('loop', 'rom') and not d.get('fstype'):
            continue
        walk(d)
    return res


def disk_check(path):
    if path not in [d['path'] for d in disks()]:
        raise ValueError('device not found')


def disk_mount(path):
    disk_check(path)
    rc, out = run(['udisksctl', 'mount', '-b', path, '--no-user-interaction'], 30)
    m = re.search(r' at (.+?)\.?$', out)
    if rc and 'AlreadyMounted' not in out:
        raise ValueError(out.splitlines()[-1] if out else 'could not mount')
    if m:
        return {'mount': m.group(1).strip()}
    cur = next((d['mount'] for d in disks() if d['path'] == path), '')
    return {'mount': cur}


def disk_unmount(path, eject=False):
    disk_check(path)
    rc, out = run(['udisksctl', 'unmount', '-b', path, '--no-user-interaction'], 30)
    if rc and 'NotMounted' not in out:
        raise ValueError(out.splitlines()[-1] if out else 'could not unmount (in use?)')
    if eject:
        rc, parent = run(['lsblk', '-no', 'PKNAME', path], 4)
        parent = parent.strip().splitlines()[0] if parent.strip() else ''
        if parent:
            run(['udisksctl', 'power-off', '-b', '/dev/' + parent, '--no-user-interaction'], 15)
    return {'ok': 1}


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
        if 'Cache-Control' not in (extra or {}):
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
                        return self._send(413, 'too large', 'text/plain')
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

    # ---- websocket (RFC 6455, sunucu tarafı): olaylar ve terminal
    def websocket(self, ch, tid):
        key = self.headers.get('Sec-WebSocket-Key')
        term = TERMS.get(tid) if ch == 'term' else None
        if not key or (ch == 'term' and not term) or ch not in ('term', 'events'):
            return self._send(400, 'ws', 'text/plain')
        self.send_response(101)
        self.send_header('Upgrade', 'websocket'); self.send_header('Connection', 'Upgrade')
        self.send_header('Sec-WebSocket-Accept', base64.b64encode(hashlib.sha1((key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode())
        self.end_headers()
        self.close_connection = True
        open_, lock = [True], threading.Lock()

        def send(data, op=1):
            n = len(data)
            head = bytes([0x80 | op]) + (bytes([n]) if n < 126 else b'\x7e' + struct.pack('>H', n) if n < 65536 else b'\x7f' + struct.pack('>Q', n))
            with lock:
                self.wfile.write(head + data); self.wfile.flush()

        def reader():
            msg = b''
            try:
                while open_[0]:
                    h = self.rfile.read(2)
                    if len(h) < 2: break
                    n = h[1] & 127
                    if n == 126: n = struct.unpack('>H', self.rfile.read(2))[0]
                    elif n == 127: n = struct.unpack('>Q', self.rfile.read(8))[0]
                    if n > 20_000_000 or not h[1] & 128: break
                    mask, d = self.rfile.read(4), self.rfile.read(n)
                    d = (int.from_bytes(d, 'big') ^ int.from_bytes((mask * (n // 4 + 1))[:n], 'big')).to_bytes(n, 'big') if n else b''
                    op = h[0] & 15
                    if op == 8: break
                    if op == 9: send(d, 10); continue
                    if op == 10: continue
                    msg += d
                    if h[0] & 128:
                        if term and msg: term.write(msg.decode('utf-8', 'replace'))
                        msg = b''
            except Exception:
                pass
            open_[0] = False
            with EV['cv']: EV['cv'].notify_all()
            if term:
                with term.cv: term.cv.notify_all()
        threading.Thread(target=reader, daemon=True).start()
        try:
            if term:
                while open_[0]:
                    d, dead = term.read(20)
                    if d: send(d.encode())
                    if dead: break
            else:
                wins, dk, ap, stv, cm = None, EV['disks'], EV['apps'], EV['store'], EV['cmd']
                while open_[0]:
                    with EV['cv']:
                        if EV['wins'] is wins and EV['disks'] == dk and EV['apps'] == ap and EV['store'] is stv and EV['cmd'] is cm:
                            EV['cv'].wait(30)
                        w, k, a, st, c = EV['wins'], EV['disks'], EV['apps'], EV['store'], EV['cmd']
                    if c is not cm: cm = c; send(json.dumps({'ev': 'cmd', 'cmd': c[1]}).encode())
                    if a != ap: ap = a; send(b'{"ev":"apps"}')
                    if st is not stv: stv = st; send(json.dumps(st).encode())
                    if w is not wins: wins = w; send(json.dumps(w).encode())
                    if k != dk: dk = k; send(b'{"ev":"disks"}')
            send(b'\x03\xe8', 8)
        except OSError:
            pass
        open_[0] = False

    def static(self, path):
        if path in ('/', ''):
            path = '/index.html'
        root = ROOT
        if path.startswith('/store/'):
            root, path = os.path.realpath(STORE_DIR), path[7:]
        fp = os.path.realpath(os.path.join(root, path.lstrip('/')))
        if not (fp == root or fp.startswith(root + os.sep)) or not os.path.isfile(fp):
            return self._send(404, 'not found', 'text/plain')
        data = open(fp, 'rb').read()
        if fp.endswith('index.html'):
            data = data.replace(b'__ORBIX_TOKEN__', TOKEN.encode()).replace(b'__ORBIX_LANG__', LL.encode())
        ct = mimetypes.guess_type(fp)[0] or 'application/octet-stream'
        if ct.startswith('text/') or ct in ('application/javascript', 'application/json'):
            ct += '; charset=utf-8'
        self._send(200, data, ct, {'Cache-Control': 'max-age=86400'} if path.startswith('/icons/') and root != ROOT else None)

    def api(self, ep, q, b):
        g = lambda k, d='': (q.get(k) or [d])[0]
        if ep == 'info':
            return self._send(200, {'hostname': os.uname().nodename, 'user': os.environ.get('USER') or os.path.basename(HOME),
                                    'home': HOME, 'version': VERSION, 'kernel': os.uname().release, 'live': is_live(), 'dirs': user_dirs()})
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
                return self._send(404, 'not found', 'text/plain')
            return self._send(200, open(p, 'rb').read(), mimetypes.guess_type(p)[0] or 'image/png', {'Cache-Control': 'max-age=3600'})
        if ep == 'ws':
            return self.websocket(g('ch'), g('id'))
        if ep == 'overlay':
            r = b.get('rects')
            overlay(r if r is None or r == 'full' or isinstance(r, list) else None)
            return self._send(200, {'ok': 1})
        if ep == 'fit':
            fit_shell()
            return self._send(200, {'ok': 1})
        if ep == 'painted':
            COVER.set()
            return self._send(200, {'ok': 1})
        if ep == 'wallpaper':
            set_wallpaper(base64.b64decode(b.get('png', '')))
            return self._send(200, {'ok': 1})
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
            return self._send(200, wifi_list())
        if ep == 'wifi/status':
            return self._send(200, wifi_status())
        if ep == 'wifi/connect':
            return self._send(200, wifi_connect(b.get('ssid', ''), b.get('password', '')))
        if ep == 'wifi/disconnect':
            return self._send(200, wifi_disconnect())
        if ep == 'bt/status':
            return self._send(200, bt_status())
        if ep == 'bt/devices':
            return self._send(200, bt_devices())
        if ep == 'bt/scan':
            bt_scan()
            return self._send(200, {'ok': 1})
        if ep == 'bt/action':
            return self._send(200, bt_action(b.get('mac', ''), b.get('action', '')))
        if ep == 'disks':
            return self._send(200, disks())
        if ep == 'disks/mount':
            return self._send(200, disk_mount(b.get('path', '')))
        if ep == 'disks/unmount':
            return self._send(200, disk_unmount(b.get('path', ''), bool(b.get('eject'))))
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
                raise ValueError('file is too large')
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
                raise ValueError('this name already exists')
            os.rename(safe(b['path']), dst)
            return self._send(200, {'ok': 1})
        if ep == 'fs/trash':
            trash(b['path'])
            return self._send(200, {'ok': 1})
        # --- mağaza
        if ep == 'store/state':
            c = SJ['cur']
            return self._send(200, {'inst': sorted(installed()), 'live': is_live(), 'lists': have_lists(), 'job': c if c and not c.get('done') else None, 'queue': SJ['q']})
        if ep == 'store/search':
            return self._send(200, store_search(g('q')))
        if ep == 'store/list':
            return self._send(200, store_list(g('cat'), int(g('off') or 0)))
        if ep == 'store/mine':
            return self._send(200, store_mine())
        if ep == 'store/card':
            return self._send(200, store_card(g('pkg')) or {})
        if ep == 'store/info':
            return self._send(200, store_info(g('pkg')))
        if ep == 'store/updates':
            return self._send(200, store_updates())
        if ep == 'store/op':
            store_op(b.get('action', ''), b.get('pkg', ''))
            return self._send(200, {'ok': 1})
        if ep == 'term/open':
            with TLOCK:
                TERM_N[0] += 1; tid = str(TERM_N[0])
                TERMS[tid] = Term(b.get('cols', 80), b.get('rows', 24), b.get('cwd') or HOME, app_args(b['app']) if b.get('app') else None)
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
        return self._send(404, 'not found', 'text/plain')


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def main():
    # orbix-focus (Super+Boşluk, Ctrl+Alt+T) sinyal yollar; sahte tuş basılmaz, Ctrl/Alt takılı kalmaz
    signal.signal(signal.SIGUSR1, lambda *_: emit(cmd=(EV['cmd'][0] + 1, 'launcher')))
    signal.signal(signal.SIGRTMIN, lambda *_: emit(cmd=(EV['cmd'][0] + 1, 'close')))
    signal.signal(signal.SIGUSR2, lambda *_: emit(cmd=(EV['cmd'][0] + 1, 'terminal')))
    cpu_percent()
    srv = Server(('127.0.0.1', PORT), H)
    if os.environ.get('DISPLAY'):
        threading.Thread(target=cover, daemon=True).start()
        signal.signal(signal.SIGINT, signal.SIG_DFL); signal.signal(signal.SIGQUIT, signal.SIG_DFL)   # başlatılan programlar da yok sayılmış Ctrl+C devralmasın
        threading.Thread(target=watch_windows, daemon=True).start()
    threading.Thread(target=watch_disks, daemon=True).start()
    if os.environ.get('ORBIX_READY'):
        with open(os.environ['ORBIX_READY'] + '.y', 'w') as f:
            f.write(str(os.getpid()))
        os.replace(os.environ['ORBIX_READY'] + '.y', os.environ['ORBIX_READY'])
    print(f'orbixd {VERSION}: http://127.0.0.1:{PORT}/  (kabuk: {ROOT})', flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
