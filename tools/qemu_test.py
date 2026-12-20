#!/usr/bin/env python3
"""ORBIX QEMU boot testi. Kullanim: qemu_test.py <iso> [--uefi] [--recovery] [--shots dizin]
Seri port ciktisini dogrular, tusa basar, ekran goruntusu alir. Basarisizsa cikis kodu 1."""
import subprocess, sys, time, socket, os, shutil, argparse
ap = argparse.ArgumentParser()
ap.add_argument("iso"); ap.add_argument("--uefi", action="store_true"); ap.add_argument("--recovery", action="store_true")
ap.add_argument("--shots", default="build/shots"); ap.add_argument("--timeout", type=int, default=90)
a = ap.parse_args()
os.makedirs(a.shots, exist_ok=True)
tag = ("uefi" if a.uefi else "bios") + ("-recovery" if a.recovery else "-live")
import os,tempfile
_d=tempfile.mkdtemp(); open(_d+"/hello.txt","w").write("hello from host http\n")
from PIL import Image as _I
_im=_I.new("RGB",(64,48),(200,60,90)); _im.save(_d+"/t.png"); _im.save(_d+"/t.jpg")
_srv=subprocess.Popen(["python3","-m","http.server","18080","--bind","127.0.0.1","-d",_d],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
import atexit; atexit.register(_srv.terminate)
serial = f"build/serial-{tag}.log"; sock = f"/tmp/orbix-mon-{tag}.sock"
for f in (serial, sock):
    if os.path.exists(f): os.remove(f)
disk = "build/test-disk.img"
if not os.path.exists(disk):
    img = bytearray(8 * 1024 * 1024); img[512:512 + 26] = b"ORBIX-DISK-TEST sector one"; open(disk, "wb").write(img)
cmd = ["qemu-system-x86_64", "-m", "512M", "-cdrom", a.iso, "-boot", "d",
       "-device", "ahci,id=ahci0", "-drive", f"id=d0,file={disk},if=none,format=raw,snapshot=on", "-device", "ide-hd,drive=d0,bus=ahci0.0",
       "-nic", "user,model=e1000", "-serial", f"file:{serial}",
       "-monitor", f"unix:{sock},server,nowait", "-display", "none", "-vga", "std", "-no-reboot"]
if a.uefi:
    vars_ = f"/tmp/OVMF_VARS-{tag}.fd"; shutil.copy("/usr/share/OVMF/OVMF_VARS_4M.fd", vars_)
    cmd += ["-machine", "q35", "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
            "-drive", f"if=pflash,format=raw,file={vars_}"]
p = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
def log(): 
    try: return open(serial, errors="replace").read()
    except FileNotFoundError: return ""
for _ in range(50):
    if os.path.exists(sock): break
    time.sleep(0.1)
mon = socket.socket(socket.AF_UNIX); mon.connect(sock); mon.settimeout(2); time.sleep(0.3)
def mcmd(c):
    mon.sendall((c + "\n").encode()); time.sleep(0.15)
    try: mon.recv(65536)
    except Exception: pass
def keys(s):
    names = {" ": "spc", "\n": "ret", "|": "shift-backslash", ">": "shift-dot", "-": "minus", "=": "equal", "/": "slash", ".": "dot", "_": "shift-minus", "\"": "shift-apostrophe", ":": "shift-semicolon"}
    for ch in s:
        mcmd("sendkey " + names.get(ch, ch)); time.sleep(0.05)
def shot(name):
    ppm = f"{a.shots}/{tag}-{name}.ppm"; mcmd(f"screendump {ppm}"); time.sleep(0.4)
    try:
        from PIL import Image; Image.open(ppm).save(ppm[:-4] + ".png"); os.remove(ppm)
    except Exception as e: print("shot error", e)
def wait(s, t):
    end = time.time() + t
    while time.time() < end:
        if s in log(): return True
        if p.poll() is not None: return False
        time.sleep(0.5)
    return False
results = []
def check(name, ok): results.append((name, ok)); print(("PASS " if ok else "FAIL ") + name)
try:
    if a.recovery:
        time.sleep(4); shot("menu"); keys("down"); keys("\n") if False else None
        mcmd("sendkey down"); mcmd("sendkey ret")
    else:
        time.sleep(4); shot("menu"); mcmd("sendkey ret")
    ok = wait("ORBIX READY", a.timeout)
    check("kernel boot (ORBIX READY on serial)", ok)
    L = log()
    check("bootloader reported", "Limine" in L)
    check("framebuffer detected", "framebuffer" in L)
    check("memory manager up", "[mem] heap" in L)
    check("interrupts enabled", "kesmeler etkin" in L)
    check("mode selected correctly", ("mode: recovery" in L) == a.recovery)
    if ok:
        time.sleep(3); shot("desktop")
        if not a.recovery: mcmd("sendkey ctrl-alt-t"); time.sleep(0.8)
        keys("system info\n"); time.sleep(1.5); shot("sysinfo")
        keys("hardware pci\n"); keys("hardware cpu\n"); time.sleep(1)
        keys("file write note.txt hello orbix\n"); keys("file read note.txt\n"); keys("file list | count\n"); keys("network status\n"); time.sleep(1)
        keys("disk list\n"); time.sleep(1); keys("disk read 0 1\n"); time.sleep(1.5)
        keys("network ping 10.0.2.2\n"); time.sleep(6); keys("file write keep.txt persisted on orbfs\n"); time.sleep(0.5); keys("orbfs format 0 --yes\n"); time.sleep(1.5); keys("orbfs save keep.txt\n"); time.sleep(1.5); keys("file remove keep.txt\n"); time.sleep(0.5); keys("orbfs mount 0\n"); time.sleep(1.5); keys("orbfs load keep.txt\n"); time.sleep(1.5); keys("file read keep.txt\n"); time.sleep(1); keys("network dhcp\n"); time.sleep(4); keys("network resolve example.com\n"); time.sleep(6); keys("testprogs\n"); time.sleep(1); keys("run /bin/hello\n"); time.sleep(2); keys("run /bin/sysinfo\n"); time.sleep(3); keys("download http://10.0.2.2:18080/t.png t.png\n"); time.sleep(3); keys("image view t.png\n"); time.sleep(1); mcmd("sendkey ctrl-alt-t"); time.sleep(0.8); keys("download http://10.0.2.2:18080/t.jpg t.jpg\n"); time.sleep(3); keys("image view t.jpg\n"); time.sleep(1); mcmd("sendkey ctrl-alt-t"); time.sleep(0.8); keys("run /bin/crash\n"); time.sleep(2); keys("run /bin/fileio\n"); time.sleep(2); keys("run /bin/libctest\n"); time.sleep(2); 
        if not a.recovery: keys("gui guidemo\n"); time.sleep(3); keys("q"); time.sleep(2); mcmd("sendkey ctrl-alt-t"); time.sleep(0.8)
        keys("beep 600 100\n"); time.sleep(1); keys("run /bin/wget http://10.0.2.2:18080/hello.txt\n"); time.sleep(4); keys("file write package name=demo version=1.0 description=demo\n"); time.sleep(0.5); keys("file write hello.txt hi\n"); time.sleep(0.5); keys("archive create demo.tar package hello.txt\n"); time.sleep(1); keys("package install demo.tar\n"); time.sleep(1.5); keys("package list\n"); time.sleep(1); keys("process spawn\n"); time.sleep(4); keys("process list\n"); time.sleep(1); keys("orb install primes\n"); time.sleep(1.5); keys("run primes\n"); time.sleep(2); keys("image demo\n"); time.sleep(0.5); keys("image view demo.bmp\n"); time.sleep(3); shot("commands")
        if not a.recovery:
            mcmd("sendkey ctrl-alt-e"); time.sleep(0.8)
            keys("hello orbix editor"); mcmd("sendkey ret"); keys("line two"); mcmd("sendkey ctrl-s"); time.sleep(0.8); shot("editor")
            mcmd("sendkey ctrl-alt-c"); time.sleep(0.8); keys("12"); mcmd("sendkey shift-8"); keys("3"); mcmd("sendkey equal"); time.sleep(0.8); shot("calculator")
            mcmd("sendkey ctrl-alt-h"); time.sleep(0.8); shot("hardware")
            mcmd("sendkey ctrl-alt-s"); time.sleep(0.8); shot("settings")
            mcmd("sendkey ctrl-alt-f"); time.sleep(0.8); shot("files")
            mcmd("sendkey ctrl-alt-t"); time.sleep(0.5); keys("file list\n"); time.sleep(1.0)
        L = log()
        check("kernel thread preempted and desktop still alive", "[sched] worker alive" in L)
        check("ORBFS format/save/remount/load roundtrip on disk", "[orbfs] saved keep.txt" in L and "[orbfs] mounted disk 0, 1 files" in L and "[orbfs] loaded keep.txt 19 bytes" in L)
        check("DHCP lease obtained", "[net] dhcp lease" in L)
        print("INFO DNS lookup via QEMU slirp:", "resolved" if "[net] resolved example.com" in L else "no answer (sandbox has no upstream DNS?)")
        check("tar archive + OPM package installed from archive", "[opm] installed demo (2 files)" in L)
        check("orb install <name> from the built-in repo + run by name", "[opm] installed primes" in L and L.count("[user] exit code 0")>=2)
        check("Image Viewer loaded a BMP", "[image] demo.bmp 256x256" in L)
        check("ring 3 program ran (ELF load + int 0x80 syscalls)", "[user] exit code 0" in L and "[user] exit code 7" in L)
        check("ring 3 file syscalls (write+read back) and beep syscall", "[user] writefile /home/user_io.txt 42 bytes" in L and "[user] beep 880 Hz" in L)
        check("ring 3 program fetched a page over TCP/HTTP (syscall 10)", "[user] http_get ok 21 bytes status 200" in L)
        check("PNG and JPEG decoded (stb_image)", "[image] t.png 64x48 (decoded" in L and "[image] t.jpg 64x48 (decoded" in L)
        check("ring 3 program built with libc (musl+printf) ran correctly", "[user] writefile /home/libc.txt 24 bytes" in L)
        check("ring 3 GUI program opened a window and exited cleanly (gui syscalls)", a.recovery or ("[user] gui guidemo start" in L and "[user] gui guidemo exit r=0 code=0" in L))
        check("ring 3 crash contained, kernel survived", "[user] crash contained" in L and "KERNEL PANIC" not in L)
        check("AHCI disk identified", "[ahci] disk 0:" in L)
        check("disk sector read OK (data verified)", "[ahci] read lba=1 ok: ORBIX-DISK-TEST" in L)
        check("e1000 initialised, link up", "[net] e1000" in L and "link=up" in L)
        check("ICMP ping reply from gateway", "[net] ping reply from 10.0.2.2" in L)
        check("PCI devices detected", "[pci]" in log() and "cihaz bulundu" in log())
        check("still alive after commands", p.poll() is None and "PANIC" not in log())
    check("no kernel panic", "PANIC" not in log())
finally:
    p.terminate()
    try: p.wait(5)
    except Exception: p.kill()
print("--- serial log ---"); print(log())
sys.exit(0 if results and all(o for _, o in results) else 1)
