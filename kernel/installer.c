#include "orbix.h"
/* ORBIX-Installer (yalniz UEFI): diske MBR + FAT32 ESP yazar; icine EFI/BOOT/BOOTX64.EFI (Limine), limine.conf ve cekirdegi koyar.
   Bos/yeni diskte BIOS ile acilis YOK. Mevcut veriler SILINIR (sadece 'install <disk> --yes' ile). */
extern const void *boot_kernel_image(size_t *n); extern const void *boot_efi_image(size_t *n);
#define PART0 2048u
#define RESV 32u
static uint32_t pstart, ptotal, fatsz, dstart, nextc; static int D; static uint32_t fat[65536];   /* 32 MiB'a kadar ESP icerigi */
static int wr(uint32_t lba,const void *b,uint32_t n){ return odisk_write(D,lba,n,b); }
static int zero_range(uint32_t lba,uint32_t n){ static uint8_t z[128*512]; memset(z,0,sizeof z); while(n){ uint32_t c=n>128?128:n; if(wr(lba,z,c)) return -1; lba+=c; n-=c; } return 0; }
static uint32_t alloc(uint32_t n){ uint32_t f=nextc; for(uint32_t i=0;i<n;i++){ fat[f+i]=(i+1==n)?0x0FFFFFFFu:f+i+1; } nextc+=n; return f; }
static uint32_t clba(uint32_t c){ return dstart+(c-2); }
static void sname(uint8_t *e,const char *n,uint8_t attr,uint32_t cl,uint32_t sz){
    memset(e,0,32); memset(e,' ',11); int i=0; for(;n[i]&&n[i]!='.'&&i<8;i++) e[i]=n[i]; if(n[i]=='.'){ const char *x=n+i+1; for(int k=0;x[k]&&k<3;k++) e[8+k]=x[k]; }
    e[11]=attr; uint16_t d=((2026-1980)<<9)|(12<<5)|20; e[16]=d; e[17]=d>>8; e[18]=d; e[19]=d>>8; e[24]=d; e[25]=d>>8;
    e[20]=cl>>16; e[21]=cl>>24; e[26]=cl; e[27]=cl>>8; e[28]=sz; e[29]=sz>>8; e[30]=sz>>16; e[31]=sz>>24; }
static int put_dir(uint32_t cl,uint8_t *ents,int n){ uint8_t b[512]; memset(b,0,512); memcpy(b,ents,n*32); return wr(clba(cl),b,1); }
static int put_file(const char *n,const void *d,size_t sz,uint32_t *cl_out){
    uint32_t secs=(sz+511)/512; uint32_t cl=alloc(secs?secs:1); *cl_out=cl; static uint8_t tmp[128*512]; uint32_t lba=clba(cl);
    for(uint32_t s=0;s<secs;s+=128){ uint32_t c=secs-s>128?128:secs-s; memset(tmp,0,c*512); size_t off=(size_t)s*512; size_t t=sz-off>c*512?c*512:sz-off; memcpy(tmp,(const uint8_t*)d+off,t); if(wr(lba+s,tmp,c)) return -1; }
    (void)n; return 0; }
