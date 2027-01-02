#!/usr/bin/env python3
"""ORBIX Mağaza kataloğu: Debian'ın resmi AppStream (DEP-11) verisinden ad, açıklama, logo, ekran görüntüsü ve boyutları çıkarır.
Derlemede bir kez çalışır; sistemde katalog hazır durur (ilk açılış anında, internetsiz gezilebilir, RAM harcamaz).
Kullanım: python3 tools/magaza-katalog.py <çıktı dizini>      gerekli: python3-yaml python3-pil"""
import bz2, colorsys, gzip, io, json, lzma, os, re, sys, tarfile, time, urllib.request
import yaml
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import magaza_paket
from PIL import Image
try: from yaml import CSafeLoader as Loader
except ImportError: from yaml import SafeLoader as Loader
OUT = sys.argv[1]; BASE = 'https://deb.debian.org/debian/dists/trixie'; LANGS = ['en', 'tr', 'de', 'fr', 'es']
os.makedirs(OUT + '/icons', exist_ok=True); os.makedirs(OUT + '/app', exist_ok=True)

def get(url, must=True):
    for i in range(4):
        try:
            return urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'orbix-build'}), timeout=90).read()
        except Exception as e:
            err = e; time.sleep(3 * i + 1)
    if must: raise SystemExit(f'E: {url}: {err}')
    print('atlandı', url, err); return None

# --- paket boyutları ve sürümleri
pk = {}
for comp in ('main', 'contrib', 'non-free-firmware'):
    magaza_paket.packages(lzma.decompress(get(f'{BASE}/{comp}/binary-amd64/Packages.xz')).decode('utf-8', 'replace'), pk)
print(len(pk), 'paket')
# --- kullanım sıralaması (popcon): "popüler" listesi için
pop = {}
raw = get('https://popcon.debian.org/by_vote.gz', must=False)
if raw:
    for l in gzip.decompress(raw).decode('latin-1').split('\n'):
        m = re.match(r'(\d+)\s+(\S+)\s+\d+\s+(\d+)', l)
        if m: pop[m[2]] = int(m[3])
print(len(pop), 'popcon kaydı')

CATS = [('Game', 'Games'), ('Development', 'Development'), ('IDE', 'Development'), ('Graphics', 'Graphics'), ('Photography', 'Graphics'), ('AudioVideo', 'Multimedia'), ('Audio', 'Multimedia'), ('Video', 'Multimedia'),
        ('Education', 'Education'), ('Science', 'Education'), ('Office', 'Office'), ('Network', 'Internet'), ('WebBrowser', 'Internet'), ('Settings', 'System'), ('System', 'System'), ('Utility', 'Utilities')]
def pick(d, l):
    if not isinstance(d, dict): return d or ''
    return d.get(l) or next((v for k, v in d.items() if str(k).split('_')[0] == l), None) or d.get('C') or d.get('en') or ''
def accent(im):
    """logonun baskın canlı rengi: mağaza kartlarının zemini bundan türetilir"""
    s = im.convert('RGBA').resize((24, 24)); best = {}
    for r, g, b, a in s.getdata():
        if a < 140: continue
        h, l, sa = colorsys.rgb_to_hls(r / 255, g / 255, b / 255)
        if sa < .25 or l < .15 or l > .9: continue
        k = int(h * 18); w = sa * (1 - abs(l - .5)); e = best.setdefault(k, [0, 0, 0, 0]); e[0] += w; e[1] += r * w; e[2] += g * w; e[3] += b * w
    if not best: return '#5b6b8c'
    w, r, g, b = max(best.values()); return '#%02x%02x%02x' % (int(r / w), int(g / w), int(b / w))

# AppStream kaydı ya da logosu olmayan ama aranan araçlar: mağaza bunlara kendi simgesini çizer
EXTRA = {'btop': 'btop++', 'htop': 'htop', 'git': 'Git', 'neovim': 'Neovim', 'tmux': 'tmux', 'fastfetch': 'fastfetch', 'ffmpeg': 'FFmpeg', 'nodejs': 'Node.js', 'docker.io': 'Docker', 'zsh': 'Zsh', 'fish': 'fish', 'ncdu': 'ncdu',
         'nmap': 'Nmap', 'ranger': 'ranger', 'wget': 'Wget', 'python3-pip': 'pip', 'build-essential': 'Build Essential', 'cmatrix': 'cmatrix', 'tldr': 'tldr', 'ripgrep': 'ripgrep', 'fzf': 'fzf', 'bat': 'bat', 'openssh-server': 'OpenSSH Server', 'yt-dlp': 'yt-dlp', 'default-jdk': 'Java JDK', 'golang': 'Go', 'rustc': 'Rust', 'php': 'PHP', 'mariadb-server': 'MariaDB', 'nginx': 'nginx'}
