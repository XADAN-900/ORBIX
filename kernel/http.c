#include "orbix.h"
/* Minimal HTTP/1.0 istemcisi (http:// ve https:// - TLS: kernel/tls.c). Govde 'out' tamponuna yazilir; donus: govde uzunlugu veya <0. */
static int owner=-1; static char g_loc[240];
/* href'i base'e gore mutlak adrese cevirir (yalniz http/https) */
bool url_join(const char *base,const char *href,char *out,int cap){
    while(*href==' ') href++; if(!*href||*href=='#') return false;
    if(!strncmp(href,"http://",7)||!strncmp(href,"https://",8)){ ksnprintf(out,cap,"%s",href); }
    else { for(const char *c=href;*c&&*c!='/'&&*c!='?';c++) if(*c==':') return false; /* mailto:, javascript: ... */
        const char *h=strstr(base,"://"); if(!h) return false; h+=3; const char *path=h; while(*path&&*path!='/'&&*path!='?') path++; int root=(int)(path-base);
        if(href[0]=='/'&&href[1]=='/'){ ksnprintf(out,cap,"%s%s",!strncmp(base,"https",5)?"https:":"http:",href); }
        else { char b[240]; int n=0; for(int i=0;i<root&&n<239;i++) b[n++]=base[i];
            if(href[0]!='/'){ const char *end=path; while(*end&&*end!='?'&&*end!='#') end++; if(href[0]!='?'){ while(end>path&&end[-1]!='/') end--; } for(const char *c=path;c<end&&n<239;c++) b[n++]=*c; if(n==root) b[n++]='/';
                while(href[0]=='.'){ if(href[1]=='/') href+=2; else if(href[1]=='.'&&(href[2]=='/'||!href[2])){ href+=href[2]?3:2; if(n>root+1){ n--; while(n>root+1&&b[n-1]!='/') n--; } } else break; } }
            b[n]=0; ksnprintf(out,cap,"%s%s",b,href); } }
    for(char *c=out;*c;c++) if(*c=='#'){ *c=0; break; } return true; }
