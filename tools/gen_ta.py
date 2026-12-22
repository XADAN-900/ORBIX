#!/usr/bin/env python3
"""Mozilla kok sertifikalari (certifi cacert.pem) -> BearSSL trust anchor dizisi (kernel/tabundle.c). Kullanim: gen_ta.py <cacert.pem> <cikti.c>"""
import sys,re,base64
from cryptography import x509
from cryptography.hazmat.primitives.asymmetric import rsa,ec
from cryptography.hazmat.primitives import serialization
pem=open(sys.argv[1]).read(); certs=re.findall(r"-----BEGIN CERTIFICATE-----(.*?)-----END CERTIFICATE-----",pem,re.S)
out=['/* otomatik uretildi: tools/gen_ta.py (Mozilla CA bundle, certifi) */','#include <bearssl.h>']; ents=[]; n=0
def arr(name,b): out.append("static const unsigned char %s[] = {%s};"%(name,",".join(str(x) for x in b)))
for c in certs:
    der=base64.b64decode(c); cert=x509.load_der_x509_certificate(der); k=cert.public_key(); dn=cert.subject.public_bytes()
    arr("DN%d"%n,dn)
    if isinstance(k,rsa.RSAPublicKey):
        nn=k.public_numbers(); nb=nn.n.to_bytes((nn.n.bit_length()+7)//8,"big"); eb=nn.e.to_bytes((nn.e.bit_length()+7)//8,"big"); arr("N%d"%n,nb); arr("E%d"%n,eb)
        ents.append("{{(unsigned char*)DN%d,sizeof DN%d},BR_X509_TA_CA,{BR_KEYTYPE_RSA,{.rsa={(unsigned char*)N%d,sizeof N%d,(unsigned char*)E%d,sizeof E%d}}}}"%(n,n,n,n,n,n))
    elif isinstance(k,ec.EllipticCurvePublicKey):
        cv={"secp256r1":23,"secp384r1":24,"secp521r1":25}.get(k.curve.name)
        if not cv: continue
        q=k.public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint); arr("Q%d"%n,q)
        ents.append("{{(unsigned char*)DN%d,sizeof DN%d},BR_X509_TA_CA,{BR_KEYTYPE_EC,{.ec={%d,(unsigned char*)Q%d,sizeof Q%d}}}}"%(n,n,cv,n,n))
    else: continue
    n+=1
out.append("const br_x509_trust_anchor orbix_tas[] = {\n"+",\n".join(ents)+"\n};"); out.append("const unsigned orbix_tas_num = %d;"%len(ents))
open(sys.argv[2],"w").write("\n".join(out)+"\n"); print(len(ents),"anchors")
