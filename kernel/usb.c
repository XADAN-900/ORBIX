#include "orbix.h"
/* xHCI (USB 3) host controller: HID boot keyboard + boot mouse on root ports (hubs are NOT supported). Polling, no interrupts. 32-byte contexts only.
   Written from the xHCI 1.2 specification. Tested in QEMU (qemu-xhci + usb-kbd/usb-mouse); not tested on real hardware. */
static volatile uint8_t *cap,*op,*rt,*db; static int maxslots,maxports;
static uint64_t *dcbaa; static struct { uint32_t *trb; int enq,n; int cyc; } cmdr; static uint32_t *evr; static int evdq, evcyc=1;
#define RN 16
typedef struct { bool used; int slot,port,speed; uint32_t *ep0; int e0enq,e0cyc; uint8_t *outctx,*inctx; int kind; /* 1 kbd 2 mouse */ int dci; uint32_t *ir; int ienq,icyc; uint8_t *ibuf; uint8_t prev[8]; } udev_t;
static udev_t dev[4]; static volatile int cmd_done, cmd_code, cmd_slot; static volatile int xf_done, xf_code;
static inline uint32_t R32(volatile uint8_t *b,int o){ return *(volatile uint32_t*)(b+o); } static inline void W32(volatile uint8_t *b,int o,uint32_t v){ *(volatile uint32_t*)(b+o)=v; }
static uint64_t ph(void *p){ return (uint64_t)p-g_boot.hhdm; }
static void *al(size_t n){ uint8_t *p=kzalloc(n+4096); return p?(void*)(((uint64_t)p+4095)&~4095ull):0; }
static void ring_push(uint32_t *ring,int *enq,int *cyc,uint32_t a,uint32_t b,uint32_t c,uint32_t d){
    uint32_t *t=ring+*enq*4; t[0]=a; t[1]=b; t[2]=c; t[3]=(d&~1u)|(*cyc?1:0); (*enq)++;
    if(*enq==RN-1){ uint32_t *l=ring+*enq*4; uint64_t p=ph(ring); l[0]=p&0xFFFFFFFF; l[1]=p>>32; l[2]=0; l[3]=(6<<10)|(1<<1)|(*cyc?1:0); *enq=0; *cyc^=1; } }
static void events(void){
    for(;;){ uint32_t *e=evr+evdq*4; if(((e[3]&1))!=(uint32_t)evcyc) break; int type=(e[3]>>10)&63;
        if(type==33){ cmd_code=(e[2]>>24)&255; cmd_slot=(e[3]>>24)&255; cmd_done=1; }
        else if(type==32){ int slot=(e[3]>>24)&255, ep=(e[3]>>16)&31; int cc=(e[2]>>24)&255;
            for(int i=0;i<4;i++) if(dev[i].used&&dev[i].slot==slot){ if(ep==1){ xf_code=cc; xf_done=1; } else if(ep==dev[i].dci) dev[i].ibuf[8]=1; } }
        evdq++; if(evdq==256){ evdq=0; evcyc^=1; } }
    uint64_t p=ph(evr)+(uint64_t)evdq*16; W32(rt,0x20+0x18,(p&0xFFFFFFFF)|8); W32(rt,0x20+0x1C,p>>32); }
static int command(uint32_t a,uint32_t b,uint32_t c,uint32_t d,int *slot){
    cmd_done=0; ring_push(cmdr.trb,&cmdr.enq,&cmdr.cyc,a,b,c,d); W32(db,0,0);
    for(long i=0;i<3000000&&!cmd_done;i++){ events(); } if(!cmd_done) return -1; if(slot) *slot=cmd_slot; return cmd_code; }
static int ctrl(udev_t *u,uint8_t rt_,uint8_t req,uint16_t val,uint16_t idx,uint16_t len,void *buf,bool in){
    uint32_t *r=u->ep0; xf_done=0; uint64_t bp=ph(buf);
    uint32_t s0=rt_|(req<<8)|((uint32_t)val<<16), s1=idx|((uint32_t)len<<16);
    ring_push(r,&u->e0enq,&u->e0cyc,s0,s1,8,(2<<10)|(1<<6)|((len?(in?3:2):0)<<16));
    if(len) ring_push(r,&u->e0enq,&u->e0cyc,bp&0xFFFFFFFF,bp>>32,len,(3<<10)|((in?1:0)<<16));
    ring_push(r,&u->e0enq,&u->e0cyc,0,0,0,(4<<10)|(1<<5)|((len&&in)?0:(1<<16)));
    W32(db,u->slot*4,1);
    for(long i=0;i<3000000&&!xf_done;i++) events(); return xf_done?xf_code:-1; }
