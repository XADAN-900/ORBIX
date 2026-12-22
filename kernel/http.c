#include "orbix.h"
/* Minimal HTTP/1.0 istemcisi (http:// ve https:// - TLS: kernel/tls.c). Govde 'out' tamponuna yazilir; donus: govde uzunlugu veya <0. */
int http_get(const char *url,uint8_t *out,int cap,int *status,char *err,int ecap){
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
            int body=hn-hdr_end; if(body>cap-len){ body=cap-len; } memcpy(out+len,hbuf+hdr_end,body); len+=body; continue; }
        if(k>cap-len){ if(tls) tls_close(); else tcp_close(); ksnprintf(err,ecap,"response larger than buffer (%d bytes)",cap); return -7; } memcpy(out+len,tmp,k); len+=k; }
    if(tls) tls_close(); else tcp_close(); if(hdr_end<0){ ksnprintf(err,ecap,"no HTTP response"); return -8; } return len; }
