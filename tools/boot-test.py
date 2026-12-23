#!/usr/bin/env python3
"""ISO'yu QEMU'da acar (bios|uefi), ekran goruntuleri alir, dock ve menuye tiklar, rapor uretir."""
import json, os, socket, subprocess, sys, time
iso, out, mode = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(out, exist_ok=True)
serial = f"{out}/{mode}-serial.log"
kvm = ["-enable-kvm", "-cpu", "host"] if os.path.exists("/dev/kvm") else []
fw = ["-bios", "/usr/share/ovmf/OVMF.fd"] if mode == "uefi" else []
p = subprocess.Popen(["qemu-system-x86_64", *kvm, *fw, "-m", "3072", "-smp", "2", "-cdrom", iso, "-boot", "d", "-display", "none", "-vga", "virtio",
    "-serial", f"file:{serial}", "-qmp", f"unix:/tmp/qmp-{mode},server,nowait", "-usb", "-device", "usb-tablet",
    "-fw_cfg", "name=opt/orbix-ci,string=1", "-nic", "user,model=virtio-net-pci"])
time.sleep(1)
s = socket.socket(socket.AF_UNIX); s.connect(f"/tmp/qmp-{mode}"); f = s.makefile("rw")
def cmd(name, **args):
    f.write(json.dumps({"execute": name, "arguments": args}) + "\n"); f.flush()
    while True:
        r = json.loads(f.readline())
        if "return" in r or "error" in r: return r
f.readline(); cmd("qmp_capabilities")
def shot(name): cmd("screendump", filename=os.path.abspath(f"{out}/{mode}-{name}.ppm")); time.sleep(1)
def size():
    from PIL import Image
    shot("size"); im = Image.open(f"{out}/{mode}-size.ppm"); wh = im.size; os.remove(f"{out}/{mode}-size.ppm"); return wh
def click(x, y, w, h):
    mv = [{"type": "abs", "data": {"axis": a, "value": int(v * 32767 / m)}} for a, v, m in (("x", x, w), ("y", y, h))]
    cmd("input-send-event", events=mv); time.sleep(0.5)
    for down in (True, False):
        cmd("input-send-event", events=[{"type": "btn", "data": {"button": "left", "down": down}}]); time.sleep(0.15)
for t in (1, 2, 3):
    time.sleep(3); shot(f"boot{t}")
ok, t0 = False, time.time()
while time.time() - t0 < (420 if kvm else 1200) and p.poll() is None:
    time.sleep(10)
    if os.path.exists(serial) and b"ORBIX-REPORT-END" in open(serial, "rb").read():
        ok = True; break
shot("desktop")
w, h = size()
# dock: 7 simge, 80 px aralik, ortali
dock = {n: (w // 2 + (i - 3) * 80, h - 50) for i, n in enumerate("terminal files editor settings monitor web install".split())}
for name in ("terminal", "files", "install"):
    click(*dock[name], w, h); time.sleep(15); shot(f"open-{name}")
click(35, 13, w, h); time.sleep(4); shot("menu")
p.kill()
log = open(serial, errors="replace").read()
open(f"{out}/{mode}-report.txt", "w").write(log[log.find("ORBIX-REPORT-BEGIN"):] if ok else "REPORT MISSING\n" + log[-3000:])
sys.exit(0 if ok and "NOT RUNNING" not in log else 1)