apps, seen = [], set()
for comp in ('main', 'contrib'):
    raw = get(f'{BASE}/{comp}/dep11/Components-amd64.yml.gz', must=comp == 'main')
    if not raw: continue
    tars = {}
    for sz in (128, 64, 48):
        t = get(f'{BASE}/{comp}/dep11/icons-{sz}x{sz}.tar.gz', must=False)
        if t:
            tf = tarfile.open(fileobj=io.BytesIO(t)); tars[sz] = {os.path.basename(m.name): tf.extractfile(m).read() for m in tf if m.isfile()}
    media = ''
    for d in yaml.load_all(gzip.decompress(raw), Loader):
        if 'MediaBaseUrl' in d: media = d['MediaBaseUrl'].rstrip('/') + '/'; continue
        p = d.get('Package')
        if d.get('Type') not in ('desktop-application', 'console-application') or p not in pk or not d.get('Name'): continue
        c = d.get('Categories') or []
        if p in seen and not p.startswith('libreoffice'): continue
        png = None
        for sz in (128, 64, 48):
            for ic in (d.get('Icon') or {}).get('cached', []):
                if ic.get('width') == sz and ic['name'] in tars.get(sz, {}): png = tars[sz][ic['name']]; break
            if png: break
        if p in EXTRA: print('bilgi', p, d.get('Type'), d.get('Icon'), 'logo' if png else 'LOGO YOK')
        if not png: continue
        aid = re.sub(r'[^a-z0-9.+-]', '-', (p if p not in seen else d['ID']).lower()); seen.add(p)
        try: im = Image.open(io.BytesIO(png)).convert('RGBA')
        except Exception: continue
        im.thumbnail((128, 128)); im.save(f'{OUT}/icons/{aid}.webp', quality=84, method=6)
        cat = 'Terminal tools' if d['Type'] == 'console-application' or 'ConsoleOnly' in c or 'TerminalEmulator' in c else next((v for k, v in CATS if k in c), 'Utilities')
        shots = []
        for s in d.get('Screenshots') or []:
            th = sorted((s.get('thumbnails') or []), key=lambda x: x.get('width', 0)); src = s.get('source-image') or (th[-1] if th else None)
            if not src: continue
            u = lambda x: x['url'] if x['url'].startswith('http') else media + x['url']
            t = next((x for x in th if x.get('width', 0) >= 600), th[-1] if th else src); e = [u(t), u(src)]
            shots.insert(0, e) if s.get('default') else shots.append(e)
        q = pk[p]; dev = d.get('Developer') or {}
        apps.append({'id': aid, 'pkg': p, 'cat': cat, 'col': accent(im), 'pop': pop.get(p, 0), 'size': int(q.get('Size', 0)), 'name': {l: pick(d['Name'], l) for l in LANGS}, 'sum': {l: pick(d.get('Summary'), l) for l in LANGS},
                     'kw': ' '.join(str(x) for x in (pick(d.get('Keywords'), 'en') or [])[:8]).lower(),
                     '_': {'desc': {l: pick(d.get('Description'), l) for l in LANGS}, 'shots': shots[:6], 'ver': q['Version'], 'inst': int(q.get('Installed-Size', 0)) * 1024, 'lic': d.get('ProjectLicense') or '',
                           'dev': pick(dev.get('name') if isinstance(dev, dict) else dev, 'en') or pick(d.get('DeveloperName'), 'en') or '', 'url': (d.get('Url') or {}).get('homepage') or q.get('Homepage') or ''}})
for p, n in EXTRA.items():
    if p in seen or p not in pk: continue
    q = pk[p]; t = q.get('Description', ''); t = t[:1].upper() + t[1:]
    apps.append({'id': p, 'pkg': p, 'cat': 'Terminal tools', 'col': '#3a4152', 'pop': pop.get(p, 0), 'size': int(q.get('Size', 0)), 'name': {l: n for l in LANGS}, 'sum': {l: t for l in LANGS}, 'kw': '', 'noicon': 1,
                 '_': {'desc': {'en': ''}, 'shots': [], 'ver': q['Version'], 'inst': int(q.get('Installed-Size', 0)) * 1024, 'lic': '', 'dev': '', 'url': q.get('Homepage', '')}})
apps.sort(key=lambda a: -a['pop'])
for a in apps:
    json.dump(a.pop('_'), open(f"{OUT}/app/{a['id']}.json", 'w'), ensure_ascii=False, separators=(',', ':'))
for l in LANGS:   # dil başına küçük liste
    json.dump([[a['id'], a['pkg'], a['name'][l], a['sum'][l], a['cat'], a['col'], a['size'], a['kw'], 0 if a.get('noicon') else 1] for a in apps], open(f'{OUT}/katalog.{l}.json', 'w'), ensure_ascii=False, separators=(',', ':'))
# --- bütün Debian paketleri: uygulama başına tek kart, yan paketler içinde
def tr(l):
    r = {}
    for comp in ('main', 'contrib', 'non-free-firmware'):
        for ext, f in (('xz', lzma.decompress), ('bz2', bz2.decompress)):
            raw = get(f'{BASE}/{comp}/i18n/Translation-{l}.{ext}', must=False) if (comp == 'main' or l == 'en') else None
            if raw: r.update(magaza_paket.translations(f(raw).decode('utf-8', 'replace'))); break
    print('çeviri', l, len(r)); return r
cur = {}
for a in apps: cur.setdefault(a['pkg'], (a['id'], a['cat'], a['name']['en'], a['sum']['en']))
en = tr('en'); G = magaza_paket.build(OUT + '/paket.db', pk, cur, pop, en, {l: tr(l) for l in LANGS if l != 'en'}, {a['pkg'] for a in apps if not a.get('noicon') and a['cat'] != 'Terminal tools'})
if len(G) < 20000 or len(en) < 40000: raise SystemExit('E: paket veritabanı beklenenden küçük')
cs = {}
for a in apps: cs[a['cat']] = cs.get(a['cat'], 0) + 1
du = sum(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(OUT) for f in fs)
print(len(apps), 'uygulama', cs, 'toplam', du >> 20, 'MB'); print('ilk 40:', ' '.join(a['pkg'] for a in apps[:40]))
if len(apps) < 600: raise SystemExit('E: katalog beklenenden küçük')
