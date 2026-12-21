#include "orbix.h"
/* FAT12/16/32 salt-okunur surucu (MBR ilk FAT bolumu veya bolumsuz disk). Uzun dosya adlari (LFN) desteklenir. Yazma YOK. Format: Microsoft FAT genel belirtimi. */
static int fdisk=-1; static uint64_t plba, fat_lba, root_lba, data_lba; static uint32_t spc,fatsz,rootclus,nclusters,rootsecs; static int ftype; /* 12/16/32 */
static uint8_t sec[512], fsec[512]; static uint64_t fsec_lba=~0ull;
static int rd(uint64_t lba,void *b){ return disk_read(fdisk,lba,1,b); }
static uint32_t U16(const uint8_t *p){ return p[0]|(p[1]<<8); } static uint32_t U32(const uint8_t *p){ return p[0]|(p[1]<<8)|(p[2]<<16)|((uint32_t)p[3]<<24); }
int fat_mount(int disk){ fdisk=-1; if(disk<0||disk>=disk_count()) return -1; fdisk=disk; if(rd(0,sec)) { fdisk=-1; return -2; }
    plba=0; bool bpb=(sec[0]==0xEB||sec[0]==0xE9)&&U16(sec+11)==512&&sec[13];
    if(!bpb){ if(U16(sec+510)!=0xAA55){ fdisk=-1; return -3; } int found=0; for(int i=0;i<4;i++){ const uint8_t *e=sec+446+i*16; uint8_t t=e[4]; if(t==1||t==4||t==6||t==0xB||t==0xC||t==0xE){ plba=U32(e+8); found=1; break; } } if(!found){ fdisk=-1; return -4; }
        if(rd(plba,sec)||U16(sec+11)!=512){ fdisk=-1; return -5; } }
    spc=sec[13]; uint32_t rsv=U16(sec+14), nf=sec[16], rents=U16(sec+17), tot=U16(sec+19)?U16(sec+19):U32(sec+32); fatsz=U16(sec+22)?U16(sec+22):U32(sec+36); rootclus=U32(sec+44);
    if(!spc||!nf||!fatsz){ fdisk=-1; return -6; } rootsecs=(rents*32+511)/512; uint32_t dsec=tot-(rsv+nf*fatsz+rootsecs); nclusters=dsec/spc; ftype=nclusters<4085?12:nclusters<65525?16:32;
    fat_lba=plba+rsv; root_lba=fat_lba+nf*fatsz; data_lba=root_lba+rootsecs; fsec_lba=~0ull;
    kprintf("[fat] mounted disk %d: FAT%d, %u clusters of %u sectors\n",disk,ftype,nclusters,spc); return ftype; }
static uint32_t fat_next(uint32_t c){ uint32_t off=ftype==12?c+c/2:ftype==16?c*2:c*4; uint64_t l=fat_lba+off/512; if(l!=fsec_lba){ if(rd(l,fsec)) return 0x0FFFFFFF; fsec_lba=l; } uint32_t o=off%512; uint32_t v;
    if(ftype==12){ uint8_t b1=fsec[o], b2; if(o==511){ uint8_t t[512]; if(rd(l+1,t)) return 0x0FFFFFFF; b2=t[0]; } else b2=fsec[o+1]; v=b1|(b2<<8); v=(c&1)?v>>4:v&0xFFF; return v>=0xFF8?0x0FFFFFFF:v; }
    if(ftype==16){ v=U16(fsec+o); return v>=0xFFF8?0x0FFFFFFF:v; } v=U32(fsec+o)&0x0FFFFFFF; return v>=0x0FFFFFF8?0x0FFFFFFF:v; }
