#include "orbix.h"
#include <bearssl.h>
/* TLS 1.0-1.2 istemcisi: BearSSL (MIT, Thomas Pornin) uzerinden, kendi TCP'imizin ustunde. Sertifika dogrulamasi ACIK:
   Mozilla kok sertifikalari (kernel/tabundle.c) + 'tls addca' ile eklenen kokler. Dogrulama icin RTC saati dogru olmali.
   TLS 1.3 YOK (BearSSL desteklemez). Rastgelelik: RDRAND varsa o + TSC/saat; yoksa yalniz TSC/saat (zayif!). */
extern const br_x509_trust_anchor orbix_tas[]; extern const unsigned orbix_tas_num;
static br_ssl_client_context sc; static br_x509_minimal_context xc; static br_sslio_context ioc; static uint8_t iobuf[BR_SSL_BUFSIZE_BIDI];
static br_x509_trust_anchor *tas; static unsigned ntas; static br_x509_trust_anchor user_ta[8]; static unsigned nuser; static bool up;
static int dfc(int y,int m,int d){ y-=m<=2; int era=(y>=0?y:y-399)/400; unsigned yoe=(unsigned)(y-era*400); unsigned doy=(153*(m+(m>2?-3:9))+2)/5+d-1; unsigned doe=yoe*365+yoe/4-yoe/100+doy; return era*146097+(int)doe-719468; }
static void entropy(uint8_t *o,int n){ uint32_t a,b,c,d; __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"0"(1),"2"(0)); bool rr=(c>>30)&1; uint64_t h=0xcbf29ce484222325ull^rdtsc();
    for(int i=0;i<n;i++){ uint64_t v=rdtsc()^(timer_ticks()<<7); if(rr){ uint64_t r; unsigned char ok; __asm__ volatile("rdrand %0; setc %1":"=r"(r),"=qm"(ok)); if(ok) v^=r; } h=(h^v)*0x100000001b3ull; h^=h>>29; o[i]=(uint8_t)(h>>(8*(i&3))); for(volatile int w=0;w<50;w++); } }
static int lowr(void *c,unsigned char *b,size_t n){ (void)c; int k=tcp_recv(b,(int)n,timer_hz()*10); return k>0?k:-1; }
static int loww(void *c,const unsigned char *b,size_t n){ (void)c; return tcp_send(b,(int)n)?-1:(int)n; }
const char *tls_errstr(int e){ switch(e){ case BR_ERR_X509_NOT_TRUSTED: return "certificate not trusted (unknown CA)"; case BR_ERR_X509_EXPIRED: return "certificate expired or not yet valid (check the clock)"; case BR_ERR_X509_BAD_SERVER_NAME: return "certificate does not match the host name"; case BR_ERR_X509_INVALID_VALUE: case BR_ERR_X509_BAD_TIME: return "bad certificate"; case BR_ERR_IO: return "connection error"; case BR_ERR_BAD_VERSION: return "unsupported TLS version"; default: return "TLS error"; } }
int tls_connect(uint32_t ip,const char *host,uint16_t port,char *err,int ecap){
    int r=tcp_connect(ip,port); if(r){ ksnprintf(err,ecap,"cannot connect (error %d)",r); return -3; }
    if(tas) kfree(tas); ntas=orbix_tas_num+nuser; tas=kmalloc(ntas*sizeof *tas); if(!tas){ tcp_close(); ksnprintf(err,ecap,"out of memory"); return -4; }
    memcpy(tas,orbix_tas,orbix_tas_num*sizeof *tas); memcpy(tas+orbix_tas_num,user_ta,nuser*sizeof *tas);
    br_ssl_client_init_full(&sc,&xc,tas,ntas); int y,mo,d,h,mi,s; rtc_get(&y,&mo,&d,&h,&mi,&s); br_x509_minimal_set_time(&xc,(uint32_t)(dfc(y,mo,d)+719528),(uint32_t)(h*3600+mi*60+s));
    uint8_t seed[32]; entropy(seed,32); br_ssl_engine_inject_entropy(&sc.eng,seed,32); br_ssl_engine_set_buffer(&sc.eng,iobuf,sizeof iobuf,1);
    if(!br_ssl_client_reset(&sc,host,0)){ tcp_close(); ksnprintf(err,ecap,"TLS init failed (%d)",br_ssl_engine_last_error(&sc.eng)); return -5; }
    br_sslio_init(&ioc,&sc.eng,lowr,0,loww,0); up=true;
    if(br_sslio_flush(&ioc)<0){ int e=br_ssl_engine_last_error(&sc.eng); tcp_close(); up=false; ksnprintf(err,ecap,"TLS handshake failed: %s (%d)",tls_errstr(e),e); return -6; } return 0; }
