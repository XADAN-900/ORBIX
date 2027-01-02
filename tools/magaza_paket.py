"""ORBIX Mağaza paket veritabanı: Debian'daki BÜTÜN paketleri uygulama kartlarına toplar.
Aynı kaynaktan çıkan kütüphane, veri, dil, belge… paketleri ayrı durmaz; ana uygulamanın "yan paketi" olur.
Sistemde yalnız diskten, sayfa sayfa okunur (RAM'e yüklenmez)."""
import os, re, sqlite3, zlib
LANGS = ('tr', 'de', 'fr', 'es')
SEC = {'games': 'Games', 'graphics': 'Graphics', 'sound': 'Multimedia', 'video': 'Multimedia', 'net': 'Internet', 'web': 'Internet', 'mail': 'Internet', 'comm': 'Internet', 'news': 'Internet', 'tex': 'Office', 'text': 'Office', 'doc': 'Office',
       'education': 'Education', 'science': 'Education', 'math': 'Education', 'electronics': 'Education', 'hamradio': 'Education', 'gnu-r': 'Education', 'editors': 'Utilities', 'utils': 'Utilities', 'misc': 'Utilities', 'zope': 'Utilities', 'fonts': 'Fonts'}
SYS = {'admin', 'kernel', 'x11', 'gnome', 'kde', 'xfce', 'gnustep', 'shells', 'otherosfs', 'embedded', 'metapackages', 'tasks', 'localization', 'non-free-firmware', 'raku'}
LIBSEC = {'libs', 'libdevel', 'oldlibs', 'introspection'}
LIBNAME = re.compile(r'^(lib(?!re)|gir1\.|python3?-|node-|golang-|r-(cran|bioc|other)-|ruby-|php-|elpa-|haskell-|librust-|ocaml-|cl-|lua-|tcl-|dh-|rust-|fonts-)|-(dev|perl|java)$')
SIDESEC = LIBSEC | {'doc', 'debug', 'localization'}
SIDE = re.compile(r'-(dev|dbg|dbgsym|doc|docs|data|common|examples?|locales?|l10n|i18n|headers|source|src|tests?|testsuite|plugins?|extras?|addons?|themes?|static|udeb|runtime|(l10n|i18n|locale|lang|help|langpack)-.+)$')
EK = re.compile(r'-(data|common|plugins?|plugins-extra|extras?|addons?|themes?|icons?|music|sounds?|locales?|l10n|i18n|maps|levels)$')   # ana uygulamayla birlikte kurulan
DIL = re.compile(r'-(?:(?:l10n|i18n|locale|lang|language|langpack)-)(tr|de|fr|es)$')
def libish(p, sec): return sec in LIBSEC or bool(LIBNAME.search(p))
def sidish(p, sec): return sec in SIDESEC or bool(SIDE.search(p)) or bool(LIBNAME.search(p))
def deps(q, *ks): return {re.split(r'[ (:|]', x.strip())[0] for k in ks for x in re.split(r'[,|]', q.get(k, ''))} - {''}

def packages(text, out=None):
    """Packages dosyasını {ad: alanlar} sözlüğüne çevirir"""
    want = {'Package', 'Version', 'Size', 'Installed-Size', 'Section', 'Homepage', 'Description', 'Source', 'Conflicts', 'Breaks', 'Description-md5', 'Depends', 'Pre-Depends', 'Recommends'}; out = {} if out is None else out
    for blk in text.split('\n\n'):
        c = {}
        for l in blk.split('\n'):
            if l and l[0] != ' ':
                k, _, v = l.partition(': ')
                if k in want: c[k] = v
        if c.get('Package'): out[c['Package']] = c
    return out

def translations(text):
    """Translation-xx: {md5: (özet, uzun açıklama)}"""
    r = {}
    for blk in text.split('\n\n'):
        m = re.search(r'^Description-md5: (\S+)', blk, re.M); d = re.search(r'^Description-[a-zA-Z_]+: (.*(?:\n .*)*)', blk, re.M)
        if m and d: s, _, b = d[1].partition('\n'); r[m[1]] = (s.strip(), '\n'.join('' if x == ' .' else x[1:] for x in b.split('\n')))
    return r

def group(pk, cur, pop):
    """-> [(ana paket, [yan paketler])]; cur: logolu uygulamaların paketleri (her zaman kendi kartı olur)"""
    src = {}
    for p, q in pk.items(): src.setdefault((q.get('Source') or p).split(' ')[0], []).append(p)
    out = []
    for s, M in src.items():
        P = lambda p: (pop.get(p, 0), -len(p)); sec = lambda p: pk[p].get('Section', '').split('/')[-1]
        prog = [p for p in M if p in cur or not sidish(p, sec(p))]; stem = re.sub(r'[-.]?\d[\d.]*$', '', s) or s
        roots = [p for p in M if p in cur]
        if not prog:
            good = [p for p in M if not re.search(r'-(dev|dbg|doc|docs|data|common|tests?|examples?|source)$', p)] or M
            roots = [s if s in good else max(good, key=P)]
        else:
            rest = [p for p in prog if p not in roots]
            same = [p for p in rest if p == s or p.startswith(stem)]
            if same and not any(r == s or r.startswith(stem) for r in roots): roots.append(s if s in same else max(same, key=P))
            rest = [p for p in rest if p not in roots and not p.startswith(stem)]
            first = {}
            for p in rest: first.setdefault(p.split('-')[0], []).append(p)
            for t, L in first.items():
                if t in L or len(L) > 5: roots.append(t if t in L else max(L, key=P))      # aynı aile tek kart
                else: roots += L
        roots = list(dict.fromkeys(roots)); R = set(roots); main = max(roots, key=lambda r: (r == s, r in cur, P(r))); sides = {r: [] for r in roots}
        for p in M:
            if p in R: continue
            own = [r for r in roots if p.startswith(r + '-')]
            if not own and len(roots) > 1: own = [r for r in roots if r.split('-')[0] == p.split('-')[0]][:1]
            sides[max(own, key=len) if own else main].append(p)
        out += [(r, sorted(L, key=lambda p: (-P(p)[0], p))) for r, L in sides.items()]
    return out

