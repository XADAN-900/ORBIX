#!/usr/bin/env python3
"""Linux uyumlulugu (statik musl ve glibc/busybox ikilileri) ve kullanici hesaplari testi. Kullanim: linux_test.py <iso>
   Gerekenler: musl-gcc, busybox-static, mtools."""
import subprocess,socket,time,sys,os,re,shutil
iso=sys.argv[1]; sock="/tmp/lx.sock"; log="build/serial-linux.log"; img="build/linux.img"
subprocess.run(["musl-gcc","-static","-O2","-o","build/lxhello","tests/linux_hello.c"],check=True)
open(img,"wb").write(bytes(64<<20)); subprocess.run(["mformat","-i",img,"-F","::"],check=True)
for src,dst in (("build/lxhello","::lxhello"),(shutil.which("busybox"),"::busybox")): subprocess.run(["mcopy","-i",img,src,dst],check=True)
if os.path.exists(sock): os.remove(sock)
p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-boot","d","-device","ahci,id=ahci0","-drive",f"id=d0,file={img},if=none,format=raw","-device","ide-hd,drive=d0,bus=ahci0.0","-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait"])
time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
K={" ":"spc","\n":"ret","/":"slash",".":"dot","_":"shift-minus","-":"minus",">":"shift-dot"}
def c(x): m.sendall((x+"\n").encode()); time.sleep(0.1)
def keys(s,w=1.5):
    for ch in s: c("sendkey "+K.get(ch,ch))
    time.sleep(w)
time.sleep(15); c("sendkey ret"); time.sleep(10); c("sendkey ctrl-alt-t"); time.sleep(1)
keys("fat mount 0\n"); keys("fat copy lxhello lxhello\n",2); keys("fat copy busybox busybox\n",5); keys("clear\n")
keys("run lxhello 3\n",3); keys("run busybox uname -a\n",3); keys("run busybox ls /\n",3); keys("run busybox sha256sum lx.txt\n",3); c("screendump /tmp/lx1.ppm"); time.sleep(1)
keys("clear\n"); keys("useradd ali\n"); keys("passwd root\n"); keys("rootpw\n"); keys("rootpw\n",3); keys("su ali\n",2); keys("whoami\n")
keys("echo x > /bin/bad.txt\n"); keys("echo y > mine.txt\n"); keys("useradd veli\n"); keys("su root\n"); keys("wrong\n",3); keys("whoami\n"); keys("su root\n"); keys("rootpw\n",3); keys("whoami\n"); c("screendump /tmp/lx2.ppm"); time.sleep(1)
p.terminate(); p.wait(); L=open(log,errors="ignore").read(); ok=True
codes=re.findall(r"\[user\] exit code (-?\d+)",L)
for n,v in (("musl program runs and returns its exit code (3)",codes[:1]==["3"]),
            ("busybox (static glibc) uname/ls/sha256sum exit 0",codes[1:4]==["0","0","0"]),
            ("no unimplemented-syscall kill or panic","PANIC" not in L and "process killed" not in L),
            ("su to user, wrong root password denied, right one accepted","[users] su ali ok" in L and "[users] su root denied" in L and "[users] su root ok" in L)):
    print(("PASS " if v else "FAIL ")+n); ok&=v
print(codes, sorted(set(re.findall(r"unimplemented syscall \d+",L))))
sys.exit(0 if ok else 1)
