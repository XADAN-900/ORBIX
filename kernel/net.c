#include "orbix.h"
/* Intel e1000 (82540EM/82574L) surucusu + ARP, IPv4, ICMP echo, UDP, DHCP istemcisi, DNS (A kaydi), TCP istemcisi (tek baglanti). Polling tabanli. TLS/IPv6 yok. */
#define NRX 32
#define NTX 8
typedef struct { uint64_t addr; uint16_t len, csum; uint8_t status, err; uint16_t special; } __attribute__((packed)) rxd_t;
typedef struct { uint64_t addr; uint16_t len; uint8_t cso, cmd, status, css; uint16_t special; } __attribute__((packed)) txd_t;
static volatile uint8_t *mmio; static bool present, link;
static rxd_t *rx; static txd_t *tx; static uint8_t *rxbuf[NRX], *txbuf; static int rx_cur, tx_cur;
static uint8_t mac[6]; static uint32_t my_ip=0x0A00020F, gw_ip=0x0A000202;       /* 10.0.2.15 / 10.0.2.2 (QEMU varsayilani) */
static uint64_t rxn, txn;
static inline uint32_t R(int r){ return *(volatile uint32_t*)(mmio+r); }
static inline void W(int r,uint32_t v){ *(volatile uint32_t*)(mmio+r)=v; }
static uint64_t phys(void *p){ return (uint64_t)p - g_boot.hhdm; }
static void *aligned(size_t n,size_t al){ uint8_t *p=kzalloc(n+al); return p ? (void*)(((uint64_t)p+al-1)&~(uint64_t)(al-1)) : 0; }
static uint32_t be32(uint32_t v){ return __builtin_bswap32(v); }

/* ---- ARP onbellegi ---- */
static struct { uint32_t ip; uint8_t mac[6]; bool ok; } arp[8]; static int arpn;
static void arp_put(uint32_t ip,const uint8_t *m){ for(int i=0;i<8;i++) if(arp[i].ok&&arp[i].ip==ip){ memcpy(arp[i].mac,m,6); return; }
    arp[arpn&7].ip=ip; memcpy(arp[arpn&7].mac,m,6); arp[arpn&7].ok=true; arpn++; }
static uint8_t *arp_get(uint32_t ip){ for(int i=0;i<8;i++) if(arp[i].ok&&arp[i].ip==ip) return arp[i].mac; return 0; }

static void send_frame_u(const void *d,int len){
    if(!present) return;
    int t=tx_cur; for(int i=0;i<1000000 && tx[t].cmd && !(tx[t].status&1);i++);
    memcpy(txbuf+t*2048,d,len); if(len<60){ memset(txbuf+t*2048+len,0,60-len); len=60; }
    tx[t].addr=phys(txbuf+t*2048); tx[t].len=len; tx[t].cmd=0x0B; tx[t].status=0;   /* EOP|IFCS|RS */
    tx_cur=(t+1)%NTX; W(0x3818,tx_cur); txn++;
}
static void send_frame(const void *d,int len){ uint64_t fl=irq_save(); send_frame_u(d,len); irq_restore(fl); }
static uint16_t csum(const void *d,int n){ uint32_t s=0; const uint8_t *p=d; for(int i=0;i+1<n;i+=2) s+=(p[i]<<8)|p[i+1]; if(n&1) s+=p[n-1]<<8;
    while(s>>16) s=(s&0xFFFF)+(s>>16); return (uint16_t)~s; }

