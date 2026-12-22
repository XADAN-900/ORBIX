#include "orbix.h"
/* AHCI (SATA) surucusu: tanima (IDENTIFY), sektor okuma ve yazma (WRITE DMA EXT). Yazma yalnizca ORBFS tarafindan, acik onayla cagrilir. */
static volatile uint8_t *hba; static disk_t disks[8]; static int ndisk;
static struct { uint8_t *clb,*fb,*ct,*buf; } ps[32];
static inline uint32_t H(int o){ return *(volatile uint32_t*)(hba+o); }
static inline void HW(int o,uint32_t v){ *(volatile uint32_t*)(hba+o)=v; }
static uint64_t phys(void *p){ return (uint64_t)p-g_boot.hhdm; }
static void *aligned(size_t n,size_t al){ uint8_t *p=kzalloc(n+al); return p?(void*)(((uint64_t)p+al-1)&~(uint64_t)(al-1)):0; }
#define PB(p) (0x100+(p)*0x80)

static bool stop(int p){ uint32_t c=H(PB(p)+0x18); HW(PB(p)+0x18,c&~(1u|(1u<<4)));
    for(int i=0;i<1000000;i++){ if(!(H(PB(p)+0x18)&((1u<<15)|(1u<<14)))) return true; } return false; }
static void start(int p){ while(H(PB(p)+0x18)&(1u<<15)); HW(PB(p)+0x18,H(PB(p)+0x18)|(1u<<4)|1u); }

