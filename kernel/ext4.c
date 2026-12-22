#include "orbix.h"
/* ext2/ext3/ext4 SALT-OKUNUR surucu (MBR/GPT bolumu veya bolumsuz disk). extent + dolayli blok, 64bit, dogrusal dizin okuma (htree uyumlu).
   Gunluk (journal) oynatilmaz: temiz kapatilmamis birimde en son degisiklikler gorunmeyebilir. Sifreleme/inline_data yok. */
static int edisk=-1; static uint64_t base; static uint32_t bs,ipg,isz,dsz,first,ngroups,ninodes; static uint8_t *bb;
static uint32_t R16(const uint8_t *p){ return p[0]|(p[1]<<8); } static uint32_t R32(const uint8_t *p){ return R16(p)|(R16(p+2)<<16); }
static int rdsec(uint64_t lba,void *buf,uint32_t n){ return odisk_read(edisk,lba,n,buf); }
static int rdblk(uint64_t b,void *buf){ return rdsec(base+b*(bs/512),buf,bs/512); }
static int try_at(uint64_t lba){ uint8_t s[1024]; if(rdsec(lba+2,s,2)||R16(s+56)!=0xEF53) return -1; uint32_t log=R32(s+24); if(log>2) return -2;
    bs=1024u<<log; base=lba; first=R32(s+20); ipg=R32(s+40); ninodes=R32(s); uint32_t inc=R32(s+96); if(inc&(0x8000|0x10000)) return -3; /* inline_data, encrypt */
    isz=R32(s+76)>=1?R16(s+88):128; dsz=(inc&0x80)?R16(s+254):32; uint32_t bpg=R32(s+32); if(!ipg||!bpg||isz<128||isz>bs||dsz<32) return -4; ngroups=(R32(s+4)-first+bpg-1)/bpg; return 0; }
int ext4_mount(int disk){ edisk=-1; if(disk<0||disk>=disk_count()) return -1; edisk=disk; if(!bb) bb=kmalloc(4096*5); if(!bb) return -5;
    int r=try_at(0); if(r==-1){ uint8_t m[512]; if(!rdsec(0,m,1)&&R16(m+510)==0xAA55){
            if(m[446+4]==0xEE){ uint8_t h[512]; if(!rdsec(1,h,1)&&!memcmp(h,"EFI PART",8)){ uint64_t el=R32(h+72); uint32_t ne=R32(h+80),es=R32(h+84); uint8_t e[512]; for(uint32_t i=0;i<ne&&i<128&&r&&es>=128&&es<=512;i++){ uint32_t per=512/es; if(i%per==0&&rdsec(el+i/per,e,1)) break; const uint8_t *p=e+(i%per)*es; if(R32(p+32)) r=try_at((uint64_t)R32(p+32)|((uint64_t)R32(p+36)<<32)); } } }
            else for(int i=0;i<4&&r;i++){ const uint8_t *e=m+446+i*16; if(e[4]==0x83) r=try_at(R32(e+8)); } } }
    if(r){ edisk=-1; return r; } kprintf("[ext4] mounted disk %d: block %u, %u inodes\n",disk,bs,ninodes); return 0; }
int ext4_mounted(void){ return edisk>=0; }
static int rd_inode(uint32_t ino,uint8_t *out){ if(!ino||ino>ninodes) return -1; uint32_t g=(ino-1)/ipg, idx=(ino-1)%ipg; if(g>=ngroups) return -1;
    uint64_t gd=(uint64_t)g*dsz; if(rdblk(first+1+gd/bs,bb)) return -1; const uint8_t *d=bb+gd%bs; uint64_t it=R32(d+8); if(dsz>=64) it|=(uint64_t)R32(d+40)<<32;
    uint64_t off=(uint64_t)idx*isz; if(rdblk(it+off/bs,bb)) return -1; memcpy(out,bb+off%bs,128); return 0; }
