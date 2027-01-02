#!/usr/bin/env python3
"""ISO'yu QEMU'da açar, ekran görüntülerini kareler/ içine koyar ve küçük hallerini günlüğe base64 yazar.
Kullanım: sudo python3 tools/iso-test.py ORBIX-OS-amd64.iso"""
import base64, json, os, shutil, socket, subprocess, sys, time
ISO = sys.argv[1]; os.makedirs('kareler', exist_ok=True)
def yayin(ad, en=1000):
    subprocess.run(['convert', '/tmp/o.ppm', f'kareler/{ad}.png'])
    subprocess.run(['convert', '/tmp/o.ppm', '-resize', f'{en}x', '-quality', '55', f'/tmp/{ad}.jpg'])
    b = base64.b64encode(open(f'/tmp/{ad}.jpg', 'rb').read()).decode()
    for i in range(0, len(b), 4000): print(f'@@{ad}@@{b[i:i+4000]}', flush=True)
def kare(s, ad):
    s.send(b'screendump /tmp/o.ppm\n'); time.sleep(2); yayin(ad)
def tus(s, *k):
    for x in k: s.send(f'sendkey {x}\n'.encode()); time.sleep(.12)
def yaz(s, t):
    m = {' ': 'spc', '-': 'equal', ';': 'shift-backslash', '\n': 'ret', '\t': 'tab', '/': 'shift-7', '>': 'shift-less', '.': 'slash', ':': 'shift-slash', 'i': 'apostrophe', 'ü': 'bracket_right', '_': 'shift-equal', '*': 'minus'}   # Türkçe Q
    tus(s, *[m.get(c, c) for c in t])
def ac(ad, efi, adimlar, ram='2048', iso=True):
    a = ['qemu-system-x86_64', '-m', ram, '-smp', '2', '-vga', 'std', '-display', 'none', '-nic', 'user,model=e1000', '-monitor', 'unix:/tmp/mon,server,nowait', '-qmp', 'unix:/tmp/qmp,server,nowait', '-device', 'qemu-xhci', '-device', 'usb-tablet', '-drive', f'file=/tmp/{ad}.qcow2,if=virtio']
    if iso: a += ['-cdrom', ISO, '-boot', 'd']; subprocess.run(['qemu-img', 'create', '-q', '-f', 'qcow2', f'/tmp/{ad}.qcow2', '30G'])
    a += ['-enable-kvm', '-cpu', 'host'] if os.path.exists('/dev/kvm') else []
    if efi and iso: shutil.copy('/usr/share/OVMF/OVMF_VARS_4M.fd', f'/tmp/{ad}.vars')
    if efi: a += ['-drive', 'if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd', '-drive', f'if=pflash,format=raw,file=/tmp/{ad}.vars']
    p = subprocess.Popen(a); time.sleep(1); s = socket.socket(socket.AF_UNIX); s.connect('/tmp/mon'); adimlar(s)
    s.send(b'quit\n'); p.wait(20)
def tik(x, y, bas=True, bek=1):
    """1280x800 ekranda (x, y) noktasına gider, bas ise tıklar"""
    q = socket.socket(socket.AF_UNIX); q.connect('/tmp/qmp'); q.recv(4096); q.send(b'{"execute":"qmp_capabilities"}\n'); q.recv(4096)
    def ev(e): q.send((json.dumps({'execute': 'input-send-event', 'arguments': {'events': e}}) + '\n').encode()); q.recv(4096); time.sleep(.15 if bas else .01)
    ev([{'type': 'abs', 'data': {'axis': a, 'value': int(v / m * 32767)}} for a, v, m in (('x', x, 1280), ('y', y, 800))])
    for d in ((True, False) if bas else ()): ev([{'type': 'btn', 'data': {'button': 'left', 'down': d}}])
    q.close(); time.sleep(bek)
def film(s, ad, n, ara):
    """n kare çeker, tek levhada birleştirir (açılışta bozulma var mı)"""
    fs = []
    for i in range(n):
        s.send(f'screendump /tmp/f{i:02d}.ppm\n'.encode()); time.sleep(ara); fs.append(f'/tmp/f{i:02d}.ppm')
    subprocess.run(['montage', *[f for f in fs if os.path.exists(f)], '-tile', '6x', '-geometry', '330x206+3+3', '-background', '#444', '/tmp/o.ppm'])
    yayin(ad, 2000)