int tls_send(const void *d,int n){ if(!up) return -1; if(br_sslio_write_all(&ioc,d,n)<0) return -1; return br_sslio_flush(&ioc)<0?-1:0; }
int tls_recv(void *b,int n){ if(!up) return -1; int k=br_sslio_read(&ioc,b,n); if(k<0){ return br_ssl_engine_current_state(&sc.eng)==BR_SSL_CLOSED&&br_ssl_engine_last_error(&sc.eng)==BR_ERR_OK?0:(br_ssl_engine_last_error(&sc.eng)==BR_ERR_IO?0:-1); } return k; }
void tls_close(void){ if(up){ br_sslio_close(&ioc); up=false; } tcp_close(); }
/* tls addca: PEM dosyasindan ek kok sertifika. 0 tamam */
typedef struct { uint8_t *p; size_t n,cap; } dbuf_t;
static void dput(void *c,const void *s,size_t n){ dbuf_t *b=c; if(b->n+n>b->cap) return; memcpy(b->p+b->n,s,n); b->n+=n; }
int tls_addca(const uint8_t *pem,size_t len){
    if(nuser>=8) return -1; br_pem_decoder_context pc; br_pem_decoder_init(&pc); dbuf_t der={kmalloc(8192),0,8192}; if(!der.p) return -2; bool in=false,done=false; size_t i=0;
    while(i<len&&!done){ i+=br_pem_decoder_push(&pc,pem+i,len-i); switch(br_pem_decoder_event(&pc)){ case BR_PEM_BEGIN_OBJ: in=!strcmp(br_pem_decoder_name(&pc),"CERTIFICATE"); if(in){ der.n=0; br_pem_decoder_setdest(&pc,dput,&der); } else br_pem_decoder_setdest(&pc,0,0); break; case BR_PEM_END_OBJ: if(in) done=true; break; case BR_PEM_ERROR: kfree(der.p); return -3; } }
    if(!done){ kfree(der.p); return -3; }
    dbuf_t dn={kmalloc(512),0,512}; br_x509_decoder_context dc; br_x509_decoder_init(&dc,dput,&dn,0,0); br_x509_decoder_push(&dc,der.p,der.n); const br_x509_pkey *pk=br_x509_decoder_get_pkey(&dc);
    if(!pk||br_x509_decoder_last_error(&dc)||!dn.p){ kfree(der.p); if(dn.p) kfree(dn.p); return -4; }
    br_x509_trust_anchor *t=&user_ta[nuser]; memset(t,0,sizeof *t); t->dn.data=dn.p; t->dn.len=dn.n; t->flags=BR_X509_TA_CA; t->pkey.key_type=pk->key_type;
    if(pk->key_type==BR_KEYTYPE_RSA){ t->pkey.key.rsa.n=kmalloc(pk->key.rsa.nlen); memcpy(t->pkey.key.rsa.n,pk->key.rsa.n,pk->key.rsa.nlen); t->pkey.key.rsa.nlen=pk->key.rsa.nlen; t->pkey.key.rsa.e=kmalloc(pk->key.rsa.elen); memcpy(t->pkey.key.rsa.e,pk->key.rsa.e,pk->key.rsa.elen); t->pkey.key.rsa.elen=pk->key.rsa.elen; }
    else if(pk->key_type==BR_KEYTYPE_EC){ t->pkey.key.ec.curve=pk->key.ec.curve; t->pkey.key.ec.q=kmalloc(pk->key.ec.qlen); memcpy(t->pkey.key.ec.q,pk->key.ec.q,pk->key.ec.qlen); t->pkey.key.ec.qlen=pk->key.ec.qlen; } else { kfree(der.p); return -5; }
    kfree(der.p); nuser++; return 0; }
int tls_nanchors(void){ return (int)(orbix_tas_num+nuser); }
