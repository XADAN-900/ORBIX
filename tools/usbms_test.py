#!/usr/bin/env python3
"""USB bellek (xHCI + usb-storage) + FAT okuma testi. Once fat_test.py ile build/fat-fat32.img uretilmis olmali. Kullanim: usbms_test.py <iso>"""
import subprocess,socket,time,sys,os
iso=sys.argv[1]; img="build/fat-fat32.img"; sock="/tmp/u.sock"; log="build/serial-usbms.log"
KEYS={" ":"spc","\n":"ret","/":"slash",".":"dot","_":"shift-minus"}
if os.path.exists(sock): os.remove(sock)
p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-boot","d","-device","qemu-xhci","-drive","id=u0,file="+img+",if=none,format=raw","-device","usb-storage,drive=u0","-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait"])
time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
def c(x): m.sendall((x+"\n").encode()); time.sleep(0.12)
def keys(s):
    for ch in s: c("sendkey "+KEYS.get(ch,ch))
time.sleep(15); c("sendkey ret"); time.sleep(12); c("sendkey ctrl-alt-t"); time.sleep(1)
keys("fat mount 0\n"); time.sleep(2); keys("fat copy /new_file.txt i.txt\n"); time.sleep(2); p.terminate(); p.wait()
L=open(log,errors="ignore").read(); ok=True
for n,v in (("USB mass storage detected","mass storage ready" in L),("FAT32 mounted from USB stick","[fat] mounted disk 0: FAT32" in L),("file read from USB stick","[fat] copied /new_file.txt -> i.txt (11 bytes)" in L)):
    print(("PASS " if v else "FAIL ")+n); ok&=v
sys.exit(0 if ok else 1)
