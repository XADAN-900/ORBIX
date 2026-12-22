#include "orbix.h"
/* NTFS SALT-OKUNUR surucu (ORBIX icin sifirdan; GPL kod kullanilmadi). MFT + fixup, resident/non-resident (runlist) veri, dizin indeksleri.
   YOK: yazma, sikistirilmis/sifreli dosya, $ATTRIBUTE_LIST (asiri parcalanmis dosya), alternatif akislar. Temiz kapatilmamis birimde gunluk oynatilmaz. */
static int ndisk=-1; static uint64_t base,mftsize; static uint32_t spc,csz,rsz,isz; static uint8_t mftrun[1024]; static uint32_t mftrunlen;
static uint16_t R16(const uint8_t *p){ return p[0]|(p[1]<<8); } static uint32_t R32(const uint8_t *p){ return R16(p)|((uint32_t)R16(p+2)<<16); } static uint64_t R64(const uint8_t *p){ return R32(p)|((uint64_t)R32(p+4)<<32); }
static int rdsec(uint64_t lba,void *b,uint32_t n){ return odisk_read(ndisk,lba,n,b); }

/* runlist'ten bayt araligi oku (512 katlari). 0 basarili */
static int run_read(const uint8_t *r,uint32_t rl,uint64_t off,uint8_t *out,uint64_t len){
    uint64_t vcn=0; int64_t lcn=0; uint32_t i=0;
    while(len&&i<rl&&r[i]){ int ln=r[i]&15, on=r[i]>>4; i++; if(!ln||ln>8||on>8||i+ln+on>rl) return -1; uint64_t n=0; int64_t d=0;
        for(int k=0;k<ln;k++) n|=(uint64_t)r[i++]<<(8*k); for(int k=0;k<on;k++) d|=(int64_t)((uint64_t)r[i++]<<(8*k)); if(on&&on<8&&(d&(1ll<<(on*8-1)))) d|=-(1ll<<(on*8)); lcn+=d;
        uint64_t s=vcn*csz, e=(vcn+n)*csz; vcn+=n;
        while(len&&off>=s&&off<e){ uint64_t c=e-off<len?e-off:len; if(c>65536) c=65536;
            if(!on) memset(out,0,c); else if(rdsec(base+((uint64_t)lcn*csz+(off-s))/512,out,(uint32_t)(c/512))) return -1;
            out+=c; off+=c; len-=c; } }
    return len?-1:0; }
static int fixup(uint8_t *rec,uint32_t size,const char *magic){ if(memcmp(rec,magic,4)) return -1; uint32_t uo=R16(rec+4), un=R16(rec+6); if(!un||(un-1)*512>size||uo+un*2>size) return -1;
    for(uint32_t i=1;i<un;i++){ uint8_t *e=rec+i*512-2; if(R16(e)!=R16(rec+uo)) return -1; e[0]=rec[uo+i*2]; e[1]=rec[uo+i*2+1]; } return 0; }
static int rd_rec(uint64_t n,uint8_t *rec){ if((n+1)*rsz>mftsize) return -1; if(run_read(mftrun,mftrunlen,n*rsz,rec,rsz)) return -1; return fixup(rec,rsz,"FILE"); }
/* kayitta oznitelik ara; named: adli ($I30) mi */
static const uint8_t *attr(const uint8_t *rec,uint32_t type,bool named){
    uint32_t o=R16(rec+20); while(o+24<=rsz){ const uint8_t *a=rec+o; uint32_t t=R32(a), l=R32(a+4); if(t==0xFFFFFFFF||l<24||l>rsz-o) break; if(t==type&&(a[9]!=0)==named) return a; o+=l; } return 0; }
