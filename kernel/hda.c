#include "orbix.h"
/* Intel High Definition Audio (PCI 04:03): Immediate-Command-Schnittstelle (ICS), Codec-Baum, ilk cikis yolu (Pin->..->DAC), tek akis, 16-bit stereo PCM (44.1/48 kHz). Polling. Yalniz oynatma (kayit yok).
   Intel HDA belirtimi rev 1.0a'ya gore yazildi. QEMU'da (intel-hda + hda-duplex) test edildi; gercek donanimda DENENMEDI. */
static volatile uint8_t *mm; static int codec=-1,afg,dac=-1,oss_base,ready_;
static char hda_why[96]="no HDA controller";
static uint64_t ph(void *p){ return (uint64_t)p-g_boot.hhdm; }
static void *al(size_t n){ uint8_t *p=kzalloc(n+256); return p?(void*)(((uint64_t)p+127)&~127ull):0; }
static inline uint8_t R8(int o){ return *(volatile uint8_t*)(mm+o); } static inline uint16_t R16(int o){ return *(volatile uint16_t*)(mm+o); } static inline uint32_t R32(int o){ return *(volatile uint32_t*)(mm+o); }
static inline void W8(int o,uint8_t v){ *(volatile uint8_t*)(mm+o)=v; } static inline void W16(int o,uint16_t v){ *(volatile uint16_t*)(mm+o)=v; } static inline void W32(int o,uint32_t v){ *(volatile uint32_t*)(mm+o)=v; }
static void spin(long n){ for(volatile long i=0;i<n;i++); }
static bool wait8(int o,uint8_t mask,uint8_t val){ for(long i=0;i<2000000;i++){ if((R8(o)&mask)==val) return true; } return false; }
static uint32_t verb(int nid,uint32_t v,uint32_t p){ /* v: 12-bit (p 8 bit) veya 4-bit (p 16 bit) */
    uint32_t cmd=((uint32_t)codec<<28)|((uint32_t)nid<<20)|(v>0xF?((v<<8)|(p&0xFF)):((v<<16)|(p&0xFFFF)));
    for(long k=0;k<2000000&&(R16(0x68)&1);k++); W16(0x68,2); W32(0x60,cmd); W16(0x68,1);
    for(long k=0;k<3000000;k++){ uint16_t s=R16(0x68); if(!(s&1)&&(s&2)){ return R32(0x64); } }
    kprintf("[hda] verb timeout cmd=%x ics=%x\n",cmd,R16(0x68)); return 0xFFFFFFFFu; }
static uint32_t par(int nid,int p){ return verb(nid,0xF00,p); }
static bool find_path(int nid,int depth,int *path,int *n){
    uint32_t caps=par(nid,9); int type=(caps>>20)&15; if(type==0){ path[(*n)++]=nid; return true; } if(depth>=4) return false;
    if(!(caps&(1<<8))) return false; /* baglanti listesi yok */
    uint32_t cl=par(nid,0xE); int cnt=cl&0x7F; bool lng=cl&0x80; if(lng) return false;
    for(int i=0;i<cnt&&i<8;i+=4){ uint32_t r=verb(nid,0xF02,i); for(int k=0;k<4&&i+k<cnt;k++){ int c=(r>>(8*k))&255; if(!c) continue; int save=*n; path[(*n)++]=nid; if(find_path(c,depth+1,path,n)){ path[(*n)++]=-(i+k)-1000; return true; } *n=save; } } return false; }
