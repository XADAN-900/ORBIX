#!/usr/bin/env python3
"""ISO'yu gerçek VirtualBox'ta (varsayılan ayarlarla, 2 GB RAM) açar ve ekran görüntülerini günlüğe yazar.
Kullanım: sudo python3 tools/vbox-test.py ORBIX-OS-amd64.iso [bios|efi]"""
import base64, os, subprocess, sys, time
ISO, FW = os.path.abspath(sys.argv[1]), (sys.argv[2] if len(sys.argv) > 2 else 'bios')
os.makedirs('kareler', exist_ok=True)
def vb(*a, chk=True):
    r = subprocess.run(['VBoxManage', *a], capture_output=True, text=True)
    if r.returncode and chk: print('VBoxManage', a, r.stderr[-800:], flush=True)
    return r.stdout
N = 'orbix-' + FW
vb('createvm', '--name', N, '--ostype', 'Debian_64', '--register')
vb('modifyvm', N, '--memory', '2048', '--cpus', '2', '--vram', '16', '--graphicscontroller', 'vmsvga', '--firmware', FW, '--mouse', 'usbtablet', '--usb-ohci', 'on', '--audio-enabled', 'off', '--nic1', 'nat')
vb('storagectl', N, '--name', 'IDE', '--add', 'ide')
vb('storageattach', N, '--storagectl', 'IDE', '--port', '0', '--device', '0', '--type', 'dvddrive', '--medium', ISO)
print(vb('startvm', N, '--type', 'headless'), flush=True)
def kare(ad):
    f = f'kareler/vbox-{FW}-{ad}.png'
    vb('controlvm', N, 'screenshotpng', f)
    if not os.path.exists(f): return
    print(ad, subprocess.run(['identify', '-format', '%wx%h', f], capture_output=True, text=True).stdout)
    j = f'/tmp/{ad}.jpg'; subprocess.run(['convert', f, '-resize', '900x>', '-quality', '60', j])
    b = base64.b64encode(open(j, 'rb').read()).decode()
    for i in range(0, len(b), 4000): print(f'@@vbox-{FW}-{ad}@@{b[i:i+4000]}', flush=True)
def tus(*k): vb('controlvm', N, 'keyboardputscancode', *k)
time.sleep(9)
if len(sys.argv) > 3:   # yalnız GRUB'un gördüğü ekran kipleri
    tus('2e', 'ae'); time.sleep(2); vb('controlvm', N, 'keyboardputstring', 'terminal_output console; videoinfo\n'); time.sleep(3); kare('kipler'); vb('controlvm', N, 'poweroff'); raise SystemExit
tus('e0', '50', 'e0', 'd0'); time.sleep(1); tus('e0', '48', 'e0', 'c8'); time.sleep(1); kare('menu')
tus('1c', '9c'); time.sleep(4); kare('yukleme'); time.sleep(14); kare('acilis')
time.sleep(70); kare('masaustu')
vb('controlvm', N, 'poweroff')