void http_unlock(int tid){ if(owner==tid) owner=-1; }
/* Linux soketleri tek TCP baglantisini http ile paylasir */
bool net_claim(void){ uint64_t fl=irq_save(); bool ok=owner<0; if(ok) owner=1000; irq_restore(fl); return ok; }
void net_release(void){ if(owner==1000) owner=-1; }
static int http_get1(const char *url,uint8_t *out,int cap,int *status,char *err,int ecap){
    *status=0; bool tls=!strncmp(url,"https://",8);
    if(!tls&&strncmp(url,"http://",7)){ ksnprintf(err,ecap,"URL must start with http:// or https://"); return -1; }
    const char *h=url+(tls?8:7); char host[64]; int hl=0; while(h[hl]&&h[hl]!='/'&&h[hl]!=':'&&hl<63){ host[hl]=h[hl]; hl++; } host[hl]=0; const char *q=h+hl; int port=tls?443:80;
    if(*q==':'){ port=0; q++; while(*q>='0'&&*q<='9') port=port*10+(*q++-'0'); } const char *path=*q?q:"/"; if(!hl||port<=0||port>65535){ ksnprintf(err,ecap,"bad URL"); return -1; }
    uint32_t ip; if(!net_parse_ip(host,&ip)){ int r=net_resolve(host,&ip); if(r){ ksnprintf(err,ecap,"cannot resolve %s (error %d)",host,r); return -2; } }
    int r; if(tls){ r=tls_connect(ip,host,(uint16_t)port,err,ecap); if(r) return r; } else { r=tcp_connect(ip,(uint16_t)port); if(r){ ksnprintf(err,ecap,"cannot connect to %s:%d (error %d)",host,port,r); return -3; } }
    char req[300]; int n=ksnprintf(req,sizeof req,"GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: ORBIX\r\nConnection: close\r\n\r\n",path,host);
    if((tls?tls_send(req,n):tcp_send(req,n))){ if(tls) tls_close(); else tcp_close(); ksnprintf(err,ecap,"send failed"); return -4; }
    int len=0, hdr_end=-1; static uint8_t tmp[2048]; static uint8_t hbuf[2048]; int hn=0;
    for(;;){ int k=tls?tls_recv(tmp,sizeof tmp):tcp_recv(tmp,sizeof tmp,timer_hz()*10); if(k<0){ if(tls) tls_close(); else tcp_close(); ksnprintf(err,ecap,"timeout while receiving"); return -5; } if(k==0) break;
        if(hdr_end<0){ for(int i=0;i<k&&hn<(int)sizeof hbuf;i++) hbuf[hn++]=tmp[i];
            for(int i=0;i+3<hn;i++) if(hbuf[i]=='\r'&&hbuf[i+1]=='\n'&&hbuf[i+2]=='\r'&&hbuf[i+3]=='\n'){ hdr_end=i+4; break; }
            if(hdr_end<0){ if(hn>=(int)sizeof hbuf){ if(tls) tls_close(); else tcp_close(); ksnprintf(err,ecap,"response header too large"); return -6; } continue; }
            if(hn>=12&&!memcmp(hbuf,"HTTP/",5)){ *status=(hbuf[9]-'0')*100+(hbuf[10]-'0')*10+(hbuf[11]-'0'); }
            for(int i=0;i+10<hdr_end;i++) if(hbuf[i]=='\n'&&(hbuf[i+1]|32)=='l'&&(hbuf[i+2]|32)=='o'&&(hbuf[i+3]|32)=='c'&&(hbuf[i+4]|32)=='a'&&(hbuf[i+5]|32)=='t'&&(hbuf[i+6]|32)=='i'&&(hbuf[i+7]|32)=='o'&&(hbuf[i+8]|32)=='n'&&hbuf[i+9]==':'){
                int k2=i+10; while(k2<hdr_end&&hbuf[k2]==' ') k2++; int m=0; while(k2<hdr_end&&hbuf[k2]!='\r'&&m<239) g_loc[m++]=hbuf[k2++]; g_loc[m]=0; break; }
            int body=hn-hdr_end; if(body>cap-len){ body=cap-len; } memcpy(out+len,hbuf+hdr_end,body); len+=body; continue; }
        if(k>cap-len){ if(tls) tls_close(); else tcp_close(); ksnprintf(err,ecap,"response larger than buffer (%d bytes)",cap); return -7; } memcpy(out+len,tmp,k); len+=k; }
    if(tls) tls_close(); else tcp_close(); if(hdr_end<0){ ksnprintf(err,ecap,"no HTTP response"); return -8; } return len; }

/* yonlendirmeleri izler (en cok 5); 'final' = son adres. https -> http'ye dusus reddedilir. */
int http_get_follow(const char *url,uint8_t *out,int cap,int *status,char *err,int ecap,char *final,int fcap){
    uint64_t fl=irq_save(); if(owner>=0){ irq_restore(fl); *status=0; ksnprintf(err,ecap,"network busy (another request is running)"); return -9; } owner=sched_self(); irq_restore(fl);
    char cur[240], nx[240]; ksnprintf(cur,sizeof cur,"%s",url); int r;
    for(int hop=0;;hop++){ g_loc[0]=0; r=http_get1(cur,out,cap,status,err,ecap); if(r<0||*status<300||*status>399||!g_loc[0]) break;
        if(hop==5){ ksnprintf(err,ecap,"too many redirects"); r=-10; break; } if(!url_join(cur,g_loc,nx,sizeof nx)) break;
        if(!strncmp(cur,"https://",8)&&!strncmp(nx,"http://",7)){ ksnprintf(err,ecap,"refused redirect from https to http"); r=-11; break; }
        ksnprintf(cur,sizeof cur,"%s",nx); }
    if(final) ksnprintf(final,fcap,"%s",cur); owner=-1; return r; }
int http_get(const char *url,uint8_t *out,int cap,int *status,char *err,int ecap){ return http_get_follow(url,out,cap,status,err,ecap,0,0); }