static void arm(udev_t *u){ u->ibuf[8]=0; uint64_t bp=ph(u->ibuf); ring_push(u->ir,&u->ienq,&u->icyc,bp&0xFFFFFFFF,bp>>32,8,(1<<10)|(1<<5)); W32(db,u->slot*4,u->dci); }
static const char hid_lo[]="abcdefghijklmnopqrstuvwxyz1234567890\n\x1b\b\t -=[]\\#;'`,./";
static const char hid_hi[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\x1b\b\t _+{}|~:\"~<>?";
static void kbd_report(udev_t *u,const uint8_t *r){
    bool sh=r[0]&0x22, ct=r[0]&0x11, alt=r[0]&0x44;
    for(int i=2;i<8;i++){ uint8_t k=r[i]; if(k<4) continue; bool old=false; for(int j=2;j<8;j++) if(u->prev[j]==k) old=true; if(old) continue; int key=0;
        if(k>=4&&k<=56&&k!=50) key=(sh?hid_hi:hid_lo)[k-4]; else switch(k){ case 82:key=KEY_UP;break; case 81:key=KEY_DOWN;break; case 80:key=KEY_LEFT;break; case 79:key=KEY_RIGHT;break;
            case 74:key=KEY_HOME;break; case 77:key=KEY_END;break; case 76:key=KEY_DEL;break; case 75:key=KEY_PGUP;break; case 78:key=KEY_PGDN;break; case 58:case 59:case 60:case 61:key=KEY_F1+(k-58);break; }
        if(key){ kprintf("[usb] key %x\n",key); kbd_inject(key,ct,alt,sh); } }
    memcpy(u->prev,r,8); }
static void enumerate(int port){
    int slot; if(command(0,0,0,9<<10,&slot)!=1||!slot){ kprintf("[usb] enable slot failed\n"); return; }
    udev_t *u=0; for(int i=0;i<4;i++) if(!dev[i].used){ u=&dev[i]; break; } if(!u) return; memset(u,0,sizeof *u); u->used=true; u->slot=slot; u->port=port;
    uint32_t sc=R32(op,0x400+0x10*(port-1)); u->speed=(sc>>10)&15; u->ep0=al(4096); u->e0cyc=1; u->outctx=al(4096); u->inctx=al(4096); u->ibuf=al(4096); u->ir=al(4096); u->icyc=1;
    if(!u->ep0||!u->outctx||!u->inctx||!u->ibuf||!u->ir){ u->used=false; return; } dcbaa[slot]=ph(u->outctx);
    uint32_t *ic=(uint32_t*)u->inctx; ic[1]=3; ic[8]=(1u<<27)|((uint32_t)u->speed<<20); ic[9]=(uint32_t)port<<16;
    int mps=u->speed==2?8:u->speed==4?512:64; ic[16+1]=(3<<1)|(4<<3)|((uint32_t)mps<<16); uint64_t dq=ph(u->ep0)|1; ic[16+2]=dq&0xFFFFFFFF; ic[16+3]=dq>>32; ic[16+4]=8;
    if(command(ph(u->inctx)&0xFFFFFFFF,ph(u->inctx)>>32,0,(11<<10)|((uint32_t)slot<<24),0)!=1){ kprintf("[usb] address device failed\n"); u->used=false; return; }
    uint8_t *cd=al(4096); if(!cd){ u->used=false; return; }
    if(ctrl(u,0x80,6,0x0200,0,64,cd,true)!=1&&ctrl(u,0x80,6,0x0200,0,64,cd,true)!=13){ kprintf("[usb] config descriptor failed\n"); u->used=false; return; }
    int total=cd[2]|(cd[3]<<8); if(total>64) total=64; int ifc=-1,kind=0,epa=0,mp=8; bool inhid=false;
    for(int o=cd[0];o+2<=total&&cd[o];o+=cd[o]){ if(cd[o+1]==4){ inhid=(cd[o+5]==3&&cd[o+6]==1&&(cd[o+7]==1||cd[o+7]==2)); if(inhid){ ifc=cd[o+2]; kind=cd[o+7]; } }
        else if(cd[o+1]==5&&inhid&&(cd[o+2]&0x80)&&(cd[o+3]&3)==3&&!epa){ epa=cd[o+2]&15; mp=cd[o+4]|(cd[o+5]<<8); } }
    if(!kind||!epa){ kprintf("[usb] port %d: not a HID boot keyboard/mouse (ignored)\n",port); u->used=false; return; }
    u->kind=kind; u->dci=epa*2+1; ctrl(u,0,9,cd[5],0,0,0,false); ctrl(u,0x21,0x0B,0,ifc,0,0,false);
    memset(u->inctx,0,4096); ic=(uint32_t*)u->inctx; ic[1]=1|(1u<<u->dci); ic[8]=((uint32_t)u->dci<<27)|((uint32_t)u->speed<<20); ic[9]=(uint32_t)port<<16;
    uint32_t *ec=ic+8*(1+u->dci); ec[0]=6u<<16; ec[1]=(3<<1)|(7<<3)|((uint32_t)(mp>64?64:mp)<<16); dq=ph(u->ir)|1; ec[2]=dq&0xFFFFFFFF; ec[3]=dq>>32; ec[4]=8|(8<<16);
    if(command(ph(u->inctx)&0xFFFFFFFF,ph(u->inctx)>>32,0,(12<<10)|((uint32_t)slot<<24),0)!=1){ kprintf("[usb] configure endpoint failed\n"); u->used=false; return; }
    kprintf("[usb] port %d: HID boot %s ready (slot %d)\n",port,kind==1?"keyboard":"mouse",slot); arm(u); }
void usb_init(void){
    const pci_dev_t *d=pci_find_class(0x0C,0x03); while(d&&d->prog!=0x30){ bool found=false; for(int i=0;i<pci_count();i++){ const pci_dev_t *x=pci_get(i); if(x->cls==0x0C&&x->sub==3&&x->prog==0x30){ d=x; found=true; break; } } if(!found) d=0; break; }
    if(!d){ kprintf("[usb] no xHCI controller\n"); return; }
    pci_write32(d->bus,d->dev,d->fn,4,pci_read32(d->bus,d->dev,d->fn,4)|6);
    uint64_t bar=(pci_read32(d->bus,d->dev,d->fn,0x10)&~0xFULL)|((uint64_t)pci_read32(d->bus,d->dev,d->fn,0x14)<<32); if(!vmm_map_mmio(bar,0x10000)){ kprintf("[usb] MMIO map failed\n"); return; }
    cap=(volatile uint8_t*)(g_boot.hhdm+bar); op=cap+(cap[0]); rt=cap+(R32(cap,0x18)&~0x1F); db=cap+(R32(cap,0x14)&~3);
    { uint32_t hccp=R32(cap,0x10); uint32_t xo=(hccp>>16)<<2; /* BIOS->OS sahiplik devri (USB Legacy Support, ID 1) */
      for(int g=0;xo&&g<32;g++){ uint32_t v=R32(cap,xo); if((v&255)==1){ W32(cap,xo,v|(1u<<24)); for(long i=0;i<2000000&&(R32(cap,xo)&(1u<<16));i++); W32(cap,xo+4,0); break; } uint32_t nx=(v>>8)&255; if(!nx) break; xo+=nx<<2; } }
    uint32_t hcs1=R32(cap,4), hcs2=R32(cap,8), hcc=R32(cap,0x10); maxslots=hcs1&255; maxports=hcs1>>24; if(hcc&4){ kprintf("[usb] 64-byte contexts not supported\n"); return; }
    W32(op,0,R32(op,0)&~1u); for(long i=0;i<3000000&&!(R32(op,4)&1);i++); W32(op,0,2); for(long i=0;i<3000000&&(R32(op,0)&2);i++); for(long i=0;i<3000000&&(R32(op,4)&(1<<11));i++);
    if(maxslots>16) maxslots=16; W32(op,0x38,maxslots); dcbaa=al(4096); cmdr.trb=al(4096); evr=al(4096*4); uint64_t *erst=al(4096); if(!dcbaa||!cmdr.trb||!evr||!erst) return;
    int nsp=((hcs2>>21)&31)<<5|((hcs2>>27)&31); if(nsp){ uint64_t *sp=al(4096); for(int i=0;i<nsp&&i<500;i++){ void *pg=al(4096); sp[i]=ph(pg); } dcbaa[0]=ph(sp); }
    W32(op,0x30,ph(dcbaa)&0xFFFFFFFF); W32(op,0x34,ph(dcbaa)>>32);
    cmdr.enq=0; cmdr.cyc=1; { uint64_t p=ph(cmdr.trb); uint32_t *l=cmdr.trb+(RN-1)*4; l[0]=p&0xFFFFFFFF; l[1]=p>>32; l[3]=(6<<10)|(1<<1); W32(op,0x18,(p&0xFFFFFFFF)|1); W32(op,0x1C,p>>32); }
    erst[0]=ph(evr); erst[1]=256; W32(rt,0x20+8,1); W32(rt,0x20+0x10,ph(erst)&0xFFFFFFFF); W32(rt,0x20+0x14,ph(erst)>>32); W32(rt,0x20+0x18,(ph(evr)&0xFFFFFFFF)|8); W32(rt,0x20+0x1C,ph(evr)>>32);
    W32(op,0,1|4); for(long i=0;i<3000000&&(R32(op,4)&1);i++);
    kprintf("[usb] xHCI: %d ports, %d slots\n",maxports,maxslots); int found=0;
    for(int p=1;p<=maxports;p++){ uint32_t sc=R32(op,0x400+0x10*(p-1)); if(!(sc&1)) continue;
        W32(op,0x400+0x10*(p-1),(sc&0x0E01C3E0)|(1<<4)); for(long i=0;i<3000000;i++){ sc=R32(op,0x400+0x10*(p-1)); if(sc&(1<<21)) break; }
        W32(op,0x400+0x10*(p-1),(sc&0x0E01C3E0)|(0xFE<<16)); sc=R32(op,0x400+0x10*(p-1)); if(!(sc&2)) continue; enumerate(p); found++; }
    if(!found) kprintf("[usb] no devices on root ports\n"); }
void usb_poll(void){ if(!cap) return; events();
    for(int i=0;i<4;i++){ udev_t *u=&dev[i]; if(!u->used||!u->ibuf[8]) continue; uint8_t r[8]; memcpy(r,u->ibuf,8);
        if(u->kind==1) kbd_report(u,r); else mouse_inject((int8_t)r[1],(int8_t)r[2],r[0],(int8_t)r[3]);
        arm(u); } }
