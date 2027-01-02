#!/usr/bin/env python3
"""ORBIX GRUB temasının görsellerini üretir -> live/boot/theme  (gerekli: python3-pil, python3-numpy, fonts-inter, fonts-jetbrains-mono, grub-common)"""
import math, os, subprocess
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
T = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'live', 'boot', 'theme')
F = '/usr/share/fonts/opentype/inter/'
S = 4  # üst örnekleme
os.makedirs(T + '/icons', exist_ok=True)

# --- arka plan: koyu uzay + aurora + yıldızlar + gezegen ufku
W, H = 1920, 1080
y, x = np.mgrid[0:H, 0:W].astype(np.float32)
img = np.zeros((H, W, 3), np.float32) + np.array([5, 6, 13], np.float32)
def blob(cx, cy, rx, ry, col, a):
    global img
    d = np.exp(-(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2))[..., None] * a
    img = img * (1 - d) + np.array(col, np.float32) * d
blob(330, 190, 620, 420, (38, 72, 230), .55)
blob(1620, 260, 560, 430, (140, 44, 214), .50)
blob(1250, 30, 520, 260, (12, 170, 205), .32)
blob(960, 1180, 1150, 330, (36, 96, 255), .60)
rng = np.random.default_rng(7)
for _ in range(420):
    sx, sy = rng.integers(2, W - 2), rng.integers(2, int(H * .88)); b = rng.random() ** 3 * 190 + 25
    img[sy, sx] += b
    if b > 150: img[sy-1:sy+2, sx-1:sx+2] += b * .22
# ufuk: aşağıda dev gezegenin parlayan kenarı
R, cy0 = 2600, 1046 + 2600
d = np.sqrt((x - W/2) ** 2 + (y - cy0) ** 2) - R
fall = np.exp(-((x - W/2) / 760) ** 2)
inside = (d < 0)
img[inside] = img[inside] * np.clip(.16 + np.exp(d[inside] / 24) * .5, 0, 1)[..., None]
rim = (np.exp(-np.abs(d) / 2.2) * 1.0 + np.exp(-np.clip(d, 0, None) / 34) * .42 * (d >= 0))[..., None] * fall[..., None]
img += rim * np.array([120, 175, 255], np.float32)
img += rng.normal(0, 1.3, img.shape)  # bantlanmayı önler
Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).save(T + '/background.png', optimize=True)

def save(im, name, size): im.resize(size, Image.LANCZOS).save(f'{T}/{name}', optimize=True)

# --- ortadaki gezegen (geri sayım noktaları GRUB tarafından çevresinde çizilir)
n = 180; N = n * S
yy, xx = np.mgrid[0:N, 0:N].astype(np.float32); c = N / 2; r = 46 * S
dx, dy = (xx - c) / r, (yy - c) / r; rr = np.sqrt(dx*dx + dy*dy)
t = np.clip((dx + dy) / 2.2 + .5, 0, 1)[..., None]
col = np.array([120, 215, 255]) * (1 - t) + np.array([88, 60, 245]) * t
hl = np.exp(-(((dx + .38) / .42) ** 2 + ((dy + .42) / .34) ** 2))[..., None]
sh = np.clip((dx * .6 + dy * .8) - .15, 0, 1)[..., None]
col = col * (1 - sh * .62) + 255 * hl * .55
body = np.clip((1 - rr) * r / S + .5, 0, 1)
glow = np.exp(-np.clip(rr - 1, 0, None) * 4.2) * .55
a = np.maximum(body, glow)
col = np.where(body[..., None] > .01, col, np.array([70, 130, 255]))
planet = Image.fromarray(np.dstack([np.clip(col, 0, 255), a * 255]).astype(np.uint8), 'RGBA')
def ring(front):
    im = Image.new('RGBA', (N, N)); dr = ImageDraw.Draw(im)
    box = [c - 76*S, c - 22*S, c + 76*S, c + 22*S]
    dr.arc(box, 0 if front else 180, 180 if front else 360, fill=(215, 235, 255, 255 if front else 120), width=int(3.4 * S))
    return im.rotate(22, Image.BICUBIC, center=(c, c))
o = Image.new('RGBA', (N, N)); o.alpha_composite(ring(False)); o.alpha_composite(planet); o.alpha_composite(ring(True))
save(o, 'orb.png', (n, n))
def dot(sz, rad, colr, g, name):
    m = sz * S; im = Image.new('RGBA', (m, m)); q = m / 2
    ImageDraw.Draw(im).ellipse([q - g*S, q - g*S, q + g*S, q + g*S], fill=colr + (90,)); im = im.filter(ImageFilter.GaussianBlur(1.6 * S))
    ImageDraw.Draw(im).ellipse([q - rad*S, q - rad*S, q + rad*S, q + rad*S], fill=(235, 246, 255, 255)); save(im, name, (sz, sz))