EKLENTI = re.compile(r'-(plugins?|data|music|sounds?|themes?|l10n|i18n|locales?|lang|langpack|extensions?|addons?|backends?|open(gfx|sfx|msx)|levels?|maps|skins?|examples?)(-|$)')
def attach(G, cur, full):
    """başka kaynaktan gelen eklenti/veri paketleri de ana uygulamanın kartına girer (vlc-plugin-pipewire -> VLC)"""
    D = {r: L for r, L in G}
    for r in sorted(D, key=len, reverse=True):
        if r in cur: continue
        w = r.split('-')
        for i in range(len(w) - 1, 0, -1):
            b = '-'.join(w[:i])
            if b in D and (b in full or EKLENTI.match(r[len(b):])): D[b] += [r] + D.pop(r); break
    return list(D.items())

def title(p, cat):
    if cat in ('Libraries', 'Fonts') or p[:1].isdigit(): return p
    w = p.split('-'); return ' '.join(x[:1].upper() + x[1:] if len(x) > 2 and not re.search(r'[a-z]\d+[a-z]', x) else x for x in w)

def build(path, pk, cur, pop, en, tr, full=()):
    """cur: {paket: (katalog kimliği, kategori, ad, özet)}; en: uzun açıklamalar; tr: {dil: çeviriler}"""
    if os.path.exists(path): os.remove(path)
    db = sqlite3.connect(path); db.executescript('''PRAGMA page_size=4096; PRAGMA journal_mode=OFF;
      CREATE TABLE kart(id INTEGER PRIMARY KEY, pkg TEXT, cur TEXT, name TEXT, cat TEXT, sum TEXT, size INT, isize INT, ver TEXT, url TEXT, src TEXT, n INT);
      CREATE TABLE pk(pkg TEXT PRIMARY KEY, card INT, src TEXT, sum TEXT, size INT, ek TEXT) WITHOUT ROWID;
      CREATE TABLE metin(id INTEGER PRIMARY KEY, d BLOB);
      CREATE TABLE cev(id INT, lang TEXT, sum TEXT, d BLOB, PRIMARY KEY(id, lang)) WITHOUT ROWID;''')
    G = attach(group(pk, cur, pop), cur, set(full)); G.sort(key=lambda g: (g[0] not in cur, -pop.get(g[0], 0), g[0])); cnt = {}
    for i, (m, S) in enumerate(G, 1):
        q = pk[m]; sec = q.get('Section', 'misc').split('/')[-1]; src = (q.get('Source') or m).split(' ')[0]; c = cur.get(m); up = lambda t: t[:1].upper() + t[1:]
        cat = c[1] if c else 'Fonts' if sec == 'fonts' or m.startswith('fonts-') else 'Libraries' if libish(m, sec) else SEC.get(sec) or ('System' if sec in SYS else 'Development'); cnt[cat] = cnt.get(cat, 0) + 1
        h = q.get('Description-md5'); d = en.get(h, ('', ''))
        db.execute('INSERT INTO kart VALUES(?,?,?,?,?,?,?,?,?,?,?,?)', (i, m, c[0] if c else '', c[2] if c else title(m, cat), cat, up(c[3] if c and c[3] else q.get('Description', '')), int(q.get('Size', 0)), int(q.get('Installed-Size', 0)) * 1024, q.get('Version', ''), q.get('Homepage', ''), src, len(S)))
        if d[1]: db.execute('INSERT INTO metin VALUES(?,?)', (i, zlib.compress(d[1].encode(), 9)))
        for l, t in tr.items():
            if h in t: db.execute('INSERT INTO cev VALUES(?,?,?,?)', (i, l, up(t[h][0]), zlib.compress(t[h][1].encode(), 9)))
        bad = deps(q, 'Conflicts', 'Breaks')
        own, dep, todo = set(S), set(), [m]             # karttaki paketlerden uygulamanın bağımlılığı olanlar (apt zaten getirir)
        while todo:
            for x in deps(pk[todo.pop()], 'Depends', 'Pre-Depends', 'Recommends') & own - dep: dep.add(x); todo.append(x)
        for p in [m] + S:
            r = pk[p]; ek = ''
            if p != m:
                g = DIL.search(p)
                if p in dep: ek = 'd'
                elif g: ek = g[1]
                elif EK.search(p) and p.startswith(re.sub(r'[-.]?\d[\d.]*$', '', m)) and p not in bad and m not in deps(r, 'Conflicts', 'Breaks'): ek = '1'
            db.execute('INSERT INTO pk VALUES(?,?,?,?,?,?)', (p, i, (r.get('Source') or p).split(' ')[0], up(r.get('Description', '')), int(r.get('Size', 0)), ek))
    db.executescript('CREATE INDEX k1 ON kart(cat,id); CREATE INDEX p1 ON pk(card); CREATE INDEX p2 ON pk(src) WHERE length(ek)=2;'); db.commit(); db.execute('VACUUM'); db.close()
    print(len(pk), 'paket ->', len(G), 'uygulama', cnt, 'veritabanı', os.path.getsize(path) >> 20, 'MB'); return G