/* oznitelik icerigini kmalloc tamponuna al */
static int attr_data(const uint8_t *a,uint8_t **out,uint32_t *size,uint32_t max){
    uint32_t al=R32(a+4); if(!a[8]){ uint32_t l=R32(a+16), o=R16(a+20); if(o>al||l>al-o||l>max) return -2; uint8_t *m=kmalloc(l?l:1); if(!m) return -4; memcpy(m,a+o,l); *out=m; *size=l; return 0; }
    if(R16(a+12)&0x40FF) return -3; /* sikistirilmis/sifreli */
    uint64_t real=R64(a+48), init=R64(a+56); uint32_t ro=R16(a+32); if(real>max||ro>=al) return -2; uint64_t full=(real+csz-1)/csz*csz;
    uint8_t *m=kmalloc(full?full:1); if(!m) return -4; if(full&&run_read(a+ro,al-ro,0,m,full)){ kfree(m); return -5; } if(init<real) memset(m+init,0,real-init); *out=m; *size=(uint32_t)real; return 0; }

static int try_at(uint64_t lba){
    uint8_t s[512]; if(rdsec(lba,s,1)||memcmp(s+3,"NTFS    ",8)) return -1; if(R16(s+11)!=512) return -2; spc=s[13]>128?1u<<(256-s[13]):s[13]; if(!spc||spc>128) return -2; csz=spc*512;
    int8_t cr=(int8_t)s[64], ci=(int8_t)s[68]; rsz=cr<0?1u<<-cr:(uint32_t)cr*csz; isz=ci<0?1u<<-ci:(uint32_t)ci*csz; if(rsz<512||rsz>4096||isz<512||isz>65536) return -2;
    base=lba; uint8_t *rec=kmalloc(rsz); if(!rec) return -4; int r=-3;
    if(!rdsec(base+R64(s+48)*spc,rec,rsz/512)&&!fixup(rec,rsz,"FILE")){ const uint8_t *a=attr(rec,0x80,false);
        if(a&&a[8]){ uint32_t al=R32(a+4), ro=R16(a+32); if(ro<al&&al-ro<=sizeof mftrun){ mftrunlen=al-ro; memcpy(mftrun,a+ro,mftrunlen); mftsize=R64(a+48); r=0; } } }
    kfree(rec); return r; }
int ntfs_mount(int disk){ ndisk=-1; if(disk<0||disk>=disk_count()) return -1; ndisk=disk;
    int r=try_at(0); if(r==-1){ uint8_t m[512]; if(!rdsec(0,m,1)&&R16(m+510)==0xAA55){
            if(m[446+4]==0xEE){ uint8_t h[512]; if(!rdsec(1,h,1)&&!memcmp(h,"EFI PART",8)){ uint64_t el=R64(h+72); uint32_t ne=R32(h+80),es=R32(h+84); uint8_t e[512]; for(uint32_t i=0;i<ne&&i<128&&r&&es>=128&&es<=512;i++){ if(rdsec(el+i*es/512,e,1)) break; uint64_t st=R64(e+i*es%512+32); if(st) r=try_at(st); } } }
            else for(int i=0;i<4&&r;i++){ const uint8_t *e=m+446+i*16; if(e[4]==0x07) r=try_at(R32(e+8)); } } }
    if(r){ ndisk=-1; return r; } kprintf("[ntfs] mounted disk %d: cluster %u, record %u\n",disk,csz,rsz); return 0; }
int ntfs_mounted(void){ return ndisk>=0; }

/* UTF-16 ad -> ascii (ascii disi '?') */
static void u16name(const uint8_t *p,int n,char *o){ for(int i=0;i<n;i++){ uint16_t c=R16(p+i*2); o[i]=(c>=32&&c<127)?(char)c:'?'; } o[n]=0; }
static bool ieq(const char *a,const char *b){ for(;*a&&*b;a++,b++){ char x=*a,y=*b; if(x>='A'&&x<='Z') x+=32; if(y>='A'&&y<='Z') y+=32; if(x!=y) return false; } return !*a&&!*b; }
typedef int (*ncb)(uint64_t rec,bool dir,uint64_t size,const char *name,void *u);
static int entries(const uint8_t *p,const uint8_t *end,ncb cb,void *u){
    while(p+16<=end){ uint16_t el=R16(p+8), kl=R16(p+10); uint32_t fl=R32(p+12); if(fl&2) break; if(el<16||p+el>end) break;
        if(kl>=66&&16+kl<=el){ const uint8_t *k=p+16; int nl=k[64], ns=k[65]; uint64_t rec=R64(p)&0xFFFFFFFFFFFFull;
            if(ns!=2&&66+nl*2<=kl&&rec>=24){ char nm[256]; u16name(k+66,nl,nm); int r=cb(rec,(R32(k+56)&0x10000000)!=0,R64(k+48),nm,u); if(r) return r; } }
        p+=el; }
    return 0; }