static const char CONF[]="timeout: 3\ninterface_branding: ORBIX  -  Built from the ground up\nwallpaper_style: centered\nverbose: no\n\n/ORBIX (installed on disk)\n    protocol: limine\n    path: boot():/boot/kernel.elf\n    cmdline: mode=live installed=1\n    resolution: 1920x1080\n\n/ORBIX Safe Mode (no disk, USB or network drivers)\n    protocol: limine\n    path: boot():/boot/kernel.elf\n    cmdline: mode=live installed=1 safe\n    resolution: 1920x1080\n";
int install_to_disk(int d){
    const disk_t *k=disk_get(d); if(!k) return -1; if(k->sectors<40u*2048u) return -2; D=d;
    size_t ksz=0,esz=0; const void *kern=boot_kernel_image(&ksz), *efi=boot_efi_image(&esz); if(!kern||!ksz) return -3; if(!efi||!esz) return -4;
    pstart=PART0; ptotal=(k->sectors-PART0>262144u)?262144u:(uint32_t)(k->sectors-PART0);
    fatsz=(ptotal+2+127)/128; dstart=pstart+RESV+2*fatsz; memset(fat,0,sizeof fat); fat[0]=0x0FFFFFF8u; fat[1]=0x0FFFFFFFu; fat[2]=0x0FFFFFFFu; nextc=3;
    kprintf("[install] disk %d: ESP %u sectors, FAT %u sectors\n",d,ptotal,fatsz);
    /* MBR */
    uint8_t m[512]; memset(m,0,512); uint8_t *pe=m+0x1BE; pe[0]=0; pe[1]=0xFE; pe[2]=0xFF; pe[3]=0xFF; pe[4]=0xEF; pe[5]=0xFE; pe[6]=0xFF; pe[7]=0xFF;
    memcpy(pe+8,&pstart,4); memcpy(pe+12,&ptotal,4); m[510]=0x55; m[511]=0xAA; if(wr(0,m,1)) return -5;
    /* FAT tablolari ve ayrilmis alan sifirla */
    if(zero_range(pstart,RESV)||zero_range(pstart+RESV,2*fatsz)) return -5;
    /* dosyalar */
    uint32_t c_efi,c_efib,c_boot,c_k,c_e,c_conf; uint32_t cl_efi=alloc(1), cl_efib=alloc(1), cl_boot=alloc(1);
    if(ksz+esz>30u<<20) return -6;
    if(put_file("BOOTX64.EFI",efi,esz,&c_e)) return -6; if(put_file("KERNEL.ELF",kern,ksz,&c_k)) return -6; if(put_file("limine.conf",CONF,sizeof CONF-1,&c_conf)) return -6;
    (void)c_efi;(void)c_efib;(void)c_boot;
    uint8_t e[8*32]; int n;
    n=0; sname(e+32*n++,".",0x10,cl_efi,0); sname(e+32*n++,"..",0x10,0,0); sname(e+32*n++,"BOOT",0x10,cl_efib,0); if(put_dir(cl_efi,e,n)) return -6;
    n=0; sname(e+32*n++,".",0x10,cl_efib,0); sname(e+32*n++,"..",0x10,cl_efi,0); sname(e+32*n++,"BOOTX64.EFI",0x20,c_e,esz); if(put_dir(cl_efib,e,n)) return -6;
    n=0; sname(e+32*n++,".",0x10,cl_boot,0); sname(e+32*n++,"..",0x10,0,0); sname(e+32*n++,"KERNEL.ELF",0x20,c_k,ksz); if(put_dir(cl_boot,e,n)) return -6;
    /* kok dizin: EFI, BOOT, limine.conf (LFN) */
    uint8_t r[6*32]; n=0; sname(r+32*n++,"EFI",0x10,cl_efi,0); sname(r+32*n++,"BOOT",0x10,cl_boot,0);
    uint8_t *l=r+32*n++; memset(l,0,32); l[0]=0x41; l[11]=0x0F; const char *ln="limine.conf"; uint16_t u[13]; for(int i=0;i<13;i++) u[i]=i<11?(uint16_t)ln[i]:(i==11?0:0xFFFF);
    static const int pos[13]={1,3,5,7,9,14,16,18,20,22,24,28,30}; for(int i=0;i<13;i++){ l[pos[i]]=u[i]; l[pos[i]+1]=u[i]>>8; }
    uint8_t *s=r+32*n++; sname(s,"LIMINE~1.CON",0x20,c_conf,sizeof CONF-1); uint8_t sum=0; for(int i=0;i<11;i++) sum=((sum&1)?0x80:0)+(sum>>1)+s[i]; l[13]=sum;
    if(put_dir(2,r,n)) return -6;
    /* FAT tablolari */
    for(uint32_t o=0,tot=nextc/128+1;o<tot;o+=128){ uint32_t cnt=tot-o>128?128:tot-o; if(wr(pstart+RESV+o,&fat[o*128],cnt)||wr(pstart+RESV+fatsz+o,&fat[o*128],cnt)) return -7; }
    /* boot sektoru + FSInfo */
    uint8_t b[512]; memset(b,0,512); b[0]=0xEB;b[1]=0x58;b[2]=0x90; memcpy(b+3,"ORBIX   ",8); b[11]=0; b[12]=2; b[13]=1; b[14]=RESV; b[16]=2; b[21]=0xF8; b[24]=63; b[26]=255;
    memcpy(b+28,&pstart,4); memcpy(b+32,&ptotal,4); memcpy(b+36,&fatsz,4); b[44]=2; b[48]=1; b[50]=6; b[64]=0x80; b[66]=0x29; b[67]=0x4F;b[68]=0x52;b[69]=0x42;b[70]=0x49;
    memcpy(b+71,"ORBIX ESP  ",11); memcpy(b+82,"FAT32   ",8); b[510]=0x55; b[511]=0xAA;
    uint8_t f[512]; memset(f,0,512); f[0]=0x52;f[1]=0x52;f[2]=0x61;f[3]=0x41; f[484]=0x72;f[485]=0x72;f[486]=0x41;f[487]=0x61; uint32_t fr=ptotal-RESV-2*fatsz-nextc; memcpy(f+488,&fr,4); memcpy(f+492,&nextc,4); f[510]=0x55;f[511]=0xAA;
    if(wr(pstart,b,1)||wr(pstart+1,f,1)||wr(pstart+6,b,1)||wr(pstart+7,f,1)) return -7;
    kprintf("[install] done: disk %d bootable via UEFI\n",d); return 0;
}
