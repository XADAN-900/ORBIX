#include "orbis.h"
/* Intel e1000 (82540EM/82574L) surucusu + ARP, IPv4, ICMP echo. Polling tabanli, statik IP. DHCP/DNS/UDP/TCP yok. */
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

static void send_frame(const void *d,int len){
    if(!present) return;
    int t=tx_cur; for(int i=0;i<1000000 && tx[t].cmd && !(tx[t].status&1);i++);
    memcpy(txbuf+t*2048,d,len); if(len<60){ memset(txbuf+t*2048+len,0,60-len); len=60; }
    tx[t].addr=phys(txbuf+t*2048); tx[t].len=len; tx[t].cmd=0x0B; tx[t].status=0;   /* EOP|IFCS|RS */
    tx_cur=(t+1)%NTX; W(0x3818,tx_cur); txn++;
}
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
static volatile int got_reply; static uint16_t want_id, want_seq; static uint32_t reply_from;
static void handle(const uint8_t *f,int len){
    if(len<14) return; uint16_t et=(f[12]<<8)|f[13];
    if(et==0x0806 && len>=42){
        uint16_t op=(f[20]<<8)|f[21]; uint32_t sip,tip; memcpy(&sip,f+28,4); memcpy(&tip,f+38,4); sip=be32(sip); tip=be32(tip);
        arp_put(sip,f+22);
        if(op==1 && tip==my_ip) send_arp(2,f+22,sip,f+22);
    } else if(et==0x0800 && len>=34){
        const uint8_t *ip=f+14; if((ip[0]>>4)!=4||ip[9]!=1) return; int ihl=(ip[0]&15)*4; uint32_t src,dst; memcpy(&src,ip+12,4); memcpy(&dst,ip+16,4); src=be32(src); dst=be32(dst);
        if(dst!=my_ip) return; const uint8_t *ic=ip+ihl; int il=((ip[2]<<8)|ip[3])-ihl; if(il<8||14+ihl+il>len) return;
        if(ic[0]==8){ uint8_t *m=arp_get(src); uint8_t mm[6]; if(m) memcpy(mm,m,6); else memcpy(mm,f+6,6); send_icmp(src,mm,0,(ic[4]<<8)|ic[5],(ic[6]<<8)|ic[7],ic+8,il-8>64?64:il-8); }
        else if(ic[0]==0 && ((ic[4]<<8)|ic[5])==want_id && ((ic[6]<<8)|ic[7])==want_seq){ got_reply=1; reply_from=src; }
    }
}
void net_poll(void){
    if(!present) return;
    while(rx[rx_cur].status&1){ int len=rx[rx_cur].len; rxn++; handle(rxbuf[rx_cur],len); rx[rx_cur].status=0; W(0x2818,rx_cur); rx_cur=(rx_cur+1)%NRX; }
}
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
