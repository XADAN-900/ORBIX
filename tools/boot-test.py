#!/usr/bin/env python3
"""ISO'yu QEMU'da acar (bios|uefi), ekran goruntuleri alir, dock ve menuye tiklar, rapor uretir."""
import json, os, socket, subprocess, sys, time
iso, out, mode = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(out, exist_ok=True)
serial = f"{out}/{mode}-serial.log"
kvm = ["-enable-kvm", "-cpu", "host"] if os.path.exists("/dev/kvm") else []
fw = ["-bios", "/usr/share/ovmf/OVMF.fd"] if mode == "uefi" else []
disk = f"/tmp/disk-{mode}.img"
with open(disk, "wb") as d: d.truncate(20 << 30)
p = subprocess.Popen(["qemu-system-x86_64", *kvm, *fw, "-m", "1024", "-smp", "2", "-cdrom", iso, "-boot", "d", "-drive", f"file={disk},format=raw,if=virtio", "-display", "none", "-vga", "none", "-device", "virtio-vga,xres=%d,yres=%d" % ((1440, 900) if mode == "uefi" else (1024, 600)),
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
from PIL import Image
def find(color, y0, y1, tag):
    shot(tag); im = Image.open(f"{out}/{mode}-{tag}.ppm").convert("RGB"); W, H = im.size
    pts = [(x, y) for y in range(max(0, int(H * y0)), int(H * y1)) for x in range(W) if sum(abs(a - b) for a, b in zip(im.getpixel((x, y)), color)) < 24]
    if len(pts) < 20: return None
    xs = sorted(p[0] for p in pts); ys = sorted(p[1] for p in pts); return xs[len(xs)//2], ys[len(ys)//2], W, H
def move(x, y, w, h):
    cmd("input-send-event", events=[{"type": "abs", "data": {"axis": a, "value": int(v * 32767 / m)}} for a, v, m in (("x", x, w), ("y", y, h))])
def key(q, shift=False):
    k = ([{"type": "qcode", "data": "shift"}] if shift else []) + [{"type": "qcode", "data": q}]; cmd("send-key", keys=k); time.sleep(0.15)
colors = {"terminal": (112, 98, 232), "files": (228, 156, 56), "install": (62, 184, 134)}
pos = {n: find(c, 0.82, 1.0, "find") for n, c in colors.items()}
STEP = (pos["files"][0] - pos["terminal"][0]) if pos["files"] and pos["terminal"] else 56  # Firefox en sagda
# once Firefox tek basina (taze acilista), sonra kapat
if pos["install"]:
    click(pos["install"][0] + STEP, pos["install"][1], pos["install"][2], pos["install"][3]); time.sleep(60); shot("firefox-alone")
    cmd("send-key", keys=[{"type": "qcode", "data": "ctrl"}, {"type": "qcode", "data": "q"}]); time.sleep(8)
if pos["terminal"]:
    move(*pos["terminal"]); time.sleep(3); shot("hover-dock")
    click(*pos["terminal"]); time.sleep(5); shot("open-terminal-5s"); time.sleep(10)
    for ch in "orb help": key({" ": "spc"}.get(ch, ch))
    key("ret"); time.sleep(4); shot("orb")
    for ch in "clear": key(ch)
    key("ret"); time.sleep(1)
    for ch in "sudo orb install -y htop": key({" ": "spc", "-": "minus"}.get(ch, ch))
    key("ret"); time.sleep(120); shot("orb-install")
    b = find((226, 92, 68), 0.0, 0.5, "find")
    if b: move(b[0], b[1], b[2], b[3]); time.sleep(2); shot("hover-close")
for n in ("files", "install"):
    if pos[n]: click(*pos[n]); time.sleep(20); shot(f"open-{n}")
w, h = size()
click(35, 13, w, h); time.sleep(6); shot("menu")
click(380, 199, w, h); time.sleep(4); shot("menu-all")
key("esc"); time.sleep(2)
if pos["install"]: click(pos["install"][0] + STEP, pos["install"][1], w, h); time.sleep(60); shot("open-web")
if os.path.exists(f"{out}/{mode}-find.ppm"): os.remove(f"{out}/{mode}-find.ppm")
missing = [n for n, v in pos.items() if not v]
if missing: open(f"{out}/{mode}-missing.txt", "w").write(" ".join(missing))
p.kill()
log = open(serial, errors="replace").read()
open(f"{out}/{mode}-report.txt", "w").write(log[log.find("ORBIX-REPORT-BEGIN"):] if ok else "REPORT MISSING\n" + log[-3000:])
sys.exit(0 if ok and "NOT RUNNING" not in log else 1)