static void send_arp(uint16_t op,const uint8_t *dmac,uint32_t tip,const uint8_t *tmac){
    uint8_t f[60]={0}; memcpy(f,dmac,6); memcpy(f+6,mac,6); f[12]=0x08; f[13]=0x06;
    f[14]=0;f[15]=1; f[16]=8;f[17]=0; f[18]=6; f[19]=4; f[20]=op>>8; f[21]=op&255;
    memcpy(f+22,mac,6); uint32_t sip=be32(my_ip); memcpy(f+28,&sip,4); memcpy(f+32,tmac,6); uint32_t t=be32(tip); memcpy(f+38,&t,4);
    send_frame(f,42);
}
static void send_icmp(uint32_t dip,const uint8_t *dmac,uint8_t type,uint16_t id,uint16_t seq,const uint8_t *pl,int pn){
    uint8_t f[128]={0}; memcpy(f,dmac,6); memcpy(f+6,mac,6); f[12]=0x08; f[13]=0x00;
    uint8_t *ip=f+14; ip[0]=0x45; int tl=20+8+pn; ip[2]=tl>>8; ip[3]=tl&255; ip[8]=64; ip[9]=1;
    uint32_t s=be32(my_ip),d=be32(dip); memcpy(ip+12,&s,4); memcpy(ip+16,&d,4); uint16_t c=csum(ip,20); ip[10]=c>>8; ip[11]=c&255;
    uint8_t *ic=ip+20; ic[0]=type; ic[4]=id>>8; ic[5]=id&255; ic[6]=seq>>8; ic[7]=seq&255; memcpy(ic+8,pl,pn);
    c=csum(ic,8+pn); ic[2]=c>>8; ic[3]=c&255; send_frame(f,14+tl);
}
/* ---- UDP / DHCP / DNS ---- */
static uint32_t dns_ip=0x0A000203, netmask=0xFFFFFF00; static uint8_t udp_buf[600]; static volatile int udp_got; static int udp_len; static uint16_t udp_want; static uint32_t udp_src;
static void send_udp(uint32_t sip,uint32_t dip,const uint8_t *dmac,uint16_t sp,uint16_t dp,const uint8_t *pl,int n){
    static uint8_t f[700]; if(n>600) return; memset(f,0,14+28); memcpy(f,dmac,6); memcpy(f+6,mac,6); f[12]=8; f[13]=0;
    uint8_t *ip=f+14; int tl=28+n; ip[0]=0x45; ip[2]=tl>>8; ip[3]=tl; ip[8]=64; ip[9]=17; uint32_t s=be32(sip),d=be32(dip); memcpy(ip+12,&s,4); memcpy(ip+16,&d,4);
    uint16_t c=csum(ip,20); ip[10]=c>>8; ip[11]=c; uint8_t *u=ip+20; u[0]=sp>>8; u[1]=sp; u[2]=dp>>8; u[3]=dp; u[4]=(8+n)>>8; u[5]=8+n; memcpy(u+8,pl,n); send_frame(f,14+tl); }
static struct { uint32_t ip; uint16_t sp,dp,len; bool used; uint8_t d[600]; } uq[4];   /* soket UDP kuyrugu (yerel port 40100-40199) */
static void handle_udp(const uint8_t *ip,int ihl,int tot,uint32_t src,uint32_t dst){
    if(dst==my_ip&&tot-ihl>=8){ const uint8_t *h=ip+ihl; uint16_t d=(h[2]<<8)|h[3]; int l=((h[4]<<8)|h[5])-8; if(d>=40100&&d<40200){ if(l>=0&&l<=600&&ihl+8+l<=tot) for(int i=0;i<4;i++) if(!uq[i].used){ uq[i].used=true; uq[i].ip=src; uq[i].sp=(h[0]<<8)|h[1]; uq[i].dp=d; uq[i].len=l; memcpy(uq[i].d,h+8,l); break; } return; } }
    if(!(dst==my_ip||dst==0xFFFFFFFFu||my_ip==0)) return; const uint8_t *u=ip+ihl; if(tot-ihl<8) return; uint16_t dp=(u[2]<<8)|u[3]; int len=((u[4]<<8)|u[5])-8;
    if(dp!=udp_want||len<0||len>600||ihl+8+len>tot) return; memcpy(udp_buf,u+8,len); udp_len=len; udp_src=src; udp_got=1; }
static bool wait_udp(int ticks){ uint64_t t0=timer_ticks(); while(timer_ticks()-t0<(uint64_t)ticks && !udp_got){ net_poll(); hlt(); } return udp_got; }
static uint8_t *get_mac(uint32_t ip){ uint32_t hop=((ip^my_ip)&netmask)==0?ip:gw_ip; uint8_t bc[6]={255,255,255,255,255,255},z[6]={0}; uint8_t *m=arp_get(hop);
    for(int tr=0;tr<3&&!m;tr++){ send_arp(1,bc,hop,z); uint64_t t0=timer_ticks(); while(timer_ticks()-t0<50&&!m){ net_poll(); m=arp_get(hop); hlt(); } } return m; }
