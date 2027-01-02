#!/usr/bin/env python3
"""Ölçüm: ISO'nun yeri nereye gidiyor, hangi sıkıştırma ne kazandırır (boyut) / RAM'i kim yiyor (ram).
Kullanım: sudo python3 tools/olcum.py boyut|ram ISO [VM içinde çalışacak betik]"""
import http.server, os, re, resource, subprocess, sys, threading, time
mod, iso = sys.argv[1], sys.argv[2]
sh = lambda c: subprocess.run(c, shell=True, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout
def sure(c):
    a, t = resource.getrusage(resource.RUSAGE_CHILDREN), time.time(); o = sh(c); b = resource.getrusage(resource.RUSAGE_CHILDREN)
    return f'{time.time() - t:.0f} sn, işlemci {b.ru_utime + b.ru_stime - a.ru_utime - a.ru_stime:.0f} sn', o
if mod == 'boyut':
    os.makedirs('/mnt/iso', exist_ok=True); sh(f'mount -o loop,ro {iso} /mnt/iso'); print(sh('find /mnt/iso -type f -size +1M -printf "%k KB %P\\n" | sort -rn | head -20'))
    F = '/mnt/iso/live/filesystem.squashfs'; print('açma (şimdiki)', sure(f'unsquashfs -q -n -d /tmp/kok {F}')[0], os.path.getsize(F) >> 20, 'MB', flush=True)
    print(sh('cd /tmp/kok; du -xm --max-depth=3 . | sort -rn | head -45')); print(sh("dpkg-query --admindir=/tmp/kok/var/lib/dpkg -W -f '${Installed-Size} ${Package}\\n' | sort -rn | head -40 | awk '{printf \"%d MB %s\\n\",$1/1024,$2}'")); print(sh('du -xsm /tmp/kok/var/cache/* /tmp/kok/var/lib/* /tmp/kok/boot/* | sort -rn | head -14'))
    for ad, o in (('zstd22 256K', '-comp zstd -Xcompression-level 22 -b 256K'), ('zstd22 1M', '-comp zstd -Xcompression-level 22 -b 1M'), ('xz bcj 1M', '-comp xz -Xbcj x86 -Xdict-size 100% -b 1M')):
        t, _ = sure(f'mksquashfs /tmp/kok /tmp/d.sq -noappend -no-progress -quiet {o}'); z = os.path.getsize('/tmp/d.sq') >> 20; t2, _ = sure('unsquashfs -q -n -d /tmp/ac /tmp/d.sq'); sh('rm -rf /tmp/ac'); print(f'{ad}: {z} MB  sıkıştırma {t}  açma {t2}', flush=True)
    i = sh('ls /mnt/iso/live/initrd* | tail -1').strip(); print(sh(f'''cd /tmp; lsinitramfs -l {i} | awk '{{s[gensub("^([^/]*/[^/]*/[^/]*/[^/]*).*","\\\\1",1,$9)]+=$5}} END{{for(k in s) if(s[k]>3e6) print int(s[k]/1e6),"MB",k}}' | sort -rn | head -20; unmkinitramfs {i} ird; ls ird; M=ird/main; [ -d $M ] || M=ird; (cd $M; find . | cpio -o -H newc 2>/dev/null) > r.cpio; ls -l {i} r.cpio; zstd -q -19 -k r.cpio -o r19; zstd -q --ultra -22 -k r.cpio -o r22; xz -9e --check=crc32 -T0 -k r.cpio; ls -l r19 r22 r.cpio.xz'''))
else:
    import runpy
    bitti = threading.Event(); betik = open(sys.argv[3], 'rb').read()
    class H(http.server.BaseHTTPRequestHandler):
        def do_GET(self): self.send_response(200); self.end_headers(); self.wfile.write(betik)
        def do_POST(self):
            print(self.rfile.read(int(self.headers['Content-Length'])).decode('utf-8', 'replace'), flush=True); self.send_response(200); self.end_headers()
            if self.path == '/son': bitti.set()
        def log_message(self, *a): pass
    threading.Thread(target=http.server.HTTPServer(('0.0.0.0', 8000), H).serve_forever, daemon=True).start()
    sys.argv = ['iso-test.py', iso]; os.environ['YALNIZ_ISLEV'] = '1'; M = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'iso-test.py'))
    def adim(s):
        time.sleep(8); M['tus'](s, 'ret'); time.sleep(75); M['tus'](s, 'ctrl-alt-f2'); time.sleep(5); M['yaz'](s, 'curl 10.0.2.2:8000/o>o;sh o\n'); bitti.wait(900); M['tus'](s, 'ctrl-alt-f7'); time.sleep(4); M['kare'](s, 'olcum-son')
    M['ac']('olcum', False, adim, os.environ.get('VMRAM') or '2048')
