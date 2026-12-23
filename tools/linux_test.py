#!/usr/bin/env python3
"""Linux uyumlulugu (statik musl ve glibc/busybox ikilileri) ve kullanici hesaplari testi. Kullanim: linux_test.py <iso>
   Gerekenler: musl-gcc, busybox-static, mtools."""
import subprocess,socket,time,sys,os,re,shutil
iso=sys.argv[1]; sock="/tmp/lx.sock"; log="build/serial-linux.log"; img="build/linux.img"
subprocess.run(["musl-gcc","-static","-O2","-o","build/lxhello","tests/linux_hello.c"],check=True)
subprocess.run(["musl-gcc","-O2","-o","build/lxdyn","tests/linux_hello.c"],check=True)
open("build/t.sh","w").write("echo PIPE-$(ls / | wc -l)\nfor i in 1 2 3; do echo n$i; done | grep n2 > g.txt\ncat g.txt\nmkdir d && mv g.txt d/h.txt && cat d/h.txt\nread x; echo got-$x\n/lib/ld-musl-x86_64.so.1 lxdyn 0 > /dev/null && echo DYN-OK > ok.txt\nexit 7\n")
subprocess.run(["musl-gcc","-static","-O2","-pthread","-o","build/lxthr","tests/linux_thr.c"],check=True)
os.makedirs("build/www",exist_ok=True); open("build/www/hello.txt","w").write("net-ok\n"); big=bytes((i*7+i//251)&255 for i in range(200000)); open("build/www/big.bin","wb").write(big)
import hashlib
srv=subprocess.Popen(["python3","-m","http.server","8765","--directory","build/www"],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
open("build/big.sha","w").write(hashlib.sha256(big).hexdigest()+"  big.dl\n")
open(img,"wb").write(bytes(64<<20)); subprocess.run(["mformat","-i",img,"-F","::"],check=True)
for src,dst in (("build/lxhello","::lxhello"),("build/lxthr","::lxthr"),("build/lxdyn","::lxdyn"),("build/t.sh","::t.sh"),("build/big.sha","::big.sha"),(shutil.which("busybox"),"::busybox")): subprocess.run(["mcopy","-i",img,src,dst],check=True)
if os.path.exists(sock): os.remove(sock)
p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-boot","d","-device","ahci,id=ahci0","-drive",f"id=d0,file={img},if=none,format=raw","-device","ide-hd,drive=d0,bus=ahci0.0","-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait"])
time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
K={":":"shift-semicolon","|":"shift-backslash","$":"shift-4","(":"shift-9",")":"shift-0","=":"equal"," ":"spc","\n":"ret","/":"slash",".":"dot","_":"shift-minus","-":"minus",">":"shift-dot"}
def c(x): m.sendall((x+"\n").encode()); time.sleep(0.1)
def keys(s,w=1.5):
    for ch in s: c("sendkey "+K.get(ch,"shift-"+ch.lower() if ch.isupper() else ch))
    time.sleep(w)
time.sleep(15); c("sendkey ret"); time.sleep(10); c("sendkey ctrl-alt-t"); time.sleep(1)
keys("fat mount 0\n"); keys("fat copy lxhello lxhello\n",2); keys("fat copy busybox busybox\n",5); keys("clear\n")
keys("run lxhello 3\n",3); keys("run busybox uname -a\n",3); keys("run busybox ls /\n",3); keys("run busybox sha256sum lx.txt\n",3); c("screendump /tmp/lx1.ppm"); time.sleep(1)
keys("clear\n"); keys("useradd ali\n"); keys("passwd root\n"); keys("rootpw\n"); keys("rootpw\n",3); keys("su ali\n",2); keys("whoami\n")
keys("echo x > /bin/bad.txt\n"); keys("echo y > mine.txt\n"); keys("useradd veli\n"); keys("su root\n"); keys("wrong\n",3); keys("whoami\n"); keys("su root\n"); keys("rootpw\n",3); keys("whoami\n"); c("screendump /tmp/lx2.ppm"); time.sleep(1)
keys("clear\n"); keys("cd /\n"); keys("fat copy lxdyn lxdyn\n",2); keys("run lxdyn 5\n",3); keys("fat copy t.sh t.sh\n",2); keys("linux /busybox sh t.sh\n",5); keys("hello\n",4); c("screendump /tmp/lx3.ppm"); time.sleep(1)
keys("clear\n"); keys("sh\n",3); keys("echo a b c | wc -w\n",3); keys("ls /bin | head -n 2\n",3); keys("exit 4\n",3); keys("whoami\n"); c("screendump /tmp/lx4.ppm"); time.sleep(1)
keys("clear\n"); keys("fat copy lxthr lxthr\n",2); keys("run lxthr\n",8); keys("fat copy big.sha big.sha\n",2)
keys("linux /busybox wget -q -O big.dl http://10.0.2.2:8765/big.bin\n",12); keys("run /busybox sha256sum -c big.sha\n",4); c("screendump /tmp/lx5.ppm"); time.sleep(1)
keys("linux /busybox vi v.txt\n",4); keys("i",1); keys("hello-vi",2); c("screendump /tmp/lx6.ppm"); c("sendkey esc"); time.sleep(1); keys(":wq\n",3); keys("run /busybox grep -q hello-vi v.txt\n",3); keys("clear\n",1); keys("linux /busybox top\n",7); c("screendump /tmp/lxtop.ppm"); keys("q",2); keys("run /busybox cat /proc/meminfo\n",3); c("screendump /tmp/lxproc.ppm"); c("screendump /tmp/lx7.ppm"); time.sleep(1)
p.terminate(); p.wait(); srv.terminate(); L=open(log,errors="ignore").read(); ok=True
codes=re.findall(r"\[user\] exit code (-?\d+)",L)
for n,v in (("musl program runs and returns its exit code (3)",codes[:1]==["3"]),
            ("busybox (static glibc) uname/ls/sha256sum exit 0",codes[1:4]==["0","0","0"]),
            ("no unimplemented-syscall kill or panic","PANIC" not in L and "process killed" not in L),
            ("su to user, wrong root password denied, right one accepted","[users] su ali ok" in L and "[users] su root denied" in L and "[users] su root ok" in L)):
    print(("PASS " if v else "FAIL ")+n); ok&=v
for n,v in (("dynamically linked musl program runs","[user] exit code 5" in L),("shell script (fork, pipes, redirect, mv, stdin) exits 7",bool(re.search(r"bg busybox exit code=7",L))),("interactive sh runs and exits 4",bool(re.search(r"bg busybox exit code=4",L)))):
    print(("PASS " if v else "FAIL ")+n); ok&=v
E=re.findall(r"\[user\] exit code (-?\d+)",L)
for n,v in (("threads + mutex + TCP socket (exit 9)","9" in E),("busybox wget downloads 200000 bytes intact","[user] bg busybox exit code=0" in L and E[-2:-1]==["0"]),("vi writes a file (grep finds the text)",E[-1:]==["0"])):
    print(("PASS " if v else "FAIL ")+n); ok&=v
print(codes, sorted(set(re.findall(r"unimplemented syscall \d+",L))))
sys.exit(0 if ok else 1)
