#!/usr/bin/env python3
"""Kalicilik testi: 1. acilista ORBFS formatla + /home dosyasi yaz + sync; yeniden baslat; 2. acilista dosya /home'a otomatik geri yuklenmeli."""
import subprocess, sys, time, socket, os, shutil
iso = sys.argv[1]; img = "build/persist-disk.img"
open(img, "wb").write(bytes(16 * 1024 * 1024))
def run(serial, steps):
    sock = "/tmp/orbix-pers.sock"
    for f in (serial, sock):
        if os.path.exists(f): os.remove(f)
    cmd = ["qemu-system-x86_64", "-m", "512M", "-cdrom", iso, "-boot", "d", "-device", "ahci,id=ahci0", "-drive", f"id=d0,file={img},if=none,format=raw", "-device", "ide-hd,drive=d0,bus=ahci0.0",
           "-serial", f"file:{serial}", "-monitor", f"unix:{sock},server,nowait", "-display", "none", "-vga", "std", "-no-reboot"]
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
        n = {" ": "spc", "\n": "ret", "-": "minus", "/": "slash", ".": "dot"}
        for ch in s: c("sendkey " + n.get(ch, ch)); time.sleep(0.05)
    def log():
        try: return open(serial, errors="replace").read()
        except FileNotFoundError: return ""
    for _ in range(180):
        if "ORBIX READY" in log(): break
        time.sleep(0.5)
    time.sleep(3); c("sendkey ctrl-alt-t"); time.sleep(1); steps(keys); L = log(); p.terminate(); p.wait(); return L
def s1(keys):
    keys("orbfs format 0 --yes\n"); time.sleep(2); keys("file write /home/note.txt survived a reboot\n"); time.sleep(1); keys("sync\n"); time.sleep(3)
L1 = run("build/serial-persist-1.log", s1); ok1 = "[orbfs] sync: 1 files (1 written)" in L1
print(("PASS" if ok1 else "FAIL"), "file written to /home and synced to ORBFS")
L2 = run("build/serial-persist-2.log", lambda k: time.sleep(1)); ok2 = "[orbfs] restored 1 files into /home" in L2
print(("PASS" if ok2 else "FAIL"), "after reboot the file is restored from disk automatically")
sys.exit(0 if ok1 and ok2 else 1)
