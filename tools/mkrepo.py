#!/usr/bin/env python3
"""Builds the ORBIX built-in package repository: tar packages + an assembler file that embeds them.
usage: mkrepo.py <user-elf-dir> <repo-out-dir> <asm-out>"""
import sys, os, io, tarfile, struct, math
elfdir, outdir, asm = sys.argv[1:4]
os.makedirs(outdir, exist_ok=True)

def bmp(w, h, fn):
    rows = []
    for y in range(h - 1, -1, -1):
        row = bytearray()
        for x in range(w):
            r, g, b = fn(x, y, w, h); row += bytes((b, g, r))
        row += b"\0" * ((4 - len(row) % 4) % 4); rows.append(bytes(row))
    px = b"".join(rows)
    return b"BM" + struct.pack("<IHHI", 54 + len(px), 0, 0, 54) + struct.pack("<IiiHHIIiiII", 40, w, h, 1, 24, 0, len(px), 2835, 2835, 0, 0) + px
def gradient(x, y, w, h): return (x * 255 // w, y * 255 // h, 200 - y * 150 // h)
def checker(x, y, w, h): return (235, 235, 240) if ((x // 16) + (y // 16)) % 2 else (60, 70, 120)
def rings(x, y, w, h):
    d = math.hypot(x - w / 2, y - h / 2); v = int(127 + 127 * math.sin(d / 5)); return (v, 80 + v // 3, 255 - v)

HANDBOOK = """ORBIX El Kitabi
================

ORBIX, sifirdan yazilmis 64 bit x86_64 bir masaustu isletim sistemidir.

Arayuz
  Sol ustteki ORBIX yazisina tiklayin: tum uygulamalar menude.
  Alttaki dock'ta onemli uygulamalar var; ustune gelince dalgalanir.
  Pencerenin sol ustundeki kirmizi / sari / yesil toplar: kapat / kucult / buyut.

Terminal
  Tek bir kabuk var. 'help' tum komutlari listeler.
  Fare tekerlegi veya PageUp / PageDown ile geriye kaydirabilirsiniz.

Dosyalar
  /home icindeki dosyalar 'sync' komutuyla diske (ORBFS) yazilir ve
  sonraki acilista otomatik geri yuklenir.

Paketler (orb)
  orb search            depodaki paketleri listeler
  orb install <isim>    paketi kurar
  orb remove <isim>     paketi kaldirir
  orb list              kurulu paketleri gosterir
  orb info <isim>       paket bilgisi
  Depo su an ISO'nun icindedir; internet uzerinden indirme henuz yoktur (TCP/TLS yok).
"""
PKGS = [
  ("primes", "1.0", "Prime numbers below 200 (ring 3 program)", {"bin/primes": open(f"{elfdir}/primes.elf", "rb").read()}),
  ("fib", "1.0", "First 25 Fibonacci numbers (ring 3 program)", {"bin/fib": open(f"{elfdir}/fib.elf", "rb").read()}),
  ("banner", "1.0", "ORBIX ASCII banner (ring 3 program)", {"bin/banner": open(f"{elfdir}/banner.elf", "rb").read()}),
  ("orbix-handbook", "1.0", "ORBIX user handbook (Turkish text)", {"handbook.txt": HANDBOOK.encode()}),
  ("sample-images", "1.0", "Three BMP images for the Image Viewer", {"gradient.bmp": bmp(128, 128, gradient), "checker.bmp": bmp(128, 128, checker), "rings.bmp": bmp(128, 128, rings)}),
]
out = ['.section .rodata', '.global orb_repo', '.align 8', 'orb_repo:']
strs = []
for i, (name, ver, desc, files) in enumerate(PKGS):
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w", format=tarfile.USTAR_FORMAT) as t:
        man = f"name={name}\nversion={ver}\ndescription={desc.replace(' ', '_')}\n".encode()
        ti = tarfile.TarInfo("PACKAGE"); ti.size = len(man); t.addfile(ti, io.BytesIO(man))
        for p, data in files.items():
            ti = tarfile.TarInfo(p); ti.size = len(data); ti.mode = 0o755 if p.startswith("bin/") else 0o644; t.addfile(ti, io.BytesIO(data))
    path = f"{outdir}/{name}.tar"; open(path, "wb").write(buf.getvalue())
    out.append(f'  .quad s{i}n, s{i}v, s{i}d, d{i}s, d{i}e')
    strs.append(f's{i}n: .asciz "{name}"\ns{i}v: .asciz "{ver}"\ns{i}d: .asciz "{desc}"\n.balign 8\nd{i}s: .incbin "{path}"\nd{i}e:\n.balign 8')
open(f"{outdir}/index.txt","w").write("".join(f"{n}|{v}|{n}.tar|{d}\n" for n,v,d,_ in PKGS))
out.append('  .quad 0,0,0,0,0'); out += strs; out.append('.section .note.GNU-stack,"",@progbits')
open(asm, "w").write("\n".join(out) + "\n")