static int dhcp_msg(uint8_t type,uint32_t xid,uint32_t req_ip,uint32_t srv,uint8_t *o){
    memset(o,0,300); o[0]=1; o[1]=1; o[2]=6; o[4]=xid>>24; o[5]=xid>>16; o[6]=xid>>8; o[7]=xid; o[10]=0x80; memcpy(o+28,mac,6);
    o[236]=99;o[237]=130;o[238]=83;o[239]=99; int k=240; o[k++]=53;o[k++]=1;o[k++]=type; if(req_ip){ o[k++]=50;o[k++]=4; uint32_t v=be32(req_ip); memcpy(o+k,&v,4); k+=4; o[k++]=54;o[k++]=4; v=be32(srv); memcpy(o+k,&v,4); k+=4; }
    o[k++]=55;o[k++]=3;o[k++]=1;o[k++]=3;o[k++]=6; o[k++]=255; return k<300?300:k; }
static bool dhcp_parse(uint32_t xid,uint8_t want,uint32_t *yi,uint32_t *mask,uint32_t *rt,uint32_t *dns,uint32_t *sv){
    if(udp_len<241||udp_buf[0]!=2) return false; if((((uint32_t)udp_buf[4]<<24)|(udp_buf[5]<<16)|(udp_buf[6]<<8)|udp_buf[7])!=xid) return false;
    uint32_t v; memcpy(&v,udp_buf+16,4); *yi=be32(v); uint8_t mt=0; *mask=0xFFFFFF00; *rt=0; *dns=0; *sv=0;
    for(int i=240;i+1<udp_len;){ uint8_t c=udp_buf[i],l=udp_buf[i+1]; if(c==255) break; if(c==0){ i++; continue; } if(i+2+l>udp_len) break; const uint8_t *p=udp_buf+i+2;
        if(c==53) mt=p[0]; else if(c==1&&l>=4){ memcpy(&v,p,4); *mask=be32(v); } else if(c==3&&l>=4){ memcpy(&v,p,4); *rt=be32(v); } else if(c==6&&l>=4){ memcpy(&v,p,4); *dns=be32(v); } else if(c==54&&l>=4){ memcpy(&v,p,4); *sv=be32(v); }
        i+=2+l; } return mt==want; }
int net_dhcp(void){
    if(!present) return -3; uint8_t bc[6]={255,255,255,255,255,255}; static uint8_t m[300]; uint32_t xid=0x0B1CE000u^(uint32_t)timer_ticks(); uint32_t yi,mk,rt,dn,sv; uint32_t old=my_ip; my_ip=0; udp_want=68;
    for(int tr=0;tr<3;tr++){ udp_got=0; int n=dhcp_msg(1,xid,0,0,m); send_udp(0,0xFFFFFFFFu,bc,68,67,m,n);
        if(!wait_udp(100)||!dhcp_parse(xid,2,&yi,&mk,&rt,&dn,&sv)){ continue; }
        udp_got=0; n=dhcp_msg(3,xid,yi,sv,m); send_udp(0,0xFFFFFFFFu,bc,68,67,m,n);
        if(!wait_udp(100)||!dhcp_parse(xid,5,&yi,&mk,&rt,&dn,&sv)) continue;
        my_ip=yi; netmask=mk; if(rt) gw_ip=rt; if(dn) dns_ip=dn; memset(arp,0,sizeof arp);
        kprintf("[net] dhcp lease %u.%u.%u.%u gw %u.%u.%u.%u dns %u.%u.%u.%u\n",yi>>24,yi>>16&255,yi>>8&255,yi&255,gw_ip>>24,gw_ip>>16&255,gw_ip>>8&255,gw_ip&255,dns_ip>>24,dns_ip>>16&255,dns_ip>>8&255,dns_ip&255); udp_want=0; return 0; }
    my_ip=old; udp_want=0; return -2; }
