#!/usr/bin/env python3
"""Web tarayicisi testi: yerel sunucudan sayfa yukleme, yonlendirme, baglantiya tiklama. Kullanim: web_test.py <iso>"""
import subprocess,socket,time,sys,os,threading,http.server
iso=sys.argv[1]; sock="/tmp/web.sock"; log="build/serial-web.log"; hits=[]
PAGE="""<!doctype html><html><head><title>ORBIX test page</title><style>body{color:red}</style><script>var x="<p>no</p>";</script></head><body>
<h1>Merhaba D\u00fcnya &amp; \u015fi\u011f</h1><p>This is a <b>paragraph</b> long enough to wrap: """+"word "*60+"""</p>
<p><a href="two.html">NEXTPAGE</a></p><ul><li>first item</li><li>second &lt;item&gt;</li></ul></body></html>"""
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self,*a): pass
    def do_GET(self):
        hits.append(self.path)
        if self.path=="/start": self.send_response(302); self.send_header("Location","/dir/index.html"); self.end_headers(); return
        body=(PAGE if self.path=="/dir/index.html" else "<title>Second</title><p>second page reached</p>").encode()
        self.send_response(200); self.send_header("Content-Type","text/html; charset=utf-8"); self.end_headers(); self.wfile.write(body)
s=http.server.ThreadingHTTPServer(("0.0.0.0",18081),H); threading.Thread(target=s.serve_forever,daemon=True).start()
if os.path.exists(sock): os.remove(sock)
p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-boot","d","-device","e1000,netdev=n0","-netdev","user,id=n0","-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait"])
time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
KEYS={" ":"spc","\n":"ret","/":"slash",".":"dot",":":"shift-semicolon"}
def c(x): m.sendall((x+"\n").encode()); time.sleep(0.1)
def keys(t):
    for ch in t: c("sendkey "+KEYS.get(ch,ch))
def shot(n): c("screendump /tmp/%s.ppm"%n); time.sleep(1)
time.sleep(15); c("sendkey ret"); time.sleep(12); c("sendkey ctrl-alt-t"); time.sleep(1)
keys("browse http://10.0.2.2:18081/start\n"); time.sleep(6); shot("web1")
# imleci sol ust koseye kalibre et, sonra NEXTPAGE baglantisina git
from PIL import Image
im=Image.open("/tmp/web1.ppm").convert("RGB"); W,H_=im.size
ox=W//2-450; oy=50
link=None
px=im.load()
for y in range(oy+74,oy+600):
    hit=[x for x in range(ox+12,ox+80) if px[x,y]==px[x+1,y]==px[x+2,y] and px[x,y][2]>180 and px[x,y][0]<150]
    if len(hit)>30: link=(ox+30,y-7); break
if link:
    for i in range(30): c("mouse_move -200 -200")
    tx,ty=link; 
    while tx>0 or ty>0:
        dx=min(tx,10); dy=min(ty,10); c("mouse_move %d %d"%(dx,dy)); tx-=dx; ty-=dy
    time.sleep(1); c("mouse_button 1"); time.sleep(0.3); c("mouse_button 0"); time.sleep(5); shot("web2")
p.terminate(); p.wait(); L=open(log,errors="ignore").read(); ok=True
for n,v in (("page loaded after a redirect, title parsed","[web] loaded http://10.0.2.2:18081/dir/index.html status 200" in L and "title 'ORBIX test page'" in L),
            ("clicking a relative link opens the next page","[web] loaded http://10.0.2.2:18081/dir/two.html" in L)):
    print(("PASS " if v else "FAIL ")+n); ok&=v
sys.exit(0 if ok else 1)
