#include "orbix.h"
/* PCI yapilandirma uzayi taramasi (mekanizma #1, 0xCF8/0xCFC). Yalnizca algilar; surucu yukleme yok. */
static pci_dev_t devs[64]; static int ndev;
static inline void outl(uint16_t p,uint32_t v){ __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p)); }
static inline uint32_t inl(uint16_t p){ uint32_t v; __asm__ volatile("inl %1,%0":"=a"(v):"Nd"(p)); return v; }
static uint32_t rd(int b,int d,int f,int off){ outl(0xCF8,0x80000000u|(b<<16)|(d<<11)|(f<<8)|(off&0xFC)); return inl(0xCFC); }
uint32_t pci_read32(int b,int d,int f,int off){ return rd(b,d,f,off); }
void pci_write32(int b,int d,int f,int off,uint32_t v){ outl(0xCF8,0x80000000u|(b<<16)|(d<<11)|(f<<8)|(off&0xFC)); outl(0xCFC,v); }
const pci_dev_t *pci_find_id(uint16_t v,uint16_t d){ for(int i=0;i<ndev;i++) if(devs[i].vendor==v&&devs[i].device==d) return &devs[i]; return 0; }
const pci_dev_t *pci_find_class(uint8_t c,uint8_t s){ for(int i=0;i<ndev;i++) if(devs[i].cls==c&&devs[i].sub==s) return &devs[i]; return 0; }
void pci_init(void){
    ndev=0;
    for(int b=0;b<256 && ndev<64;b++) for(int d=0;d<32;d++){
        uint32_t id=rd(b,d,0,0); if((id&0xFFFF)==0xFFFF) continue;
        int nf = (rd(b,d,0,0x0C)>>16)&0x80 ? 8 : 1;
        for(int f=0;f<nf && ndev<64;f++){
            id=rd(b,d,f,0); if((id&0xFFFF)==0xFFFF) continue;
            uint32_t cl=rd(b,d,f,8);
            devs[ndev++]=(pci_dev_t){b,d,f,id&0xFFFF,id>>16,cl>>24,(cl>>16)&0xFF,(cl>>8)&0xFF};
        }
    }
    kprintf("[pci] %d cihaz bulundu\n",ndev);
    for(int i=0;i<ndev;i++) kprintf("[pci] %02x:%02x.%x %04x:%04x %s\n",devs[i].bus,devs[i].dev,devs[i].fn,devs[i].vendor,devs[i].device,pci_class_name(devs[i].cls,devs[i].sub));
}
int pci_count(void){ return ndev; }
const pci_dev_t *pci_get(int i){ return (i>=0&&i<ndev)?&devs[i]:0; }
const char *pci_class_name(uint8_t c,uint8_t s){
    switch(c){
    case 0x01: return s==0x06?"SATA controller (AHCI)":s==0x08?"NVMe controller":s==0x01?"IDE controller":"Storage controller";
    case 0x02: return "Ethernet controller";
    case 0x03: return "Display controller";
    case 0x04: return s==0x03?"Audio device":"Multimedia device";
    case 0x05: return "Memory controller";
    case 0x06: return s==0?"Host bridge":s==1?"ISA/LPC bridge":s==4?"PCI bridge":"Bridge";
    case 0x07: return "Communication controller";
    case 0x08: return "System peripheral";
    case 0x0C: return s==0x03?"USB controller":s==0x05?"SMBus":"Serial bus";
    case 0x0D: return "Wireless controller";
    default: return "Other device"; }
}
const char *pci_vendor_name(uint16_t v){
    switch(v){ case 0x8086:return "Intel"; case 0x1234:return "QEMU/Bochs"; case 0x1022:return "AMD"; case 0x1002:return "AMD/ATI";
    case 0x10DE:return "NVIDIA"; case 0x10EC:return "Realtek"; case 0x80EE:return "VirtualBox"; case 0x15AD:return "VMware";
    case 0x1AF4:return "Red Hat (virtio)"; case 0x14E4:return "Broadcom"; case 0x168C:return "Qualcomm Atheros"; default:return "Unknown vendor"; }
}
const char *pci_device_name(uint16_t v,uint16_t d){
    if(v==0x8086) switch(d){ case 0x29C0:return "Q35 host bridge"; case 0x2918:return "ICH9 LPC bridge"; case 0x2922:return "ICH9 SATA (AHCI)";
        case 0x2930:return "ICH9 SMBus"; case 0x100E:return "82540EM (e1000)"; case 0x10D3:return "82574L (e1000e)"; case 0x1237:return "440FX host bridge";
        case 0x7000:return "PIIX3 ISA"; case 0x7010:return "PIIX3 IDE"; case 0x7113:return "PIIX4 ACPI"; case 0x2415:return "AC97 audio"; }
    if(v==0x1234 && d==0x1111) return "VGA";
    if(v==0x80EE && d==0xBEEF) return "VirtualBox graphics";
    return "";
}
/* Dürüst surucu durumu: yalnizca gercekten kullanilanlar */
const char *pci_driver(const pci_dev_t *d){
    if(d->cls==0x03) return "framebuffer";
    if(d->cls==0x02 && net_present()) return "e1000 (polling)";
    if(d->cls==0x01 && d->sub==0x06 && disk_count()) return "ahci (read-only)";
    return "none";
}