uint32_t net_getdns(void){ return dns_ip; }
int net_udp_send(uint32_t ip,uint16_t sport,uint16_t dport,const void *d,int n){ if(!present) return -3; if(n>600) return -4; uint8_t *m=get_mac(ip); if(!m) return -1; uint8_t mm[6]; memcpy(mm,m,6); send_udp(my_ip,ip,mm,sport,dport,d,n); return n; }
int net_udp_recv(uint16_t port,void *buf,int max,uint32_t *ip,uint16_t *sp){ net_poll(); for(int i=0;i<4;i++) if(uq[i].used&&uq[i].dp==port){ if(!buf) return 1; int n=uq[i].len<max?uq[i].len:max; memcpy(buf,uq[i].d,n); if(ip) *ip=uq[i].ip; if(sp) *sp=uq[i].sp; uq[i].used=false; return n; } return -1; }
void net_udp_drop(uint16_t port){ for(int i=0;i<4;i++) if(uq[i].dp==port) uq[i].used=false; }
int net_resolve(const char *name,uint32_t *out){
    if(!present) return -3; uint8_t *mc=get_mac(dns_ip); if(!mc) return -1; uint8_t mm[6]; memcpy(mm,mc,6);
    uint8_t q[300]; memset(q,0,12); q[0]=0x4F; q[1]=0x52; q[2]=1; q[5]=1; int k=12; const char *p=name;
    while(*p){ const char *e=p; while(*e&&*e!='.') e++; int l=e-p; if(l<1||l>63||k+l+6>290) return -4; q[k++]=l; memcpy(q+k,p,l); k+=l; p=*e?e+1:e; }
    q[k++]=0; q[k++]=0; q[k++]=1; q[k++]=0; q[k++]=1; udp_want=40053; udp_got=0; send_udp(my_ip,dns_ip,mm,40053,53,q,k);
    if(!wait_udp(300)){ udp_want=0; return -2; } udp_want=0; const uint8_t *r=udp_buf; if(udp_len<12||r[0]!=0x4F||r[1]!=0x52||(r[3]&15)) return -5;
    int an=(r[6]<<8)|r[7], i;
    i=12; while(i<udp_len&&r[i]) i+=r[i]+1; i+=5;
    for(int a=0;a<an&&i+10<=udp_len;a++){ if((r[i]&0xC0)==0xC0) i+=2; else { while(i<udp_len&&r[i]) i+=r[i]+1; i++; }
        uint16_t t=(r[i]<<8)|r[i+1], rl=(r[i+8]<<8)|r[i+9]; i+=10; if(t==1&&rl==4&&i+4<=udp_len){ *out=((uint32_t)r[i]<<24)|(r[i+1]<<16)|(r[i+2]<<8)|r[i+3]; return 0; } i+=rl; }
    return -6; }
/* ---- TCP (istemci, tek baglanti, dur-bekle; TLS yok) ---- */
#define TCPBUF 131072
enum { TS_CLOSED, TS_SYN, TS_EST, TS_FIN, TS_RST };
static volatile int ts; static uint32_t t_dip, snd_una, snd_nxt, rcv_nxt, t_head, t_tail; static uint16_t t_sp, t_dp; static uint8_t *tbuf, t_mac[6];
static void tcp_seg(uint8_t flags,uint32_t seq,const uint8_t *data,int n){
    static uint8_t f[1600]; int opt=(flags&2)?4:0; int tl=20+opt+n; if(tl>1500) return;
    memset(f,0,14+20+tl); memcpy(f,t_mac,6); memcpy(f+6,mac,6); f[12]=8; f[13]=0;
    uint8_t *ip=f+14; ip[0]=0x45; ip[2]=(20+tl)>>8; ip[3]=20+tl; ip[8]=64; ip[9]=6; uint32_t s=be32(my_ip),d=be32(t_dip); memcpy(ip+12,&s,4); memcpy(ip+16,&d,4); uint16_t c=csum(ip,20); ip[10]=c>>8; ip[11]=c;
    uint8_t *t=ip+20; t[0]=t_sp>>8; t[1]=t_sp; t[2]=t_dp>>8; t[3]=t_dp; uint32_t sq=be32(seq), ak=be32(rcv_nxt); memcpy(t+4,&sq,4); memcpy(t+8,&ak,4);
    t[12]=((5+opt/4)<<4); t[13]=flags; uint32_t fr=TCPBUF-(t_head-t_tail); if(fr>65535) fr=65535; t[14]=fr>>8; t[15]=fr;
    if(opt){ t[20]=2; t[21]=4; t[22]=1460>>8; t[23]=1460&255; } if(n) memcpy(t+20+opt,data,n);
    static uint8_t ps[1600+12]; memcpy(ps,ip+12,8); ps[8]=0; ps[9]=6; ps[10]=tl>>8; ps[11]=tl; memcpy(ps+12,t,tl); c=csum(ps,12+tl); t[16]=c>>8; t[17]=c;
    send_frame(f,14+20+tl); }