dot(12, 2.3, (90, 170, 255), 4.2, 'tick.png')

# --- ORBIX yazısı
f = ImageFont.truetype(F + 'InterDisplay-Light.otf', 42 * S); w = Image.new('RGBA', (360 * S, 56 * S)); dr = ImageDraw.Draw(w)
ls = [dr.textlength(ch, font=f) for ch in 'ORBIX']; gap = 17 * S; px = (w.width - sum(ls) - gap * 4) / 2
for ch, l in zip('ORBIX', ls): dr.text((px, 2 * S), ch, font=f, fill=(255, 255, 255, 255)); px += l + gap
save(w, 'wordmark.png', (360, 56))

# --- 9 parçalı cam kutular
def nine(name, rad, fill, border, e, mid=8):
    m = (2 * e + mid); im = Image.new('RGBA', (m * S, m * S), fill[:3] + (0,))
    ImageDraw.Draw(im).rounded_rectangle([0, 0, m*S - 1, m*S - 1], rad * S, fill=fill, outline=border, width=S)
    im = im.resize((m, m), Image.LANCZOS); p = [0, e, e + mid, m]
    for j, v in enumerate('n  s'.replace('  ', ' ')):
        for i, h in enumerate('w e'):
            k = (v + h).replace(' ', '') or 'c'
            im.crop((p[i], p[j], p[i+1], p[j+1])).save(f'{T}/{name}_{k}.png')
nine('panel', 22, (20, 26, 48, 150), (150, 180, 255, 62), 24)
nine('sel', 12, (48, 112, 255, 205), (170, 205, 255, 190), 12)
nine('item', 12, (0, 0, 0, 0), (0, 0, 0, 0), 12)  # seçili satırla aynı boşluk
nine('sb', 2, (255, 255, 255, 30), (255, 255, 255, 0), 2, 2)
nine('th', 2, (190, 215, 255, 200), (190, 215, 255, 200), 2, 2)

# --- simgeler (24 birimlik ızgara)
Z = 28
def icon(name, fn):
    k = Z * S / 24; im = Image.new('RGBA', (Z * S, Z * S), (255, 255, 255, 0)); d = ImageDraw.Draw(im); wd = int(1.9 * k); C = (255, 255, 255, 255)
    class P:
        def line(s, *p): 
            q = [(a*k, b*k) for a, b in p]; d.line(q, fill=C, width=wd, joint='curve')
            for a, b in (q[0], q[-1]): d.ellipse([a-wd/2, b-wd/2, a+wd/2, b+wd/2], fill=C)
        def arc(s, x0, y0, x1, y1, a, b): d.arc([x0*k, y0*k, x1*k, y1*k], a, b, fill=C, width=wd)
        def box(s, x0, y0, x1, y1, r=2): d.rounded_rectangle([x0*k, y0*k, x1*k, y1*k], r*k, outline=C, width=wd)
        def poly(s, *p): d.polygon([(a*k, b*k) for a, b in p], fill=C)
        def dot(s, a, b, r=1.2): d.ellipse([(a-r)*k, (b-r)*k, (a+r)*k, (b+r)*k], fill=C)
    fn(P()); save(im, f'icons/{name}.png', (Z, Z))
