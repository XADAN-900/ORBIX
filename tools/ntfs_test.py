#!/usr/bin/env python3
"""NTFS salt-okunur testi: imaj mkntfs/ntfscp (ntfs-3g) ile hazirlanir. Kullanim: ntfs_test.py <iso>"""
import subprocess,socket,time,sys,os,hashlib,re
iso=sys.argv[1]; sock="/tmp/nt.sock"; log="build/serial-ntfs.log"; img="build/ntfs.img"
open(img,"wb").write(bytes(64<<20)); subprocess.run(["mkntfs","-F","-Q","-q",img],check=True,capture_output=True)
big=os.urandom(300000); open("build/big.bin","wb").write(big); open("build/small.txt","w").write("small resident file\n")
subprocess.run(["ntfscp","-q",img,"build/big.bin","big.bin"],check=True); subprocess.run(["ntfscp","-q",img,"build/small.txt","small.txt"],check=True)
import shutil
open("build/big.sha","w").write(hashlib.sha256(big).hexdigest()+"  big.bin\n"); subprocess.run(["ntfscp","-q",img,"build/big.sha","big.sha"],check=True)
subprocess.run(["ntfscp","-q",img,shutil.which("busybox"),"busybox"],check=True)
for i in range(60): subprocess.run(["ntfscp","-q",img,"build/small.txt",f"many_file_number_{i:02}.txt"],check=True)
if os.path.exists(sock): os.remove(sock)
p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-boot","d","-device","ahci,id=ahci0","-drive",f"id=d0,file={img},if=none,format=raw","-device","ide-hd,drive=d0,bus=ahci0.0","-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait"])
time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
K={" ":"spc","\n":"ret","/":"slash",".":"dot","_":"shift-minus","-":"minus",">":"shift-dot"}
def c(x): m.sendall((x+"\n").encode()); time.sleep(0.1)
def keys(s,w=1.5):
    for ch in s: c("sendkey "+K.get(ch,ch))
    time.sleep(w)
time.sleep(15); c("sendkey ret"); time.sleep(10); c("sendkey ctrl-alt-t"); time.sleep(1)
keys("ntfs mount 0\n"); keys("ntfs ls\n",3); c("screendump /tmp/nt.ppm"); time.sleep(1); keys("ntfs copy big.bin\n",3); keys("ntfs copy small.txt\n",2); keys("ntfs copy many_file_number_47.txt last.txt\n",2)
keys("ntfs copy busybox\n",6); keys("clear\n"); keys("run busybox sha256sum big.bin\n",4)
keys("ntfs copy big.sha\n",2); keys("run busybox sha256sum -c big.sha\n",4)
c("screendump /tmp/nt2.ppm"); time.sleep(1); p.terminate(); p.wait(); L=open(log,errors="ignore").read(); ok=True
for n,v in (("mounted","[ntfs] mounted disk 0" in L),("non-resident file (300000 bytes) read","[ntfs] copied big.bin -> big.bin (300000 bytes)" in L),
            ("resident file read","[ntfs] copied small.txt -> small.txt (20 bytes)" in L),("content is byte-exact (sha256sum -c matches the host hash)",re.findall(r"\[user\] exit code (\d+)",L)[-1:]==["0"]),("file found in a large (indexed) directory","many_file_number_47.txt -> last.txt (20 bytes)" in L)):
    print(("PASS " if v else "FAIL ")+n); ok&=v
sys.exit(0 if ok else 1)