static void handle_tcp(const uint8_t *ip,int ihl,int tot,uint32_t src,uint32_t dst){
    if(ts==TS_CLOSED||dst!=my_ip||src!=t_dip||tot-ihl<20) return; const uint8_t *t=ip+ihl; uint16_t sp=(t[0]<<8)|t[1], dp=(t[2]<<8)|t[3]; if(sp!=t_dp||dp!=t_sp) return;
    uint32_t seq=((uint32_t)t[4]<<24)|(t[5]<<16)|(t[6]<<8)|t[7], ack=((uint32_t)t[8]<<24)|(t[9]<<16)|(t[10]<<8)|t[11]; int doff=(t[12]>>4)*4; uint8_t fl=t[13];
    if(fl&4){ ts=TS_RST; return; }
    if(ts==TS_SYN){ if((fl&0x12)==0x12&&ack==snd_nxt){ rcv_nxt=seq+1; snd_una=ack; ts=TS_EST; tcp_seg(0x10,snd_nxt,0,0); } return; }
    if(fl&0x10){ if((int32_t)(ack-snd_una)>0) snd_una=ack; }
    int plen=tot-ihl-doff; const uint8_t *pl=t+doff;
    if(plen>0){ if(seq==rcv_nxt&&(uint32_t)plen<=TCPBUF-(t_head-t_tail)){ for(int i=0;i<plen;i++) tbuf[(t_head+i)%TCPBUF]=pl[i]; t_head+=plen; rcv_nxt+=plen; } tcp_seg(0x10,snd_nxt,0,0); }
    if((fl&1)&&seq+(plen>0?plen:0)==rcv_nxt){ rcv_nxt++; ts=TS_FIN; tcp_seg(0x10,snd_nxt,0,0); } }
int tcp_ready(void){ net_poll(); return t_head!=t_tail||ts!=TS_EST; }
int tcp_connect(uint32_t ip,uint16_t port){
    if(!present) return -3; if(!tbuf){ tbuf=kmalloc(TCPBUF); if(!tbuf) return -4; } uint8_t *m=get_mac(ip); if(!m) return -1; memcpy(t_mac,m,6);
    t_dip=ip; t_dp=port; t_sp=49152+(timer_ticks()&0x3FFF); t_head=t_tail=0; snd_una=(uint32_t)timer_ticks()*64000u+1234u; snd_nxt=snd_una+1; rcv_nxt=0; ts=TS_SYN;
    for(int tr=0;tr<4;tr++){ tcp_seg(2,snd_una,0,0); uint64_t t0=timer_ticks(); while(timer_ticks()-t0<timer_hz()&&ts==TS_SYN){ net_poll(); hlt(); } if(ts==TS_EST) return 0; if(ts==TS_RST) break; }
    ts=TS_CLOSED; return -2; }
int tcp_send(const void *data,int n){
    const uint8_t *p=data; while(n>0){ int c=n>1400?1400:n; uint32_t seq=snd_nxt; snd_nxt+=c; int ok=0;
        for(int tr=0;tr<6&&!ok;tr++){ tcp_seg(0x18,seq,p,c); uint64_t t0=timer_ticks(); while(timer_ticks()-t0<timer_hz()&&(int32_t)(snd_una-snd_nxt)<0&&ts==TS_EST){ net_poll(); hlt(); } ok=((int32_t)(snd_una-snd_nxt)>=0); if(ts!=TS_EST&&ts!=TS_FIN) return -3; }
        if(!ok) return -2; p+=c; n-=c; } return 0; }