static int walk(uint64_t dirrec,ncb cb,void *u){
    uint8_t *rec=kmalloc(rsz); if(!rec) return -4; if(rd_rec(dirrec,rec)||!(R16(rec+22)&2)){ kfree(rec); return -2; }
    const uint8_t *a=attr(rec,0x90,true); int r=0; if(!a||a[8]){ kfree(rec); return -3; }
    const uint8_t *v=a+R16(a+20), *ve=v+R32(a+16); if(ve>a+R32(a+4)){ kfree(rec); return -3; }
    r=entries(v+16+R32(v+16),ve,cb,u);
    const uint8_t *ia=attr(rec,0xA0,true), *bm=attr(rec,0xB0,true);
    if(!r&&ia&&bm){ uint8_t *d=0,*map=0; uint32_t dn=0,mn=0; if(!attr_data(ia,&d,&dn,4u<<20)&&!attr_data(bm,&map,&mn,65536)){
            for(uint32_t i=0;(uint64_t)(i+1)*isz<=dn&&!r;i++){ if(i/8>=mn||!(map[i/8]&(1<<(i%8)))) continue; uint8_t *b=d+(size_t)i*isz; if(fixup(b,isz,"INDX")) continue; uint32_t first=R32(b+24), used=R32(b+28); if(used<=isz-24&&first<used) r=entries(b+24+first,b+24+used,cb,u); } }
        else r=-3; if(d) kfree(d); if(map) kfree(map); }
    else if(!r&&!ia&&attr(rec,0x20,false)) r=-3;
    kfree(rec); return r; }
typedef struct { const char *want; uint64_t rec; bool found; } look_t;
static int look_cb(uint64_t rec,bool dir,uint64_t size,const char *n,void *u){ (void)dir;(void)size; look_t *l=u; if(ieq(n,l->want)){ l->rec=rec; l->found=true; return 1; } return 0; }
static int resolve(const char *path,uint64_t *out){ uint64_t cur=5; char part[256]; while(*path=='/') path++; while(*path){ int n=0; while(*path&&*path!='/'&&n<255) part[n++]=*path++; part[n]=0; while(*path=='/') path++;
        look_t l={part,0,false}; if(walk(cur,look_cb,&l)<0||!l.found) return -1; cur=l.rec; } *out=cur; return 0; }
typedef struct { void (*emit)(const char*,bool,uint32_t); } ls_t;
static int ls_cb(uint64_t rec,bool dir,uint64_t size,const char *n,void *u){ (void)rec; ((ls_t*)u)->emit(n,dir,(uint32_t)size); return 0; }
int ntfs_ls(const char *path,void (*emit)(const char *name,bool dir,uint32_t size)){ if(ndisk<0) return -1; uint64_t r; if(resolve(path,&r)) return -2; ls_t l={emit}; return walk(r,ls_cb,&l)<0?-2:0; }
/* en cok FS_MAXFILE; tamponu cagiran birakir */
int ntfs_read(const char *path,uint8_t **buf,uint32_t *size){ if(ndisk<0) return -1; uint64_t n; if(resolve(path,&n)) return -2; uint8_t *rec=kmalloc(rsz); if(!rec) return -4;
    int r=-2; if(!rd_rec(n,rec)&&!(R16(rec+22)&2)){ const uint8_t *a=attr(rec,0x80,false); if(a) r=attr_data(a,buf,size,FS_MAXFILE); else r=-3; } kfree(rec); return r; }