static uint64_t clus_lba(uint32_t c){ return data_lba+(uint64_t)(c-2)*spc; }
typedef struct { char name[64]; uint32_t start,size; bool dir; } fent_t;
/* dizini gez: cb(ent) 0 dondururse devam; start==0 -> kok (FAT12/16) */
static int walk(uint32_t start,int (*cb)(fent_t*,void*),void *u){
    char lfn[64]; int lfnlen=0; uint8_t b[512]; uint32_t clus=start?start:(ftype==32?rootclus:0); uint32_t nsec=clus?spc:rootsecs; uint64_t lba=clus?clus_lba(clus):root_lba;
    for(;;){ for(uint32_t s=0;s<nsec;s++){ if(rd(lba+s,b)) return -1;
            for(int i=0;i<16;i++){ const uint8_t *e=b+i*32; if(e[0]==0) return 0; if(e[0]==0xE5){ lfnlen=0; continue; }
                if(e[11]==0x0F){ int seq=e[0]&0x1F; if(e[0]&0x40){ memset(lfn,0,sizeof lfn); lfnlen=0; } int base=(seq-1)*13; static const int po[13]={1,3,5,7,9,14,16,18,20,22,24,28,30};
                    for(int k=0;k<13&&base+k<62;k++){ uint8_t ch=e[po[k]]; if(U16(e+po[k])==0xFFFF||U16(e+po[k])==0) { if(base+k>lfnlen) {} break; } lfn[base+k]=ch>=32&&ch<127?ch:'?'; if(base+k+1>lfnlen) lfnlen=base+k+1; } continue; }
                if(e[11]&8){ lfnlen=0; continue; }
                fent_t f; memset(&f,0,sizeof f); if(lfnlen){ memcpy(f.name,lfn,lfnlen<63?lfnlen:63); } else { int n=0; for(int k=0;k<8&&e[k]!=' ';k++) f.name[n++]=(e[0]==5&&k==0)?0xE5:(e[12]&8&&e[k]>='A'&&e[k]<='Z'?e[k]+32:e[k]); if(e[8]!=' '){ f.name[n++]='.'; for(int k=8;k<11&&e[k]!=' ';k++) f.name[n++]=(e[12]&16&&e[k]>='A'&&e[k]<='Z')?e[k]+32:e[k]; } f.name[n]=0; }
                lfnlen=0; f.start=(U16(e+20)<<16)|U16(e+26); f.size=U32(e+28); f.dir=e[11]&0x10; if(!strcmp(f.name,".")||!strcmp(f.name,"..")) continue; int r=cb(&f,u); if(r) return r; } }
        if(!clus) return 0; clus=fat_next(clus); if(clus<2||clus>=0x0FFFFFF8) return 0; lba=clus_lba(clus); nsec=spc; } }
static int ci(const char *a,const char *b){ for(;*a&&*b;a++,b++){ char x=*a,y=*b; if(x>='A'&&x<='Z') x+=32; if(y>='A'&&y<='Z') y+=32; if(x!=y) return 1; } return *a!=*b; }
typedef struct { const char *want; fent_t out; bool ok; } look_t;
static int look_cb(fent_t *f,void *u){ look_t *l=u; if(!ci(f->name,l->want)){ l->out=*f; l->ok=true; return 1; } return 0; }
/* yol -> girdi; "" veya "/" = kok */
static bool resolve(const char *path,fent_t *out){ memset(out,0,sizeof *out); out->dir=true; out->start=0; char part[64]; const char *p=path;
    while(*p=='/') p++; while(*p){ int n=0; while(*p&&*p!='/'&&n<63) part[n++]=*p++; part[n]=0; while(*p=='/') p++; look_t l={part,{{0}},false}; if(!out->dir) return false; walk(out->start,look_cb,&l); if(!l.ok) return false; *out=l.out; if(ftype==32&&out->dir&&out->start==0) out->start=0; }
    return true; }
static int ls_cb(fent_t *f,void *u){ ((void(*)(const char*,bool,uint32_t))u)(f->name,f->dir,f->size); return 0; }
int fat_ls(const char *path,void (*emit)(const char *name,bool dir,uint32_t size)){ if(fdisk<0) return -1; fent_t d; if(!resolve(path,&d)||!d.dir) return -2; walk(d.start,ls_cb,(void*)emit); return 0; }
int fat_read(const char *path,uint8_t **buf,uint32_t *size){ if(fdisk<0) return -1; fent_t f; if(!resolve(path,&f)||f.dir) return -2; if(f.size>(1u<<20)) return -3; uint8_t *m=kmalloc(f.size?f.size:1); if(!m) return -4;
    uint32_t got=0,c=f.start; uint8_t b[512]; while(got<f.size&&c>=2&&c<0x0FFFFFF8){ for(uint32_t s=0;s<spc&&got<f.size;s++){ if(rd(clus_lba(c)+s,b)){ kfree(m); return -5; } uint32_t n=f.size-got<512?f.size-got:512; memcpy(m+got,b,n); got+=n; } c=fat_next(c); }
    *buf=m; *size=got; return 0; }
int fat_mounted_disk(void){ return fdisk; }