/* >0 bayt, 0 = karsi taraf kapatti, -1 zaman asimi, -3 RST */
int tcp_recv(void *buf,int max,int ticks){
    uint64_t t0=timer_ticks(); for(;;){ net_poll(); if(t_head!=t_tail){ int n=0; uint8_t *o=buf; while(n<max&&t_head!=t_tail){ o[n++]=tbuf[t_tail%TCPBUF]; t_tail++; } return n; }
        if(ts==TS_FIN||ts==TS_CLOSED) return 0; if(ts==TS_RST) return -3; if(timer_ticks()-t0>=(uint64_t)ticks) return -1; hlt(); } }
void tcp_close(void){ if(ts==TS_EST||ts==TS_FIN){ tcp_seg(0x11,snd_nxt,0,0); uint64_t fl; __asm__ volatile("pushfq; pop %0":"=r"(fl)); uint64_t t0=timer_ticks(); while((fl&0x200)&&timer_ticks()-t0<timer_hz()/5){ net_poll(); hlt(); } } ts=TS_CLOSED; }
static volatile int got_reply; static uint16_t want_id, want_seq; static uint32_t reply_from;
static void handle(const uint8_t *f,int len){
    if(len<14) return; uint16_t et=(f[12]<<8)|f[13];
    if(et==0x0806 && len>=42){
        uint16_t op=(f[20]<<8)|f[21]; uint32_t sip,tip; memcpy(&sip,f+28,4); memcpy(&tip,f+38,4); sip=be32(sip); tip=be32(tip);
        arp_put(sip,f+22);
        if(op==1 && tip==my_ip) send_arp(2,f+22,sip,f+22);
    } else if(et==0x0800 && len>=34){
        const uint8_t *ip=f+14; if((ip[0]>>4)!=4) return; int ihl=(ip[0]&15)*4; uint32_t src,dst; memcpy(&src,ip+12,4); memcpy(&dst,ip+16,4); src=be32(src); dst=be32(dst);
        if(ip[9]==17){ int tot=(ip[2]<<8)|ip[3]; if(14+tot<=len) handle_udp(ip,ihl,tot,src,dst); return; } if(ip[9]==6){ int tot=(ip[2]<<8)|ip[3]; if(14+tot<=len) handle_tcp(ip,ihl,tot,src,dst); return; } if(ip[9]!=1||dst!=my_ip) return; const uint8_t *ic=ip+ihl; int il=((ip[2]<<8)|ip[3])-ihl; if(il<8||14+ihl+il>len) return;
        if(ic[0]==8){ uint8_t *m=arp_get(src); uint8_t mm[6]; if(m) memcpy(mm,m,6); else memcpy(mm,f+6,6); send_icmp(src,mm,0,(ic[4]<<8)|ic[5],(ic[6]<<8)|ic[7],ic+8,il-8>64?64:il-8); }
        else if(ic[0]==0 && ((ic[4]<<8)|ic[5])==want_id && ((ic[6]<<8)|ic[7])==want_seq){ got_reply=1; reply_from=src; }
    }
}
static void net_poll_u(void){
    if(!present) return;
    while(rx[rx_cur].status&1){ int len=rx[rx_cur].len; rxn++; handle(rxbuf[rx_cur],len); rx[rx_cur].status=0; W(0x2818,rx_cur); rx_cur=(rx_cur+1)%NRX; }
}
void net_poll(void){ uint64_t fl=irq_save(); net_poll_u(); irq_restore(fl); }
void net_init(void){
    const pci_dev_t *d=pci_find_id(0x8086,0x100E); if(!d) d=pci_find_id(0x8086,0x10D3); if(!d) d=pci_find_id(0x8086,0x100F);
    if(!d){ kprintf("[net] desteklenen ag karti yok (yalnizca Intel e1000/e1000e)\n"); return; }
    uint32_t cmd=pci_read32(d->bus,d->dev,d->fn,4); pci_write32(d->bus,d->dev,d->fn,4,cmd|7);
    uint64_t bar=pci_read32(d->bus,d->dev,d->fn,0x10)&~0xFULL; if(!vmm_map_mmio(bar,0x20000)){ kprintf("[net] MMIO eslenemedi\n"); return; } mmio=(volatile uint8_t*)(g_boot.hhdm+bar);
    W(0xD8,0xFFFFFFFF); W(0x0,R(0x0)|(1u<<26)); for(volatile int i=0;i<2000000;i++); W(0xD8,0xFFFFFFFF);
    rx=aligned(sizeof(rxd_t)*NRX,128); tx=aligned(sizeof(txd_t)*NTX,128); txbuf=aligned(2048*NTX,16);
    if(!rx||!tx||!txbuf){ kprintf("[net] bellek yok\n"); return; }
    for(int i=0;i<NRX;i++){ rxbuf[i]=aligned(2048,16); if(!rxbuf[i]){ kprintf("[net] bellek yok\n"); return; } rx[i].addr=phys(rxbuf[i]); }
    uint32_t ral=R(0x5400), rah=R(0x5404); mac[0]=ral;mac[1]=ral>>8;mac[2]=ral>>16;mac[3]=ral>>24;mac[4]=rah;mac[5]=rah>>8;
    W(0x5400,ral); W(0x5404,(rah&0xFFFF)|(1u<<31));
    for(int i=0;i<128;i++) W(0x5200+i*4,0);
    W(0x2800,phys(rx)&0xFFFFFFFF); W(0x2804,phys(rx)>>32); W(0x2808,NRX*16); W(0x2810,0); W(0x2818,NRX-1);
    W(0x100,(1<<1)|(1<<15)|(1u<<26));                                            /* EN | BAM | SECRC, 2048 bayt */
    W(0x3800,phys(tx)&0xFFFFFFFF); W(0x3804,phys(tx)>>32); W(0x3808,NTX*16); W(0x3810,0); W(0x3818,0);
    W(0x400,(1<<1)|(1<<3)|(0x0F<<4)|(0x40<<12)); W(0x410,0x0060200A);
    W(0x0,R(0x0)|(1<<6)|(1<<5));                                                 /* SLU | ASDE */
    for(volatile int i=0;i<3000000;i++);
    present=true; link=(R(0x8)&2)!=0;
    kprintf("[net] e1000 %02x:%02x:%02x:%02x:%02x:%02x link=%s ip=10.0.2.15 (statik)\n",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5],link?"up":"down");
}
bool net_present(void){ return present; } bool net_link(void){ return present && (R(0x8)&2); }
void net_mac(uint8_t *m){ memcpy(m,mac,6); } uint32_t net_getip(void){ return my_ip; } uint32_t net_getgw(void){ return gw_ip; }
void net_setip(uint32_t ip,uint32_t gw){ my_ip=ip; gw_ip=gw; memset(arp,0,sizeof arp); }
uint64_t net_rxcount(void){ return rxn; } uint64_t net_txcount(void){ return txn; }
bool net_parse_ip(const char *s,uint32_t *ip){ uint32_t v=0; for(int i=0;i<4;i++){ if(*s<'0'||*s>'9') return false; uint32_t o=0; while(*s>='0'&&*s<='9'){ o=o*10+(*s-'0'); s++; if(o>255) return false; }
        v=(v<<8)|o; if(i<3){ if(*s!='.') return false; s++; } } if(*s) return false; *ip=v; return true; }