static bool issue(int p,uint8_t cmd,uint64_t lba,uint32_t cnt,uint8_t *buf,uint32_t bytes){
    uint32_t *hd=(uint32_t*)ps[p].clb; hd[0]=5|(1u<<16)|(cmd==0x35?(1u<<6):0); hd[1]=0; hd[2]=phys(ps[p].ct)&0xFFFFFFFF; hd[3]=phys(ps[p].ct)>>32;
    uint8_t *ct=ps[p].ct; memset(ct,0,0x90); ct[0]=0x27; ct[1]=0x80; ct[2]=cmd; ct[7]=(cmd==0xEC)?0:(1<<6);
    ct[4]=lba;ct[5]=lba>>8;ct[6]=lba>>16;ct[8]=lba>>24;ct[9]=lba>>32;ct[10]=lba>>40; ct[12]=cnt;ct[13]=cnt>>8;
    uint32_t *pr=(uint32_t*)(ct+0x80); uint64_t pa=phys(buf); pr[0]=pa&0xFFFFFFFF; pr[1]=pa>>32; pr[2]=0; pr[3]=(bytes-1)|(1u<<31);
    for(int i=0;i<1000000;i++) if(!(H(PB(p)+0x20)&0x88)) break;
    HW(PB(p)+0x10,0xFFFFFFFF); HW(PB(p)+0x38,1);
    for(int i=0;i<5000000;i++){ if(!(H(PB(p)+0x38)&1)) return !(H(PB(p)+0x10)&(1u<<30)); if(H(PB(p)+0x10)&(1u<<30)) return false; }
    return false;
}
void ahci_init(void){
    const pci_dev_t *d=pci_find_class(0x01,0x06); if(!d){ kprintf("[ahci] AHCI denetleyici yok\n"); return; }
    pci_write32(d->bus,d->dev,d->fn,4,pci_read32(d->bus,d->dev,d->fn,4)|6);
    uint64_t bar=pci_read32(d->bus,d->dev,d->fn,0x24)&~0xFULL; if(!vmm_map_mmio(bar,0x2000)){ kprintf("[ahci] MMIO eslenemedi\n"); return; } hba=(volatile uint8_t*)(g_boot.hhdm+bar);
    HW(0x04,H(0x04)|(1u<<31)); uint32_t pi=H(0x0C);
    for(int p=0;p<32;p++){ if(!(pi&(1u<<p))) continue;
        uint32_t ss=H(PB(p)+0x28); if((ss&0xF)!=3 || ((ss>>8)&0xF)!=1) continue; if(H(PB(p)+0x24)!=0x101) continue;
        if(!stop(p)){ kprintf("[ahci] port %d durdurulamadi\n",p); continue; }
        ps[p].clb=aligned(1024,1024); ps[p].fb=aligned(256,256); ps[p].ct=aligned(0x100,128); ps[p].buf=aligned(512*128,16);
        if(!ps[p].clb||!ps[p].fb||!ps[p].ct||!ps[p].buf) continue;
        HW(PB(p)+0x00,phys(ps[p].clb)&0xFFFFFFFF); HW(PB(p)+0x04,phys(ps[p].clb)>>32);
        HW(PB(p)+0x08,phys(ps[p].fb)&0xFFFFFFFF); HW(PB(p)+0x0C,phys(ps[p].fb)>>32); HW(PB(p)+0x30,0xFFFFFFFF); HW(PB(p)+0x10,0xFFFFFFFF);
        start(p); uint16_t id[256]; uint8_t *ib=ps[p].buf;
        if(!issue(p,0xEC,0,0,ib,512)){ kprintf("[ahci] port %d IDENTIFY basarisiz\n",p); continue; } memcpy(id,ib,512);
        disk_t *k=&disks[ndisk]; for(int i=0;i<20;i++){ k->model[i*2]=id[27+i]>>8; k->model[i*2+1]=id[27+i]&255; } k->model[40]=0;
        for(int i=39;i>=0&&k->model[i]==' ';i--) k->model[i]=0;
        k->sectors=((uint64_t)id[103]<<48)|((uint64_t)id[102]<<32)|((uint64_t)id[101]<<16)|id[100]; k->port=p;
        kprintf("[ahci] disk %d: %s, %lu MiB (port %d)\n",ndisk,k->model,k->sectors>>11,p); if(++ndisk>=8) break; }
    if(!ndisk) kprintf("[ahci] bagli SATA disk yok\n");
}
void disk_add_nvme(const char *m,uint64_t sec){ if(ndisk>=8) return; disk_t *k=&disks[ndisk]; strncpy(k->model,m,40); k->model[40]=0; k->sectors=sec; k->port=100; ndisk++; }
void disk_add_usb(const char *m,uint64_t sec){ if(ndisk>=8) return; disk_t *k=&disks[ndisk]; strncpy(k->model,m,40); k->model[40]=0; k->sectors=sec; k->port=101; ndisk++; }
int disk_count(void){ return ndisk; } const disk_t *disk_get(int i){ return i>=0&&i<ndisk?&disks[i]:0; }
int odisk_read(int dk,uint64_t lba,uint32_t cnt,void *buf){
    if(dk<0||dk>=ndisk||cnt==0||cnt>128) return -1; if(lba+cnt>disks[dk].sectors) return -2;
    if(disks[dk].port==100) return nvme_rw(lba,cnt,buf,false);
    if(disks[dk].port==101) return usb_disk_rw(lba,cnt,buf,false);
    int p=disks[dk].port; if(!issue(p,0x25,lba,cnt,ps[p].buf,cnt*512)) return -3; memcpy(buf,ps[p].buf,cnt*512); return 0;
}
int odisk_write(int dk,uint64_t lba,uint32_t cnt,const void *buf){
    if(dk<0||dk>=ndisk||cnt==0||cnt>128) return -1; if(lba+cnt>disks[dk].sectors) return -2;
    if(disks[dk].port==100) return nvme_rw(lba,cnt,(void*)buf,true);
    if(disks[dk].port==101) return usb_disk_rw(lba,cnt,(void*)buf,true);
    int p=disks[dk].port; memcpy(ps[p].buf,buf,cnt*512); if(!issue(p,0x35,lba,cnt,ps[p].buf,cnt*512)) return -3; return 0;
}