icon('baslat', lambda p: p.poly((7, 4), (20, 12), (7, 20)))
icon('kur', lambda p: (p.line((12, 3), (12, 14)), p.line((7.5, 10), (12, 14.5), (16.5, 10)), p.line((4, 15), (4, 20), (20, 20), (20, 15))))
icon('hafif', lambda p: p.poly((13.5, 2), (5, 13.5), (11, 13.5), (10, 22), (19, 10), (13, 10)))
icon('ram', lambda p: (p.box(3, 7, 21, 16), p.line((7, 10.5), (7, 12.5)), p.line((12, 10.5), (12, 12.5)), p.line((17, 10.5), (17, 12.5)), p.line((6, 19), (6, 17)), p.line((12, 19), (12, 17)), p.line((18, 19), (18, 17))))
icon('ayar', lambda p: [(p.line((3, yy), (21, yy)), p.dot(xx, yy, 2.9)) for xx, yy in ((8, 6), (16, 12), (9, 18))])
icon('guc', lambda p: (p.arc(4, 5, 20, 21, -52, 232), p.line((12, 3), (12, 11))))
icon('ekran', lambda p: (p.box(3, 4, 21, 16), p.line((8.5, 20), (15.5, 20)), p.line((12, 16), (12, 20))))
icon('kalkan', lambda p: p.line((12, 3), (20, 6), (19, 14), (12, 21), (5, 14), (4, 6), (12, 3)))
icon('konsol', lambda p: (p.box(3, 4, 21, 20), p.line((7, 9), (10.5, 12), (7, 15)), p.line((13, 15.5), (17, 15.5))))
icon('usb', lambda p: (p.box(7, 9, 17, 21), p.box(9, 3, 15, 9.5, 1)))
icon('disk', lambda p: (p.box(3, 6, 21, 18), p.dot(17, 14.5), p.line((6.5, 14.5), (12, 14.5))))
icon('yenile', lambda p: (p.arc(4, 4, 20, 20, 20, 315), p.poly((21, 3), (21, 10), (14, 9))))
icon('cip', lambda p: (p.box(6, 6, 18, 18), p.box(10, 10, 14, 14, .5), *[p.line(a, b) for a, b in (((9, 3), (9, 5.5)), ((15, 3), (15, 5.5)), ((9, 18.5), (9, 21)), ((15, 18.5), (15, 21)), ((3, 9), (5.5, 9)), ((3, 15), (5.5, 15)), ((18.5, 9), (21, 9)), ((18.5, 15), (21, 15)))]))
icon('geri', lambda p: (p.line((20, 12), (4, 12)), p.line((10, 6), (4, 12), (10, 18))))

# --- yazı tipleri (yalnız gereken karakterler)
rngs = ['-r', '0x20-0x17F,0x2010-0x2026,0x2190-0x2193']
for ttf, nm, sz, out in (('Inter-Medium', 'Orbix', 20, 'orbix20'), ('Inter-Regular', 'OrbixK', 14, 'orbix14'), ('/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Regular.ttf', 'OrbixM', 16, 'orbixm')):
    subprocess.run(['grub-mkfont', '-n', nm, '-s', str(sz), *rngs, '-o', f'{T}/{out}.pf2', ttf if ttf[0] == '/' else f'{F}{ttf}.otf'], check=True, stderr=subprocess.DEVNULL)

