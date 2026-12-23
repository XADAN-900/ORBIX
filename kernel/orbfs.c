#include "orbix.h"
/* ORBFS v1: sektor 0 = superblock, 1..8 = dizin (64 giris), 16.. = veri (artan tahsis).
   Sinirlar: duz isim alani, dosya <= 1 MiB, silinen alan geri kazanilmaz, journal yok. Yazma sirasi: veri, dizin, superblock. */
#define DATA0 16
typedef struct { char magic[8]; uint32_t version, count; uint64_t next; uint8_t pad[488]; } sb_t;
static int dk=-1; static sb_t sb; static orbfs_ent_t dir[ORBFS_MAXF]; static bool mounted;
bool orbfs_mounted(void){ return mounted; }
static int flush_meta(void){ if(odisk_write(dk,1,8,dir)) return -1; return odisk_write(dk,0,1,&sb); }
int orbfs_format(int d){ const disk_t *k=disk_get(d); if(!k||k->sectors<64) return -1; { uint8_t m[512]; if(odisk_read(d,0,1,m)) return -1; if(m[510]==0x55&&m[511]==0xAA) return -8; } dk=d;
    memset(&sb,0,sizeof sb); memcpy(sb.magic,"ORBFS001",8); sb.version=1; sb.next=DATA0; memset(dir,0,sizeof dir);
    mounted=true; if(flush_meta()){ mounted=false; return -2; } kprintf("[orbfs] formatted disk %d\n",d); return 0; }
int orbfs_mount(int d){ uint8_t b[512]; if(odisk_read(d,0,1,b)) return -1; memcpy(&sb,b,512);
    if(memcmp(sb.magic,"ORBFS001",8)) return -2; if(odisk_read(d,1,8,dir)) return -1; dk=d; mounted=true; kprintf("[orbfs] mounted disk %d, %u files\n",d,sb.count); return 0; }
const orbfs_ent_t *orbfs_entry(int i){ int k=0; for(int j=0;j<ORBFS_MAXF;j++) if(dir[j].name[0]){ if(k++==i) return &dir[j]; } return 0; }
uint64_t orbfs_free_sectors(void){ if(!mounted) return 0; uint64_t t=disk_get(dk)->sectors; return t>sb.next?t-sb.next:0; }
static int find(const char *n){ for(int j=0;j<ORBFS_MAXF;j++) if(dir[j].name[0]&&!strcmp(dir[j].name,n)) return j; return -1; }
int orbfs_remove(const char *n){ if(!mounted) return -1; int j=find(n); if(j<0) return -2; dir[j].name[0]=0; sb.count--; return flush_meta(); }
int orbfs_save(const char *n,const void *d,size_t sz){ if(!mounted) return -1; if(!n[0]||strlen(n)>=32||sz>(1u<<20)) return -3;
    uint32_t secs=(sz+511)/512; if(!secs) secs=1; if(orbfs_free_sectors()<secs) return -4;
    int old=find(n); int slot=-1; for(int j=0;j<ORBFS_MAXF;j++) if(!dir[j].name[0]){ slot=j; break; } if(slot<0&&old>=0) slot=old; if(slot<0) return -5;
    uint8_t *tmp=kmalloc(128*512); if(!tmp) return -6; uint64_t lba=sb.next;
    for(uint32_t s=0;s<secs;s+=128){ uint32_t c=secs-s>128?128:secs-s; memset(tmp,0,c*512); size_t off=(size_t)s*512; if(off<sz) memcpy(tmp,(const uint8_t*)d+off,sz-off>c*512?c*512:sz-off);
        if(odisk_write(dk,lba+s,c,tmp)){ kfree(tmp); return -7; } }
    kfree(tmp); if(old>=0&&old!=slot){ dir[old].name[0]=0; sb.count--; }
    if(!dir[slot].name[0]) sb.count++; memset(&dir[slot],0,sizeof dir[slot]); strncpy(dir[slot].name,n,31); dir[slot].start=lba; dir[slot].size=sz; sb.next=lba+secs;
    return flush_meta(); }
int orbfs_load(const char *n,void *buf,size_t cap,size_t *out){ if(!mounted) return -1; int j=find(n); if(j<0) return -2; if(dir[j].size>cap) return -3;
    uint32_t secs=(dir[j].size+511)/512; uint8_t *tmp=kmalloc(128*512); if(!tmp) return -6;
    for(uint32_t s=0;s<secs;s+=128){ uint32_t c=secs-s>128?128:secs-s; if(odisk_read(dk,dir[j].start+s,c,tmp)){ kfree(tmp); return -7; }
        size_t off=(size_t)s*512; size_t take=dir[j].size-off>c*512?c*512:dir[j].size-off; memcpy((uint8_t*)buf+off,tmp,take); }
    kfree(tmp); *out=dir[j].size; return 0; }
/* /home <-> ORBFS: acilista diskteki dosyalari /home'a yukler; 'sync' degisenleri geri yazar. */
int orbfs_restore_home(void){
    if(!disk_count()||orbfs_mount(0)) return 0; int home=fs_lookup("/home",0); if(home<0) return 0; int n=0; const orbfs_ent_t *e; uint8_t *b=kmalloc(1<<20); if(!b) return 0;
    for(int i=0;(e=orbfs_entry(i));i++){ size_t sz; if(orbfs_load(e->name,b,1<<20,&sz)) continue; char p[48]; ksnprintf(p,sizeof p,"/home/%s",e->name);
        for(char *q=p+6;*q;q++) if(*q=='/'){ *q=0; if(fs_lookup(p,0)<0) fs_create(p,0,true); *q='/'; }   /* "ali/dosya": ev dizinini olustur */
        int nd=fs_lookup(p,0); if(nd<0) nd=fs_create(p,0,false); if(nd>=0&&fs_write(nd,b,sz,false)==0) n++; }
    kfree(b); kprintf("[orbfs] restored %d files into /home\n",n); return n; }
int orbfs_sync_home(int *saved){
    if(!mounted) return -1; int home=fs_lookup("/home",0); if(home<0) return -2; int kids[64]; int c=fs_children(home,kids,64); int n=0,sv=0; uint8_t *b=kmalloc(1<<20); if(!b) return -3;
    for(int i=0;i<c;i++){ fsnode_t *f=fs_node(kids[i]); if(!f||f->dir) continue; size_t sz=0; bool same=(orbfs_load(f->name,b,1<<20,&sz)==0&&sz==f->size&&!memcmp(b,f->data,sz));
        if(same){ n++; continue; } if(orbfs_save(f->name,f->data,f->size)==0){ n++; sv++; } }
    /* bir alt duzey: kullanici ev dizinlerindeki dosyalar "ad/dosya" olarak (toplam ad en cok 31 karakter) */
    for(int i=0;i<c;i++){ fsnode_t *d=fs_node(kids[i]); if(!d||!d->dir) continue; int sub[64]; int m=fs_children(kids[i],sub,64);
        for(int j=0;j<m;j++){ fsnode_t *f=fs_node(sub[j]); if(!f||f->dir||strlen(d->name)+strlen(f->name)>30) continue; char nm[32]; ksnprintf(nm,sizeof nm,"%s/%s",d->name,f->name); size_t sz=0;
            bool same=(orbfs_load(nm,b,1<<20,&sz)==0&&sz==f->size&&!memcmp(b,f->data,sz)); if(same){ n++; continue; } if(orbfs_save(nm,f->data,f->size)==0){ n++; sv++; } } }
    kfree(b); *saved=sv; kprintf("[orbfs] sync: %d files (%d written)\n",n,sv); return n; }
