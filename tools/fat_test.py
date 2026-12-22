#!/usr/bin/env python3
"""FAT12/16/32 salt-okunur surucu testi (mtools ile bicimlendirilmis disk imajlari). Kullanim: fat_test.py <iso>"""
import subprocess, socket, time, sys, os
iso=sys.argv[1]
KEYS={" ":"spc","\n":"ret","/":"slash",".":"dot","_":"shift-minus","-":"minus"}
def mkimg(path,mb,fat32):
    open(path,"wb").write(bytes(mb*1024*1024)); sec=mb*2048
    cyl=sec//(16*32)
    r=subprocess.run(["mformat","-i",path,"-h","16","-s","32","-t",str(cyl)]+(["-F"] if fat32 else [])+["::"],capture_output=True,text=True)
    if r.returncode: print(r.stderr); raise SystemExit(2)
    open("/tmp/big.bin","wb").write(os.urandom(100000)); open("/tmp/inner.txt","w").write("inner file\n")
    subprocess.run(["mcopy","-i",path,"/tmp/big.bin","::longfilename_test.bin"],check=True); subprocess.run(["mmd","-i",path,"::docs"],check=True); subprocess.run(["mcopy","-i",path,"/tmp/inner.txt","::docs/inner.txt"],check=True)
def run(path,tag):
    sock="/tmp/fat.sock"; log=f"build/serial-fat-{tag}.log"
    if os.path.exists(sock): os.remove(sock)
    p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-boot","d","-device","ahci,id=ahci0","-drive",f"id=d0,file={path},if=none,format=raw","-device","ide-hd,drive=d0,bus=ahci0.0","-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait"])
    time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
    def c(x): m.sendall((x+"\n").encode()); time.sleep(0.12)
    def keys(s):
        for ch in s: c("sendkey "+KEYS.get(ch,ch))
    time.sleep(15); c("sendkey ret"); time.sleep(10); c("sendkey ctrl-alt-t"); time.sleep(1)
    keys("fat mount 0\n"); time.sleep(1.5); keys("fat ls\n"); time.sleep(1); keys("fat copy longfilename_test.bin big.bin\n"); time.sleep(2); keys("fat copy /docs/inner.txt inner.txt\n"); time.sleep(2)
    keys("fat put inner.txt /new_file.txt\n"); time.sleep(2); keys("fat mkdir /dd\n"); time.sleep(1.5); keys("fat put inner.txt /dd/long_name_here.txt\n"); time.sleep(2); keys("fat rm /docs/inner.txt\n"); time.sleep(2)
    p.terminate(); p.wait(); return open(log,errors="ignore").read()
ok=True
for tag,mb,f32 in (("fat16",32,False),("fat32",80,True)):
    img=f"build/fat-{tag}.img"; mkimg(img,mb,f32); L=run(img,tag)
    want="FAT32" if f32 else "FAT16"
    a=f"[fat] mounted disk 0: {want}" in L; b="[fat] copied longfilename_test.bin -> big.bin (100000 bytes)" in L; d="[fat] copied /docs/inner.txt -> inner.txt (11 bytes)" in L
    def mt(p): r=subprocess.run(["mtype","-i",img,p],capture_output=True,text=True); return r.stdout
    w1=mt("::new_file.txt")=="inner file\n"; w2=mt("::dd/long_name_here.txt")=="inner file\n"; w3=subprocess.run(["mtype","-i",img,"::docs/inner.txt"],capture_output=True).returncode!=0
    for n,v in (("write: new file readable by mtools",w1),("write: file with long name in new subdirectory",w2),("rm: file removed",w3)): print(("PASS " if v else "FAIL ")+tag+": "+n); ok&=v
    for n,v in (("mounted as "+want,a),("long file name + multi-cluster file read (100000 bytes)",b),("file inside subdirectory read",d)): print(("PASS " if v else "FAIL ")+tag+": "+n); ok&=v
sys.exit(0 if ok else 1)