# --- kurulum sihirbazı görselleri (Calamares)
K = os.path.join(T, '..', '..', '..', 'system', 'opt', 'orbix', 'kurulum'); os.makedirs(K, exist_ok=True)
logo = o.crop((28*S, 28*S, N - 28*S, N - 28*S)).resize((256, 256), Image.LANCZOS); logo.save(K + '/debian-logo.png')
bg = Image.open(T + '/background.png').convert('RGBA')
for name, sz, crop in (('welcome.png', (457, 300), (48, 0, 1692, 1080)), ('slide1.png', (800, 480), (60, 0, 1860, 1080))):
    k = bg.crop(crop).resize(sz, Image.LANCZOS); g = o.resize((150, 150), Image.LANCZOS); wm = w.resize((270, 42), Image.LANCZOS)
    k.alpha_composite(g, ((sz[0] - 150) // 2, sz[1] // 2 - 120)); k.alpha_composite(wm, ((sz[0] - 270) // 2, sz[1] // 2 + 28))
    m = Image.new('L', (sz[0]*S, sz[1]*S)); ImageDraw.Draw(m).rounded_rectangle([0, 0, sz[0]*S-1, sz[1]*S-1], 14*S, fill=255); k.putalpha(m.resize(sz, Image.LANCZOS)); k.save(f'{K}/{name}')

# --- açılış ekranı (plymouth) görselleri
L = os.path.join(T, '..', '..', '..', 'system', 'usr', 'share', 'plymouth', 'themes', 'orbix'); os.makedirs(L, exist_ok=True)
o.resize((180, 180), Image.LANCZOS).save(L + '/orb.png'); w.resize((250, 39), Image.LANCZOS).save(L + '/word.png')
for name, ww, c in (('track.png', 170, (255, 255, 255, 30)), ('glow.png', 56, (110, 150, 255, 255))):
    k = Image.new('RGBA', (ww * S, 3 * S)); ImageDraw.Draw(k).rounded_rectangle([0, 0, ww*S - 1, 3*S - 1], 1.5 * S, fill=c); k.resize((ww, 3), Image.LANCZOS).save(f'{L}/{name}')

# --- menüden sonra, çekirdek yüklenirken görünen kare (her çözünürlük için ayrı: esneme olmasın); plymouth ile aynı yerleşim
for m in ('1920x1080', '1024x768'):
    ww, hh = map(int, m.split('x')); k = Image.new('RGBA', (ww, hh), (5, 6, 10, 255))
    z = 1 if hh > 700 else .8 if hh == 600 else .68; q = lambda v: int(v * z)
    k.alpha_composite(o.resize((q(180), q(180)), Image.LANCZOS), (ww // 2 - q(90), hh // 2 - q(130))); k.alpha_composite(w.resize((q(250), q(39)), Image.LANCZOS), (ww // 2 - q(125), hh // 2 + q(62)))
    k.convert('RGB').save(f'{T}/yukle-{m}.png', optimize=True)

# --- küçük ekran düzenleri: 800x600 ve 1024x768 (VirtualBox, eski tip BIOS). Büyük düzenin ölçeklenmiş hali; hiçbir öğe binmez
big = open(T + '/theme.txt', encoding='utf-8').read()
def small(tag, orb, wm, fnt, fk, width, e, ih, step, pad, top):
    # top: gezegen, yazı, menü, sayaç, ipucu satırlarının ekran ortasına göre yeri
    o.resize((orb, orb), Image.LANCZOS).save(f'{T}/orb-{tag}.png'); w.resize((wm, int(wm * 56 / 360)), Image.LANCZOS).save(f'{T}/wordmark-{tag}.png')
    nine(f'panel{tag}', pad - 2, (20, 26, 48, 150), (150, 180, 255, 62), pad); nine(f'sel{tag}', e, (48, 112, 255, 205), (170, 205, 255, 190), e); nine(f'item{tag}', e, (0, 0, 0, 0), (0, 0, 0, 0), e)
    for ttf, nm, sz, out in (('Inter-Medium', f'Orbix{tag}', fnt, f'orbix-{tag}'), ('Inter-Regular', f'OrbixK{tag}', fk, f'orbixk-{tag}')):
        subprocess.run(['grub-mkfont', '-n', nm, '-s', str(sz), *rngs, '-o', f'{T}/{out}.pf2', f'{F}{ttf}.otf'], check=True, stderr=subprocess.DEVNULL)
    h = 5 * step + ih + 2 * e + 2 * pad; P = lambda v: '50%' + ('+' if v >= 0 else '-') + str(abs(v))
    rep = [('left = 50%-90\n  top = 50%-350\n  width = 180\n  height = 180\n  center_bitmap = "orb.png"', f'left = 50%-{orb // 2}\n  top = {P(top[0])}\n  width = {orb}\n  height = {orb}\n  center_bitmap = "orb-{tag}.png"'),
           ('left = 50%-90 top = 50%-350 width = 180 height = 180 file = "orb.png"', f'left = 50%-{orb // 2} top = {P(top[0])} width = {orb} height = {orb} file = "orb-{tag}.png"'),
           ('left = 50%-180 top = 50%-166 width = 360 height = 56 file = "wordmark.png"', f'left = 50%-{wm // 2} top = {P(top[1])} width = {wm} height = {int(wm * 56 / 360)} file = "wordmark-{tag}.png"'),
           ('left = 50%-310\n  top = 50%-98\n  width = 620\n  height = 396', f'left = 50%-{width // 2}\n  top = {P(top[2])}\n  width = {width}\n  height = {h}'),
           ('"panel_*.png"', f'"panel{tag}_*.png"'), ('"sel_*.png"', f'"sel{tag}_*.png"'), ('"item_*.png"', f'"item{tag}_*.png"'), ('Orbix Regular 20', f'Orbix{tag} Regular {fnt}'), ('OrbixK Regular 14', f'OrbixK{tag} Regular {fk}'),
           ('item_height = 28', f'item_height = {ih}'), ('item_spacing = 30', f'item_spacing = {step - ih}'), ('icon_width = 28\n  icon_height = 28', f'icon_width = {ih}\n  icon_height = {ih}'), ('item_icon_space = 18', 'item_icon_space = 12'), ('50%+308', P(top[2] + h + top[3])), ('50%+332', P(top[2] + h + top[4]))]
    t = big
    for a, b in rep:
        assert a in t, a; t = t.replace(a, b)
    open(f'{T}/theme-{tag}.txt', 'w', encoding='utf-8').write(t)
small('800', 128, 250, 17, 13, 540, 10, 24, 48, 18, (-292, -160, -112, 8, 28))
