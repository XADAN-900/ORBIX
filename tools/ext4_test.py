#!/usr/bin/env python3
"""ext2/ext4 okuma testi (mke2fs -d ile imaj; ext4 MBR bolumunde, ext2 bolumsuz). Kullanim: ext4_test.py <iso>"""
import subprocess,socket,time,sys,os,tempfile,struct,shutil
iso=sys.argv[1]; src=tempfile.mkdtemp(); os.makedirs(src+"/docs/deep")
open(src+"/big_file.bin","wb").write(os.urandom(300000)); open(src+"/docs/deep/note.txt","w").write("ext note\n")
def mkimg(path,kind,mbr):
    fs="build/ext.part"; 
    if os.path.exists(fs): os.remove(fs)
    subprocess.run(["mke2fs","-q","-t",kind,"-d",src,fs,"32M"],check=True,capture_output=True); d=open(fs,"rb").read()
    if not mbr: open(path,"wb").write(d); return
    h=bytearray(1<<20); h[446:462]=struct.pack("<B3sB3sII",0,b"\0\0\0",0x83,b"\0\0\0",2048,len(d)//512); h[510]=0x55; h[511]=0xAA; open(path,"wb").write(bytes(h)+d)
KEYS={" ":"spc","\n":"ret","/":"slash",".":"dot","_":"shift-minus"}
ok=True
for kind,mbr in (("ext4",True),("ext2",False)):
    img="build/ext-%s.img"%kind; mkimg(img,kind,mbr); sock="/tmp/ext.sock"; log="build/serial-%s.log"%kind
    if os.path.exists(sock): os.remove(sock)
    p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-boot","d","-device","ahci,id=ahci0","-drive","id=d0,file=%s,if=none,format=raw"%img,"-device","ide-hd,drive=d0,bus=ahci0.0","-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait"])
    time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
    def c(x): m.sendall((x+"\n").encode()); time.sleep(0.1)
    def keys(t):
        for ch in t: c("sendkey "+KEYS.get(ch,ch))
    time.sleep(15); c("sendkey ret"); time.sleep(12); c("sendkey ctrl-alt-t"); time.sleep(1)
    keys("ext4 mount 0\n"); time.sleep(2); keys("ext4 ls\n"); time.sleep(1); keys("ext4 copy /big_file.bin big.bin\n"); time.sleep(3); keys("ext4 copy /docs/deep/note.txt n.txt\n"); time.sleep(2); p.terminate(); p.wait()
    L=open(log,errors="ignore").read()
    for n,v in (("mounted"+(" from MBR partition" if mbr else " (whole disk)"),"[ext4] mounted disk 0" in L),("300000-byte file read","(300000 bytes)" in L),("file in nested directory read","-> n.txt (9 bytes)" in L)):
        print(("PASS " if v else "FAIL ")+kind+": "+n); ok&=v
shutil.rmtree(src); sys.exit(0 if ok else 1)