int net_ping(uint32_t ip,int *ticks){
    static uint16_t seq; if(!present) return -3;
    uint32_t hop = ((ip^my_ip)&0xFFFFFF00)==0 ? ip : gw_ip; uint8_t bc[6]={255,255,255,255,255,255}, z[6]={0};
    uint8_t *m=arp_get(hop);
    for(int tr=0;tr<3 && !m;tr++){ send_arp(1,bc,hop,z); uint64_t t0=timer_ticks(); while(timer_ticks()-t0<50 && !m){ net_poll(); m=arp_get(hop); hlt(); } }
    if(!m) return -1; uint8_t mm[6]; memcpy(mm,m,6);
    uint8_t pl[32]; for(int i=0;i<32;i++) pl[i]='a'+i%26; want_id=0x0B15; want_seq=++seq; got_reply=0;
    uint64_t t0=timer_ticks(); send_icmp(ip,mm,8,want_id,want_seq,pl,32);
    while(timer_ticks()-t0<100 && !got_reply){ net_poll(); hlt(); }
    if(!got_reply) return -2; *ticks=(int)(timer_ticks()-t0); kprintf("[net] ping reply from %u.%u.%u.%u\n",ip>>24,(ip>>16)&255,(ip>>8)&255,ip&255); return 0;
}
