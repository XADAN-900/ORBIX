#include "orbix.h"
/* Kucuk ACPI: RSDP -> RSDT/XSDT -> FADT; DSDT'den _S5_ (SLP_TYP) ile gercek kapatma (PM1a/PM1b), FADT sifirlama yazmaci ile yeniden baslatma.
   AML yorumlayici YOK (batarya, sicaklik, uyku, guc dugmesi yok). QEMU'da test edildi; gercek donanimda denenmedi. */
static uint8_t *V(uint64_t p){ return (uint8_t*)(g_boot.hhdm+p); }
static uint8_t *M(uint64_t pa,uint64_t len){ vmm_map_mmio(pa,len); return V(pa); } /* HHDM'de BIOS/ACPI alanlari eslenmemis olabilir */
static uint8_t *MT(uint64_t pa){ uint8_t *h=M(pa,64); uint32_t l=h[4]|(h[5]<<8)|(h[6]<<16)|((uint32_t)h[7]<<24); if(l>64&&l<(8u<<20)) M(pa,l); return h; }
static uint32_t pm1a,pm1b,smi,acpi_en; static int slp_a=-1,slp_b=-1; static uint8_t rst_space,rst_val; static uint64_t rst_addr; static bool have_fadt,have_rst;
static uint32_t U32(const uint8_t *p){ return p[0]|(p[1]<<8)|(p[2]<<16)|((uint32_t)p[3]<<24); } static uint64_t U64(const uint8_t *p){ return U32(p)|((uint64_t)U32(p+4)<<32); }
static void parse_dsdt(uint64_t pa){ if(!pa) return; uint8_t *d=MT(pa); if(memcmp(d,"DSDT",4)) return; uint32_t len=U32(d+4); if(len>(8u<<20)) return;
    for(uint32_t i=36;i+16<len;i++){ if(!memcmp(d+i,"_S5_",4)&&d[i+4]==0x12){ const uint8_t *p=d+i+5; int pl=(p[0]>>6)&3; p+=1+pl; p++; /* NumElements */
            int v[2]; for(int k=0;k<2;k++){ if(*p==0x0A){ v[k]=p[1]; p+=2; } else { v[k]=*p; p++; } } slp_a=v[0]; slp_b=v[1]; return; } } }
void acpi_init(uint64_t rsdp){
    if(!rsdp) { kprintf("[acpi] no RSDP\n"); return; } uint64_t rp=rsdp>=g_boot.hhdm?rsdp-g_boot.hhdm:rsdp; uint8_t *r=M(rp,64); if(memcmp(r,"RSD PTR ",8)){ kprintf("[acpi] bad RSDP\n"); return; }
    int rev=r[15]; uint64_t xs=rev>=2?U64(r+24):0, rs=U32(r+16); uint8_t *t=MT(xs?xs:rs); if(memcmp(t,xs?"XSDT":"RSDT",4)){ kprintf("[acpi] bad root table\n"); return; }
    uint32_t len=U32(t+4); int es=xs?8:4; uint32_t n=(len-36)/es;
    for(uint32_t i=0;i<n;i++){ uint64_t pa=xs?U64(t+36+i*8):U32(t+36+i*4); uint8_t *h=MT(pa); if(memcmp(h,"FACP",4)) continue; uint32_t fl=U32(h+4);
        smi=U32(h+48); acpi_en=h[52]; pm1a=U32(h+64); pm1b=U32(h+68); uint64_t dsdt=U32(h+40); if(fl>=148){ uint64_t x=U64(h+140); if(x) dsdt=x; }
        if(fl>=129&&(U32(h+112)&(1u<<10))){ rst_space=h[116]; rst_addr=U64(h+120); rst_val=h[128]; have_rst=rst_space==1; }
        parse_dsdt(dsdt); have_fadt=true; break; }
    if(have_fadt) kprintf("[acpi] FADT: PM1a_CNT=%x SLP_TYP=%d/%d reset=%s\n",pm1a,slp_a,slp_b,have_rst?"yes":"no"); else kprintf("[acpi] no FADT\n"); }
bool acpi_poweroff(void){ if(!have_fadt||!pm1a||slp_a<0) return false; if(smi&&acpi_en&&!(inw((uint16_t)pm1a)&1)){ outb((uint16_t)smi,(uint8_t)acpi_en); for(volatile long i=0;i<3000000&&!(inw((uint16_t)pm1a)&1);i++); }
    kprintf("[acpi] power off via PM1a %x SLP_TYP=%d\n",pm1a,slp_a); outw((uint16_t)pm1a,(uint16_t)((slp_a<<10)|(1<<13))); if(pm1b) outw((uint16_t)pm1b,(uint16_t)((slp_b<<10)|(1<<13))); for(volatile long i=0;i<50000000;i++); return true; }
void acpi_reset(void){ if(have_rst){ kprintf("[acpi] reset via FADT register %lx\n",rst_addr); outb((uint16_t)rst_addr,rst_val); for(volatile long i=0;i<50000000;i++); } }
