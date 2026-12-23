#!/usr/bin/env python3
"""ISO'yu QEMU'da acar; ekran goruntusu ve acilis raporu uretir."""
import os, socket, subprocess, sys, time
iso, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
serial = f"{out}/serial.log"
kvm = ["-enable-kvm", "-cpu", "host"] if os.path.exists("/dev/kvm") else []
p = subprocess.Popen(["qemu-system-x86_64", *kvm, "-m", "3072", "-smp", "2", "-cdrom", iso, "-boot", "d", "-display", "none", "-vga", "virtio",
    "-serial", f"file:{serial}", "-monitor", "unix:/tmp/mon,server,nowait", "-fw_cfg", "name=opt/orbix-ci,string=1", "-nic", "user,model=virtio-net-pci"])
ok, t0 = False, time.time()
def shot(name):
    s = socket.socket(socket.AF_UNIX); s.connect("/tmp/mon"); s.sendall(f"screendump {out}/{name}.ppm\n".encode()); time.sleep(2); s.close()
time.sleep(6); shot("boot")
while time.time() - t0 < (420 if kvm else 1200) and p.poll() is None:
    time.sleep(10)
    if os.path.exists(serial) and b"ORBIX-REPORT-END" in open(serial, "rb").read():
        ok = True; break
m = socket.socket(socket.AF_UNIX); m.connect("/tmp/mon")
m.sendall(f"screendump {out}/screen.ppm\n".encode()); time.sleep(3); p.kill()
log = open(serial, errors="replace").read()
open(f"{out}/report.txt", "w").write(log[log.find("ORBIX-REPORT-BEGIN"):] if ok else "REPORT MISSING\n" + log[-3000:])
sys.exit(0 if ok and "NOT RUNNING" not in log else 1)
