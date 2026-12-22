#!/usr/bin/env python3
"""Intel HDA testi: QEMU (intel-hda + hda-duplex) sesi WAV'a yazar; 'play 440 600' sonrasi kayitta 440 Hz'lik ton aranir. Kullanim: hda_test.py <iso>"""
import subprocess,socket,time,sys,os,wave,struct,math
iso=sys.argv[1]; sock="/tmp/hda.sock"; log="build/serial-hda.log"; wav="/tmp/hda_out.wav"
for f in (sock,wav):
    if os.path.exists(f): os.remove(f)
p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-boot","d","-audiodev","wav,id=a0,path="+wav,"-device","intel-hda","-device","hda-output,audiodev=a0","-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait"])
time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
KEYS={" ":"spc","\n":"ret"}
def c(x): m.sendall((x+"\n").encode()); time.sleep(0.1)
def keys(s):
    for ch in s: c("sendkey "+KEYS.get(ch,ch))
time.sleep(15); c("sendkey ret"); time.sleep(12); c("sendkey ctrl-alt-t"); time.sleep(1)
keys("play 440 700\n"); time.sleep(4); c("quit"); time.sleep(2); p.terminate(); p.wait()
L=open(log,errors="ignore").read(); ok=True; init="[hda] codec" in L; print(("PASS " if init else "FAIL ")+"HDA codec found, output path to DAC set up"); ok&=init
try:
    w=wave.open(wav); n=w.getnframes(); ch=w.getnchannels(); rate=w.getframerate(); d=struct.unpack("<%dh"%(n*ch),w.readframes(n))[::ch]
except Exception as e: d=[]; rate=44100
nz=[i for i,v in enumerate(d) if abs(v)>1000]; sound=len(nz)>rate//4; print(("PASS " if sound else "FAIL ")+"audio data reached the output (%d loud samples)"%len(nz)); ok&=sound
if sound:
    seg=d[nz[0]+2000:nz[0]+2000+rate//2]; cr=sum(1 for a,b in zip(seg,seg[1:]) if a<0<=b); f=cr*rate/len(seg) if len(seg) else 0; good=abs(f-440)<25; print(("PASS " if good else "FAIL ")+"tone frequency is %.0f Hz (expected 440)"%f); ok&=good
sys.exit(0 if ok else 1)