static int hda_init2(void);
int hda_init(void){ int r=hda_init2(); if(r&&r!=-1) kprintf("[hda] init failed (%d): %s\n",r,hda_why); else if(r==-1) kprintf("[hda] no HDA controller\n"); return r; }
static int hda_init2(void){
    const pci_dev_t *d=pci_find_class(4,3); if(!d){ return -1; } pci_write32(d->bus,d->dev,d->fn,4,pci_read32(d->bus,d->dev,d->fn,4)|6);
    uint64_t bar=(pci_read32(d->bus,d->dev,d->fn,0x10)&~0xFULL)|((uint64_t)pci_read32(d->bus,d->dev,d->fn,0x14)<<32); if(!vmm_map_mmio(bar,0x4000)){ ksnprintf(hda_why,sizeof hda_why,"MMIO map failed"); return -2; }
    mm=(volatile uint8_t*)(g_boot.hhdm+bar);
    W32(0x08,0); wait8(0x08,1,0); spin(200000); W32(0x08,1); if(!wait8(0x08,1,1)){ ksnprintf(hda_why,sizeof hda_why,"controller reset timeout"); return -3; } spin(2000000);
    uint16_t st=R16(0x0E); if(!st){ ksnprintf(hda_why,sizeof hda_why,"no codec present"); return -4; } for(int i=0;i<15;i++) if(st&(1<<i)){ codec=i; break; }
    uint32_t sub=par(0,4); kprintf("[hda] codec addr %d root subnodes %x; gcap %x vmaj %x\n",codec,sub,R16(0),R8(3)); int fg0=(sub>>16)&255, nfg=sub&255; afg=-1; kprintf("[hda] fg0=%d nfg=%d type=%x\n",fg0,nfg,par(fg0,5)); for(int i=0;i<nfg;i++){ if((par(fg0+i,5)&255)==1){ afg=fg0+i; break; } } if(afg<0){ ksnprintf(hda_why,sizeof hda_why,"no audio function group"); return -6; }
    verb(afg,0x705,0); spin(500000);
    sub=par(afg,4); int w0=(sub>>16)&255, nw=sub&255; int path[16],pn=0,pin=-1,best=-1;
    for(int i=0;i<nw;i++){ int nid=w0+i; uint32_t caps=par(nid,9); if(((caps>>20)&15)!=4) continue; uint32_t pc=par(nid,0xC); if(!(pc&(1<<4))) continue; uint32_t cfg=verb(nid,0xF1C,0); int conn=(cfg>>30)&3; if(conn==1) continue;
        int dev=(cfg>>20)&15; int score=dev==1?3:dev==0?2:dev==2?1:0; if(dev>2&&dev!=4) continue; if(score>best){ int p2[16],n2=0; if(find_path(nid,0,p2,&n2)){ best=score; pin=nid; pn=n2; memcpy(path,p2,sizeof path); } } }
    if(pin<0){ ksnprintf(hda_why,sizeof hda_why,"no output pin with a DAC path"); return -7; }
    /* path[]: pin, ..., dac, ve baglanti indeksleri (-(idx)-1000) ters sirada */
    int nodes[8],idx[8],nn=0,ni=0; for(int i=0;i<pn;i++){ if(path[i]<=-1000) idx[ni++]=-(path[i]+1000); else nodes[nn++]=path[i]; }
    /* idx sirasi: en ic (DAC'a yakin) once eklenmis -> ters cevir: idx[0] pine ait olmali */
    int ridx[8]; for(int i=0;i<ni;i++) ridx[i]=idx[ni-1-i];
    for(int i=0;i<nn;i++){ int nid=nodes[i]; verb(nid,0x705,0); uint32_t caps=par(nid,9); int type=(caps>>20)&15;
        if(i<ni&&type!=0){ verb(nid,0x701,ridx[i]>=0?ridx[i]:0); }
        uint32_t oc=par(nid,0x12); if(!(caps&4)) oc=0; (void)oc; uint32_t ac=(caps&(1<<2))?par(nid,0x12):0; int g=ac&0x7F; if(caps&(1<<2)) verb(nid,0x3,0xB000|g); /* cikis amfisi: 0 dB, mute yok */
        if(caps&(1<<1)){ uint32_t ic=par(nid,0xD); int ig=ic&0x7F; int ci=(i<ni?ridx[i]:0); verb(nid,0x3,0x7000|(ci<<8)|ig); }
        if(type==4){ verb(nid,0x707,0x40); uint32_t pc=par(nid,0xC); if(pc&(1<<16)) verb(nid,0x70C,2); } if(type==0) dac=nid; }
    if(dac<0) return -8;
    uint16_t gcap=R16(0); int iss=(gcap>>8)&15, oss=(gcap>>12)&15; if(!oss){ ksnprintf(hda_why,sizeof hda_why,"no output stream"); return -9; } oss_base=0x80+0x20*iss; ready_=1;
    kprintf("[hda] codec %d, output pin %d -> DAC %d, %d output stream(s)\n",codec,pin,dac,oss); return 0; }
bool hda_ready(void){ return ready_; } const char *hda_status(void){ return ready_?"ready":hda_why; }
/* 16-bit stereo PCM oynat; rate 44100/48000. bloklar. */
int hda_play(const int16_t *pcm,uint32_t frames,uint32_t rate){
    if(!ready_) return -1; if(rate!=44100&&rate!=48000) return -2; uint32_t bytes=frames*4; uint32_t total=(bytes+4095)&~4095u; if(total<8192) total=8192; if(total>(8u<<20)) return -3;
    uint8_t *raw=kzalloc(total+256),*raw2=kzalloc(512); if(!raw||!raw2){ if(raw) kfree(raw); if(raw2) kfree(raw2); return -4; } uint8_t *buf=(uint8_t*)(((uint64_t)raw+127)&~127ull); uint64_t *bdl=(uint64_t*)(((uint64_t)raw2+127)&~127ull); memcpy(buf,pcm,bytes);
    uint32_t half=total/2; bdl[0]=ph(buf); ((uint32_t*)bdl)[2]=half; ((uint32_t*)bdl)[3]=0; bdl[2]=ph(buf)+half; ((uint32_t*)bdl)[6]=half; ((uint32_t*)bdl)[7]=0;
    int s=oss_base; W8(s,R8(s)&~2); W8(s,1); wait8(s,1,1); W8(s,0); wait8(s,1,0);
    uint16_t fmt=(rate==44100?(1<<14):0)|0x0011; verb(dac,0x2,fmt); verb(dac,0x706,0x10);
    W8(s+2,0x10); W32(s+8,total); W16(s+0xC,1); W16(s+0x12,fmt); W32(s+0x18,ph(bdl)&0xFFFFFFFF); W32(s+0x1C,ph(bdl)>>32); W8(s+3,0x1C);
    W32(0x08,R32(0x08)); W8(s,R8(s)|2); uint32_t ms=(uint32_t)((uint64_t)frames*1000/rate)+60; uint64_t t0=timer_ticks(); while(timer_ticks()-t0<(uint64_t)ms*timer_hz()/1000+1){ hlt(); }
    W8(s,R8(s)&~2); kfree(raw); kfree(raw2); return 0; }
