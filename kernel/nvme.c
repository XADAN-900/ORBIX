#include "orbix.h"
/* NVMe (PCIe) surucusu: admin + 1 I/O kuyrugu, yoklamali (polling), 512 B sektor, sektor okuma/yazma. Tek ad alani (NSID 1). */
static volatile uint8_t *rg; static uint32_t stride; static uint64_t nsectors; static char nmodel[41];
static uint8_t *asq,*acq,*isq,*icq,*dbuf; static uint16_t atail,ahead,itail,ihead; static uint8_t aph=1,iph=1; static uint16_t cidn=1;
#define QD 16
static inline uint32_t R32(int o){ return *(volatile uint32_t*)(rg+o); } static inline void W32(int o,uint32_t v){ *(volatile uint32_t*)(rg+o)=v; }
static uint64_t ph(void *p){ return (uint64_t)p-g_boot.hhdm; }
static void *al(size_t n){ uint8_t *p=kzalloc(n+4096); return p?(void*)(((uint64_t)p+4095)&~4095ull):0; }
static int submit(bool admin,uint32_t *cmd){
    uint8_t *sq=admin?asq:isq, *cq=admin?acq:icq; uint16_t *tail=admin?&atail:&itail,*head=admin?&ahead:&ihead; uint8_t *phase=admin?&aph:&iph; int qid=admin?0:1;
    cmd[0]=(cmd[0]&0xFFFF)|((uint32_t)cidn++<<16); memcpy(sq+(size_t)*tail*64,cmd,64); *tail=(*tail+1)%QD; W32(0x1000+(2*qid)*(4<<stride),*tail);
    for(long i=0;i<20000000;i++){ volatile uint32_t *e=(volatile uint32_t*)(cq+(size_t)*head*16); uint32_t dw3=e[3];
        if(((dw3>>16)&1)==*phase){ int sc=(dw3>>17)&0x7FFF; *head=(*head+1)%QD; if(*head==0) *phase^=1; W32(0x1000+(2*qid+1)*(4<<stride),*head); return sc; } }
    return -1; }
void nvme_init(void){
    const pci_dev_t *d=pci_find_class(0x01,0x08); if(!d){ kprintf("[nvme] no NVMe controller\n"); return; }
    pci_write32(d->bus,d->dev,d->fn,4,pci_read32(d->bus,d->dev,d->fn,4)|6);
    uint64_t bar=(pci_read32(d->bus,d->dev,d->fn,0x10)&~0xFULL)|((uint64_t)pci_read32(d->bus,d->dev,d->fn,0x14)<<32); if(!vmm_map_mmio(bar,0x4000)){ kprintf("[nvme] MMIO map failed\n"); return; } rg=(volatile uint8_t*)(g_boot.hhdm+bar);
    uint32_t caplo=R32(0), caphi=R32(4); (void)caplo; stride=caphi&15;
    W32(0x14,0); for(long i=0;i<5000000&&(R32(0x1C)&1);i++); if(R32(0x1C)&1){ kprintf("[nvme] cannot disable\n"); return; }
    asq=al(4096); acq=al(4096); isq=al(4096); icq=al(4096); dbuf=al(4096); if(!asq||!acq||!isq||!icq||!dbuf) return;
    W32(0x24,((QD-1)<<16)|(QD-1)); W32(0x28,ph(asq)&0xFFFFFFFF); W32(0x2C,ph(asq)>>32); W32(0x30,ph(acq)&0xFFFFFFFF); W32(0x34,ph(acq)>>32);
    W32(0x14,1|(6<<16)|(4<<20)); for(long i=0;i<5000000&&!(R32(0x1C)&1);i++); if(!(R32(0x1C)&1)){ kprintf("[nvme] controller did not become ready\n"); return; }
    uint32_t c[16]; 
    memset(c,0,64); c[0]=6; c[1]=0; { uint64_t p=ph(dbuf); c[6]=p&0xFFFFFFFF; c[7]=p>>32; } c[10]=1; if(submit(true,c)){ kprintf("[nvme] identify controller failed\n"); return; }
    { const char *m=(const char*)dbuf+24; for(int i=0;i<40;i++) nmodel[i]=m[i]; nmodel[40]=0; for(int i=39;i>=0&&nmodel[i]==' ';i--) nmodel[i]=0; }
    memset(c,0,64); c[0]=5; { uint64_t p=ph(icq); c[6]=p&0xFFFFFFFF; c[7]=p>>32; } c[10]=((QD-1)<<16)|1; c[11]=1; if(submit(true,c)){ kprintf("[nvme] create I/O CQ failed\n"); return; }
    memset(c,0,64); c[0]=1; { uint64_t p=ph(isq); c[6]=p&0xFFFFFFFF; c[7]=p>>32; } c[10]=((QD-1)<<16)|1; c[11]=(1<<16)|1; if(submit(true,c)){ kprintf("[nvme] create I/O SQ failed\n"); return; }
    memset(dbuf,0,4096); memset(c,0,64); c[0]=6; c[1]=1; { uint64_t p=ph(dbuf); c[6]=p&0xFFFFFFFF; c[7]=p>>32; } c[10]=0; if(submit(true,c)){ kprintf("[nvme] identify namespace failed\n"); return; }
    nsectors=*(uint64_t*)dbuf; int fl=dbuf[26]&15; int lbads=(*(uint32_t*)(dbuf+128+4*fl)>>16)&255;
    if(!nsectors||lbads!=9){ kprintf("[nvme] unsupported namespace (sectors=%lu lbads=%d)\n",nsectors,lbads); return; }
    kprintf("[nvme] disk: %s, %lu MiB\n",nmodel,nsectors>>11); disk_add_nvme(nmodel,nsectors);
}
int nvme_rw(uint64_t lba,uint32_t cnt,void *buf,bool wr){
    while(cnt){ uint32_t n=cnt>8?8:cnt; uint32_t c[16]; memset(c,0,64); c[0]=wr?1:2; c[1]=1; uint64_t p=ph(dbuf); c[6]=p&0xFFFFFFFF; c[7]=p>>32; c[10]=(uint32_t)lba; c[11]=(uint32_t)(lba>>32); c[12]=n-1;
        if(wr) memcpy(dbuf,buf,n*512); if(submit(false,c)) return -3; if(!wr) memcpy(buf,dbuf,n*512); buf=(uint8_t*)buf+n*512; lba+=n; cnt-=n; }
    return 0; }
