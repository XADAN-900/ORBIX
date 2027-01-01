#!/usr/bin/env python3
"""ISO'yu QEMU'da açar, ekran görüntülerini kareler/ içine koyar ve küçük hallerini günlüğe base64 yazar.
Kullanım: sudo python3 tools/iso-test.py ORBIX-OS-amd64.iso"""
import base64, os, socket, subprocess, sys, time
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
    m = {' ': 'spc', '-': 'equal', ';': 'shift-comma', '\n': 'ret', '/': 'shift-7', '.': 'slash', 'i': 'apostrophe'}   # Türkçe Q
    tus(s, *[m.get(c, c) for c in t])
def ac(ad, efi, adimlar, ram='2048'):
    a = ['qemu-system-x86_64', '-m', ram, '-smp', '2', '-cdrom', ISO, '-boot', 'd', '-vga', 'std', '-display', 'none', '-nic', 'user,model=e1000', '-monitor', 'unix:/tmp/mon,server,nowait', '-drive', f'file=/tmp/{ad}.qcow2,if=virtio']
    subprocess.run(['qemu-img', 'create', '-q', '-f', 'qcow2', f'/tmp/{ad}.qcow2', '30G'])
    a += ['-enable-kvm', '-cpu', 'host'] if os.path.exists('/dev/kvm') else []
    if efi: a += ['-drive', 'if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd', '-drive', 'if=pflash,format=raw,snapshot=on,file=/usr/share/OVMF/OVMF_VARS_4M.fd']
    p = subprocess.Popen(a); time.sleep(1); s = socket.socket(socket.AF_UNIX); s.connect('/tmp/mon'); adimlar(s)
    s.send(b'quit\n'); p.wait(20)
def bios(s):
    time.sleep(8); tus(s, 'down', 'up'); time.sleep(1); kare(s, 'bios-menu'); tus(s, 'ret')
    time.sleep(75); kare(s, 'bios-masaustu'); tus(s, 'ret'); time.sleep(4); kare(s, 'bios-masaustu2')
    tus(s, 'ctrl-alt-f2'); time.sleep(5); yaz(s, 'free;id;systemctl --failed;ls -l /opt/orbix/debs/efi\n'); time.sleep(4); kare(s, 'bios-konsol')
    yaz(s, 'clear;ps -eo rss,comm --sort -rss;cat /home/orbix/.cache/orbix/orbixd.log\n'); time.sleep(2)
def uefi(s):
    time.sleep(12); tus(s, 'down'); time.sleep(1); kare(s, 'uefi-menu'); tus(s, 'ret')
    time.sleep(95); kare(s, 'uefi-kur')
ac('bios', False, bios); ac('uefi', True, uefi, '3072')