def bios(s):
    time.sleep(8); tus(s, 'down', 'up'); time.sleep(1); kare(s, 'bios-menu'); tus(s, 'ret')
    time.sleep(10); film(s, 'bios-acilis-film', 48, .4); time.sleep(20); kare(s, 'bios-masaustu')
    tik(20, 15); time.sleep(1); kare(s, 'bios-uygulama-menusu'); tik(400, 250, False); tus(s, 'esc'); time.sleep(.6)
    for x in range(480, 620, 6): tik(x, 755, False, .01)
    time.sleep(.6); kare(s, 'bios-dock'); tik(620, 755); time.sleep(3); kare(s, 'bios-uygulama')
    # RAM, arayüz boştayken ölçülür
    tus(s, 'ctrl-alt-f2'); time.sleep(5); yaz(s, 'free -m;localectl;systemctl --failed;uptime;wc -c .cache/orbix/orbixd.log\n'); time.sleep(4); kare(s, 'bios-konsol'); tus(s, 'ctrl-alt-f7'); time.sleep(4)
    # tarayıcı kısayolları hiçbir şey açmamalı
    for k in ('f12', 'ctrl-shift-i', 'ctrl-shift-j', 'ctrl-shift-c', 'ctrl-p', 'ctrl-u', 'f5', 'ctrl-r', 'f11', 'ctrl-n', 'ctrl-t', 'ctrl-w'): tus(s, k); time.sleep(1)
    kare(s, 'kisayol')
    # terminalden ilk kurulum: paket listesi kendiliğinden inmeli
    tus(s, 'ctrl-alt-t'); time.sleep(4); yaz(s, 'sudo apt install btop\n'); time.sleep(60); kare(s, 'apt-btop'); yaz(s, 'btop\n'); time.sleep(5); kare(s, 'btop'); tus(s, 'q'); time.sleep(1); tus(s, 'alt-f4'); time.sleep(3); kare(s, 'alt-f4')
    # mağaza: ara, kur, aç
    tik(455, 755); time.sleep(5); kare(s, 'magaza'); yaz(s, 'cmatrix'); time.sleep(5); kare(s, 'magaza-ara'); tik(724, 205); time.sleep(2); kare(s, 'magaza-kuruyor'); time.sleep(30); kare(s, 'magaza-kuruldu'); tik(724, 205); time.sleep(5); kare(s, 'magaza-acildi'); tus(s, 'ctrl-c'); time.sleep(1); kare(s, 'magaza-ctrlc'); tus(s, 'alt-f4'); time.sleep(2)
    # bütün paketler uygulama olarak: kategori, yan paketi arama, yan paketleriyle kurulum
    tik(250, 405); time.sleep(4); kare(s, 'paket-oyun'); tik(272, 121); tus(s, 'ctrl-a'); yaz(s, 'avcodec'); time.sleep(4); kare(s, 'paket-ara')
    tik(272, 121); tus(s, 'ctrl-a'); yaz(s, 'vlc'); time.sleep(4); kare(s, 'paket-vlc'); tik(500, 205); time.sleep(6); kare(s, 'paket-detay'); tik(272, 121); tus(s, 'ctrl-a'); yaz(s, 'vlc '); time.sleep(4); tik(724, 205); time.sleep(8); kare(s, 'paket-iniyor'); time.sleep(75); kare(s, 'paket-kuruldu'); tik(500, 205); time.sleep(6); kare(s, 'paket-detay2')
    tus(s, 'ctrl-alt-f2'); time.sleep(3); yaz(s, 'clear;dpkg -l;clear;free -m;df -h;ls -la .cache/orbix\n'); time.sleep(3); kare(s, 'paket-ram'); tus(s, 'ctrl-alt-f7'); time.sleep(2)
ILERI = (1008, 675)   # sihirbazın "Sonraki" düğmesi (1280x800)
def kur(s, ad):
    time.sleep(8); tus(s, 'down', 'up', 'down'); time.sleep(1); tus(s, 'ret'); time.sleep(150); kare(s, ad + '-1')
    if ad.startswith('uefi'): tik(762, 577); yaz(s, 'tür'); time.sleep(.5); tus(s, 'ret'); time.sleep(3); kare(s, ad + '-dil')   # Türkçe kurulum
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
    film(s, ad0[0] + '-disk-film', 30, 1.5); time.sleep(20); kare(s, ad0[0] + '-disk-giris')
    yaz(s, 'deneme1234\n'); time.sleep(40); tik(20, 15); time.sleep(1); kare(s, ad0[0] + '-disk-masaustu')
if __name__ == '__main__' and not ADIM: ac('bios', False, bios)
SEC = os.environ.get('SEC')
for ad, efi in () if __name__ != '__main__' else ((('uefi', True), ('bios', False)) if ADIM and ADIM[0][0] != 'tek' else (('uefi', True),)):
    if SEC and ad != SEC: continue
    ad0[0] = ad
    ac(ad, efi, lambda s: kur(s, ad + '-kur'), '3072')
    if ADIM and ADIM[0][0] != 'tek': ac(ad, efi, lambda s: diskten(s), '2048', iso=False)
