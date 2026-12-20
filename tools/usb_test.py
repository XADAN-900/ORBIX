#!/usr/bin/env python3
"""USB (xHCI) HID testi: qemu-xhci + usb-kbd + usb-mouse; tuslar USB klavyeden gelmeli. Kullanim: usb_test.py <iso>"""
import subprocess, socket, time, sys, os
iso=sys.argv[1]; sock="/tmp/usbt.sock"; log="build/serial-usb.log"
if os.path.exists(sock): os.remove(sock)
p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait","-device","qemu-xhci","-device","usb-kbd","-device","usb-mouse"])
time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
def c(x): m.sendall((x+"\n").encode()); time.sleep(0.3)
time.sleep(15); c("sendkey ret"); time.sleep(10); c("sendkey ctrl-alt-t"); time.sleep(1)
for k in "hi": c("sendkey "+k)
time.sleep(1); p.terminate(); p.wait(); L=open(log,errors="ignore").read()
ok1="HID boot keyboard ready" in L and "HID boot mouse ready" in L
ok2="[usb] key 68" in L and "[usb] key 69" in L
print(("PASS" if ok1 else "FAIL")+" USB keyboard and mouse enumerated on xHCI")
print(("PASS" if ok2 else "FAIL")+" key presses arrive through the USB keyboard")
sys.exit(0 if ok1 and ok2 else 1)
