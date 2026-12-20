#!/usr/bin/env python3
"""ORBIX Installer testi (UEFI): ISO'dan acar, 64 MiB bos diske 'install 0 --yes' yapar, sonra ISO'suz sadece o diskten acar."""
import subprocess, sys, time, socket, os, shutil
iso = sys.argv[1]; img = "build/install-disk.img"; ser1 = "build/serial-install-1.log"; ser2 = "build/serial-install-2.log"
open(img, "wb").write(bytes(64 * 1024 * 1024))
def run(extra, serial, steps):
    sock = "/tmp/orbix-inst.sock"
    for f in (serial, sock):
        if os.path.exists(f): os.remove(f)
    vars_ = "/tmp/OVMF_VARS-inst.fd"; shutil.copy("/usr/share/OVMF/OVMF_VARS_4M.fd", vars_)
    cmd = ["qemu-system-x86_64", "-m", "512M", "-machine", "q35", "-device", "ahci,id=ahci0", "-drive", f"id=d0,file={img},if=none,format=raw", "-device", "ide-hd,drive=d0,bus=ahci0.0",
           "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd", "-drive", f"if=pflash,format=raw,file={vars_}",
           "-serial", f"file:{serial}", "-monitor", f"unix:{sock},server,nowait", "-display", "none", "-vga", "std", "-no-reboot"] + extra
    p = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(50):
        if os.path.exists(sock): break
        time.sleep(0.1)
    m = socket.socket(socket.AF_UNIX); m.connect(sock); m.settimeout(2)
    def c(x):
        m.sendall((x + "\n").encode()); time.sleep(0.15)
        try: m.recv(65536)
        except Exception: pass
    def keys(s):
        n = {" ": "spc", "\n": "ret", "-": "minus"}
        for ch in s: c("sendkey " + n.get(ch, ch)); time.sleep(0.05)
    def log():
        try: return open(serial, errors="replace").read()
        except FileNotFoundError: return ""
    for _ in range(180):
        if "ORBIX READY" in log(): break
        time.sleep(0.5)
    steps(c, keys, log); L = log()
    c("screendump /tmp/inst-%s.ppm" % os.path.basename(serial)); p.terminate(); p.wait(); return L
def s1(c, keys, log):
    time.sleep(3); c("sendkey ctrl-alt-t"); time.sleep(1); keys("install 0 --yes\n")
    for _ in range(120):
        if "[install] done" in log() or "install failed" in log(): break
        time.sleep(0.5)
    time.sleep(2)
L1 = run(["-cdrom", iso, "-boot", "d"], ser1, s1)
ok1 = "[install] done: disk 0 bootable" in L1
print(("PASS" if ok1 else "FAIL"), "installer wrote disk")
L2 = run([], ser2, lambda c, k, l: time.sleep(3))
ok2 = "ORBIX READY" in L2 and "installed=1" in L2
print(("PASS" if ok2 else "FAIL"), "installed disk boots by itself (no ISO) via UEFI")
sys.exit(0 if ok1 and ok2 else 1)