/* dosya blogu -> disk blogu (0 = delik); <0 hata */
static int64_t bmap(const uint8_t *in,uint32_t lb){
    if(R32(in+32)&0x80000){ const uint8_t *h=in+40; uint8_t *t=bb+4096; for(int depth=0;depth<6;depth++){ if(R16(h)!=0xF30A) return -1; int n=R16(h+2), d=R16(h+6); const uint8_t *e=h+12;
                if(!d){ for(int i=0;i<n;i++,e+=12){ uint32_t s=R32(e), len=R16(e+4); bool un=len>32768; if(un) len-=32768; if(lb>=s&&lb<s+len) return un?0:(int64_t)((((uint64_t)R16(e+6)<<32)|R32(e+8))+(lb-s)); } return 0; }
                const uint8_t *pick=0; for(int i=0;i<n;i++,e+=12) if(R32(e)<=lb) pick=e; if(!pick) return 0; if(rdblk(((uint64_t)R16(pick+8)<<32)|R32(pick+4),t)) return -1; h=t; } return -1; }
    uint32_t pp=bs/4; if(lb<12) return R32(in+40+lb*4); lb-=12; int lv=1; uint64_t span=pp; while(lv<3&&lb>=span){ lb-=span; span*=pp; lv++; } if(lb>=span) return -1;
    uint32_t b=R32(in+40+(11+lv)*4); uint8_t *t=bb+8192; while(lv--){ if(!b) return 0; if(rdblk(b,t)) return -1; span/=pp; b=R32(t+(lb/span)*4); lb%=span; } return b; }
typedef int (*dcb)(uint32_t ino,uint8_t type,const char *name,void *u);
static int walk(uint32_t ino,dcb cb,void *u){ uint8_t in[128]; if(rd_inode(ino,in)||(R16(in)&0xF000)!=0x4000) return -2; uint32_t sz=R32(in+4); uint8_t *blk=kmalloc(bs); if(!blk) return -4; int r=0;
    for(uint32_t lb=0;lb<sz/bs&&!r;lb++){ int64_t p=bmap(in,lb); if(p<=0) continue; if(rdblk(p,blk)){ r=-3; break; }
        for(uint32_t o=0;o+8<=bs&&!r;){ uint32_t i=R32(blk+o), rl=R16(blk+o+4); uint8_t nl=blk[o+6]; if(rl<8||o+rl>bs||(uint32_t)nl+8>rl) break; if(i&&nl){ char nm[256]; memcpy(nm,blk+o+8,nl); nm[nl]=0; r=cb(i,blk[o+7],nm,u); } o+=rl; } }
    kfree(blk); return r; }
typedef struct { const char *want; uint32_t ino; } look_t;
static int look_cb(uint32_t i,uint8_t t,const char *n,void *u){ look_t *l=u; if(!strcmp(n,l->want)){ l->ino=i; return 1; } return 0; }
static uint32_t resolve(const char *path){ uint32_t ino=2; char part[256]; while(*path=='/') path++; while(*path){ int n=0; while(*path&&*path!='/'&&n<255) part[n++]=*path++; part[n]=0; while(*path=='/') path++; look_t l={part,0}; if(walk(ino,look_cb,&l)<0||!l.ino) return 0; ino=l.ino; } return ino; }
typedef struct { void (*emit)(const char*,bool,uint32_t); } ls_t;
static int ls_cb(uint32_t i,uint8_t t,const char *n,void *u){ if(!strcmp(n,".")||!strcmp(n,"..")) return 0; uint8_t in[128]; uint32_t sz=0; bool dir=t==2; if(!rd_inode(i,in)){ sz=R32(in+4); dir=(R16(in)&0xF000)==0x4000; } ((ls_t*)u)->emit(n,dir,sz); return 0; }
int ext4_ls(const char *path,void (*emit)(const char *name,bool dir,uint32_t size)){ if(edisk<0) return -1; uint32_t i=resolve(path); if(!i) return -2; ls_t l={emit}; return walk(i,ls_cb,&l)<0?-2:0; }
/* en cok 1 MiB; tampon kmalloc (cagiran birakir). Sembolik baglanti izlenmez. */
int ext4_read(const char *path,uint8_t **buf,uint32_t *size){ if(edisk<0) return -1; uint32_t i=resolve(path); uint8_t in[128]; if(!i||rd_inode(i,in)||(R16(in)&0xF000)!=0x8000) return -2; uint32_t sz=R32(in+4); if(R32(in+108)||sz>FS_MAXFILE) return -3;
    uint8_t *m=kmalloc(sz?sz:1), *blk=kmalloc(bs); if(!m||!blk){ if(m) kfree(m); if(blk) kfree(blk); return -4; }
    for(uint32_t o=0;o<sz;o+=bs){ int64_t p=bmap(in,o/bs); uint32_t c=sz-o<bs?sz-o:bs; if(p<0||(p&&rdblk(p,blk))){ kfree(m); kfree(blk); return -5; } if(p) memcpy(m+o,blk,c); else memset(m+o,0,c); }
    kfree(blk); *buf=m; *size=sz; return 0; }
