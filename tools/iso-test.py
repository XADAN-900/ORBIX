#!/usr/bin/env python3
"""ISO'yu QEMU'da açar, ekran görüntülerini kareler/ içine koyar ve küçük hallerini günlüğe base64 yazar.
Kullanım: sudo python3 tools/iso-test.py ORBIX-OS-amd64.iso"""
import base64, json, os, shutil, socket, subprocess, sys, time
ISO = sys.argv[1]; os.makedirs('kareler', exist_ok=True)
def kare(s, ad):
    s.send(b'screendump /tmp/o.ppm\n'); time.sleep(2)
    subprocess.run(['convert', '/tmp/o.ppm', f'kareler/{ad}.png'])
    subprocess.run(['convert', '/tmp/o.ppm', '-resize', '1000x', '-quality', '55', f'/tmp/{ad}.jpg'])
    b = base64.b64encode(open(f'/tmp/{ad}.jpg', 'rb').read()).decode()
    for i in range(0, len(b), 4000): print(f'@@{ad}@@{b[i:i+4000]}', flush=True)
def tus(s, *k):
    for x in k: s.send(f'sendkey {x}\n'.encode()); time.sleep(.12)
def yaz(s, t):
    m = {' ': 'spc', '-': 'equal', ';': 'shift-backslash', '\n': 'ret', '\t': 'tab', '/': 'shift-7', '>': 'shift-less', '.': 'slash', 'i': 'apostrophe'}   # Türkçe Q
    tus(s, *[m.get(c, c) for c in t])
def ac(ad, efi, adimlar, ram='2048', iso=True):
    a = ['qemu-system-x86_64', '-m', ram, '-smp', '2', '-vga', 'std', '-display', 'none', '-nic', 'user,model=e1000', '-monitor', 'unix:/tmp/mon,server,nowait', '-qmp', 'unix:/tmp/qmp,server,nowait', '-device', 'qemu-xhci', '-device', 'usb-tablet', '-drive', f'file=/tmp/{ad}.qcow2,if=virtio']
    if iso: a += ['-cdrom', ISO, '-boot', 'd']; subprocess.run(['qemu-img', 'create', '-q', '-f', 'qcow2', f'/tmp/{ad}.qcow2', '30G'])
    a += ['-enable-kvm', '-cpu', 'host'] if os.path.exists('/dev/kvm') else []
    if efi and iso: shutil.copy('/usr/share/OVMF/OVMF_VARS_4M.fd', f'/tmp/{ad}.vars')
    if efi: a += ['-drive', 'if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd', '-drive', f'if=pflash,format=raw,file=/tmp/{ad}.vars']
    p = subprocess.Popen(a); time.sleep(1); s = socket.socket(socket.AF_UNIX); s.connect('/tmp/mon'); adimlar(s)
    s.send(b'quit\n'); p.wait(20)
def bios(s):
    time.sleep(8); tus(s, 'down', 'up'); time.sleep(1); kare(s, 'bios-menu'); tus(s, 'ret')
    time.sleep(75); kare(s, 'bios-masaustu'); tus(s, 'ret'); time.sleep(4); kare(s, 'bios-masaustu2')
    tus(s, 'ctrl-alt-f2'); time.sleep(5); yaz(s, 'free;locale;systemctl --failed;ls /opt/orbix/debs/efi\n'); time.sleep(4); kare(s, 'bios-konsol')
    yaz(s, 'clear;ps -eo rss,comm --sort -rss;cat /home/orbix/.cache/orbix/orbixd.log\n'); time.sleep(2)
def tik(x, y):
    """1280x800 ekranda (x, y) noktasına tıklar"""
    q = socket.socket(socket.AF_UNIX); q.connect('/tmp/qmp'); q.recv(4096); q.send(b'{"execute":"qmp_capabilities"}\n'); q.recv(4096)
    def ev(e): q.send((json.dumps({'execute': 'input-send-event', 'arguments': {'events': e}}) + '\n').encode()); q.recv(4096); time.sleep(.15)
    ev([{'type': 'abs', 'data': {'axis': a, 'value': int(v / m * 32767)}} for a, v, m in (('x', x, 1280), ('y', y, 800))])
    for d in (True, False): ev([{'type': 'btn', 'data': {'button': 'left', 'down': d}}])
    q.close(); time.sleep(1)
ILERI = (1008, 675)   # sihirbazın "Sonraki" düğmesi (1280x800)
def kur(s, ad):
    time.sleep(8); tus(s, 'down', 'up', 'down'); time.sleep(1); tus(s, 'ret'); time.sleep(150); kare(s, ad + '-1')
    for i in (2, 3, 4): tik(*ILERI); time.sleep(6); kare(s, f'{ad}-{i}')
    for a in ADIM: 
        if a[0] == 'tik': tik(a[1], a[2])
        elif a[0] == 'yaz': yaz(s, a[1])
        elif a[0] == 'tus': tus(s, *a[1:])
        elif a[0] == 'bekle': time.sleep(a[1])
        elif a[0] == 'kare': kare(s, f'{ad}-{a[1]}')
ADIM = json.load(open(sys.argv[2])) if len(sys.argv) > 2 else []
ad0 = ['']
def diskten(s):   # kurulumdan sonra ISO'suz açılış
    time.sleep(12); kare(s, ad0[0] + '-disk-menu'); time.sleep(70); kare(s, ad0[0] + '-disk-acilis')
    yaz(s, 'deneme1234\n'); time.sleep(45); kare(s, ad0[0] + '-disk-masaustu')
if not ADIM: ac('bios', False, bios)
for ad, efi in ((('uefi', True), ('bios', False)) if ADIM and ADIM[0][0] != 'tek' else (('uefi', True),)):
    ad0[0] = ad
    ac(ad, efi, lambda s: kur(s, ad + '-kur'), '3072')
    if ADIM and ADIM[0][0] != 'tek': ac(ad, efi, lambda s: diskten(s), '2048', iso=False)
