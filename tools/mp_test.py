#!/usr/bin/env python3
"""Coklu islem testi: ayni adrese yuklenen iki program es zamanli calisir, bellekleri karismaz; cokme digerlerini etkilemez. Kullanim: mp_test.py <iso>"""
import subprocess,socket,time,sys,os,re
iso=sys.argv[1]; sock="/tmp/mp.sock"; log="build/serial-mp.log"
if os.path.exists(sock): os.remove(sock)
p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-boot","d","-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait"])
time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
KEYS={" ":"spc","\n":"ret"}
def c(x): m.sendall((x+"\n").encode()); time.sleep(0.1)
def keys(s):
    for ch in s: c("sendkey "+KEYS.get(ch,ch))
time.sleep(15); c("sendkey ret"); time.sleep(12); c("sendkey ctrl-alt-t"); time.sleep(1)
keys("testprogs\n"); time.sleep(1.5); keys("bg isotest\n"); keys("bg isotest\n"); keys("bg crash\n"); keys("run hello\n"); time.sleep(8); keys("bg isotest\n"); time.sleep(6); c("screendump /tmp/mp.ppm"); p.terminate(); p.wait()
L=open(log,errors="ignore").read(); ex=re.findall(r"bg isotest exit code=(\d+) pid (\d+)",L); ok=True
starts=[x.start() for x in re.finditer(r"bg isotest start",L)]; first_exit=L.find("bg isotest exit")
for n,v in (("three isotest processes finished with their own memory intact",len(ex)==3 and all(a==b for a,b in ex)),
            ("two processes were alive at the same time",len(starts)>=2 and starts[1]<first_exit),
            ("a crashing process is killed without affecting the others","process killed by exception #14" in L and "PANIC" not in L),
            ("foreground 'run' still works while others run","[user] exit code 0" in L)):
    print(("PASS " if v else "FAIL ")+n); ok&=v
sys.exit(0 if ok else 1)
