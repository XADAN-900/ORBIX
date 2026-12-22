#!/usr/bin/env python3
"""HTTPS testi: gecici CA + sunucu sertifikasi (CN=10.0.2.2) uretir; QEMU konugu once CA'yi bilmeden (reddetmeli), sonra 'tls addca' ile (basarili) baglanir. Kullanim: tls_test.py <iso>"""
import subprocess,socket,time,sys,os,ssl,threading,http.server,functools,tempfile
root=os.getcwd(); iso=os.path.abspath(sys.argv[1]); d=tempfile.mkdtemp(); os.chdir(d); sh=lambda *a: subprocess.run(a,check=True,capture_output=True)
sh("openssl","req","-x509","-newkey","rsa:2048","-nodes","-keyout","ca.key","-out","ca.pem","-days","3650","-subj","/CN=ORBIX Test CA")
sh("openssl","req","-newkey","rsa:2048","-nodes","-keyout","srv.key","-out","srv.csr","-subj","/CN=10.0.2.2"); open("ext.cnf","w").write("basicConstraints=CA:FALSE\n")
sh("openssl","x509","-req","-in","srv.csr","-CA","ca.pem","-CAkey","ca.key","-CAcreateserial","-out","srv.pem","-days","365","-extfile","ext.cnf")
open("hello.txt","w").write("secure hello from host\n"); hits=[]
class H(http.server.SimpleHTTPRequestHandler):
    def log_message(self,f,*a): hits.append(self.path)
    def log_error(self,*a): pass
def serve(port,tls):
    s=http.server.ThreadingHTTPServer(("0.0.0.0",port),functools.partial(H,directory=d))
    if tls:
        c=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.maximum_version=ssl.TLSVersion.TLSv1_2; c.load_cert_chain("srv.pem","srv.key"); s.socket=c.wrap_socket(s.socket,server_side=True)
    threading.Thread(target=s.serve_forever,daemon=True).start()
serve(18080,False); serve(18443,True)
os.chdir(root); sock="/tmp/tls.sock"; log="build/serial-tls.log"
if os.path.exists(sock): os.remove(sock)
p=subprocess.Popen(["qemu-system-x86_64","-m","512M","-cdrom",iso,"-boot","d","-device","e1000,netdev=n0","-netdev","user,id=n0","-display","none","-serial","file:"+log,"-monitor","unix:"+sock+",server,nowait"])
time.sleep(1); m=socket.socket(socket.AF_UNIX); m.connect(sock)
KEYS={" ":"spc","\n":"ret","/":"slash",".":"dot","-":"minus",":":"shift-semicolon","_":"shift-minus"}
def c(x): m.sendall((x+"\n").encode()); time.sleep(0.1)
def keys(s):
    for ch in s: c("sendkey "+KEYS.get(ch,ch))
time.sleep(15); c("sendkey ret"); time.sleep(12); c("sendkey ctrl-alt-t"); time.sleep(1)
keys("http get https://10.0.2.2:18443/hello.txt\n"); time.sleep(15); n1=len([x for x in hits if x=="/hello.txt"]); c("screendump /tmp/tls1.ppm")
keys("download http://10.0.2.2:18080/ca.pem ca.pem\n"); time.sleep(4); keys("tls addca ca.pem\n"); time.sleep(1.5)
keys("http get https://10.0.2.2:18443/hello.txt\n"); time.sleep(20); n2=len([x for x in hits if x=="/hello.txt"]); c("screendump /tmp/tls2.ppm"); keys("browse https://10.0.2.2:18443/hello.txt\n"); time.sleep(20); n3=len([x for x in hits if x=="/hello.txt"]); p.terminate(); p.wait()
ok=True
for n,v in (("untrusted server certificate is rejected (no request sent)",n1==0),("after 'tls addca' HTTPS request succeeds over TLS",n2==1),("web browser loads an https page (background thread)",n3==2 and "[web] loaded https://" in open(log,errors="ignore").read())): print(("PASS " if v else "FAIL ")+n); ok&=v
sys.exit(0 if ok else 1)
