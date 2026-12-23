#include "orbix.h"
/* ORBIX gecici (RAM) dosya sistemi. Kalici ORBFS henuz uygulanmadi. */
#define MAXN 256
static fsnode_t nodes[MAXN];

void fs_init(void){
    memset(nodes,0,sizeof nodes);
    nodes[0].used=true; nodes[0].dir=true; nodes[0].parent=0; strcpy(nodes[0].name,"/");
}
int fs_root(void){ return 0; }
fsnode_t *fs_node(int i){ return (i>=0&&i<MAXN&&nodes[i].used)?&nodes[i]:0; }
int fs_count(void){ int n=0; for(int i=0;i<MAXN;i++) n+=nodes[i].used; return n; }

static int find_child(int dir,const char *name,int len){
    for(int i=1;i<MAXN;i++) if(nodes[i].used && nodes[i].parent==dir && (int)strlen(nodes[i].name)==len && !memcmp(nodes[i].name,name,len)) return i;
    return -1;
}
/* path -> dugum. Basarisizsa -1. */
int fs_lookup(const char *path,int cwd){
    int cur = (path[0]=='/') ? 0 : cwd;
    while(*path){
        while(*path=='/') path++; if(!*path) break;
        const char *e=path; while(*e && *e!='/') e++; int len=e-path;
        if(len==1 && path[0]=='.'){ }
        else if(len==2 && path[0]=='.' && path[1]=='.'){ cur = nodes[cur].parent; }
        else { if(!nodes[cur].dir) return -1; cur = find_child(cur,path,len); if(cur<0) return -1; }
        path=e;
    }
    return cur;
}
int fs_create(const char *path,int cwd,bool dir){
    int len=strlen(path); if(!len) return -1;
    const char *slash=0; for(const char *p=path;*p;p++) if(*p=='/' && p[1]) slash=p;
    int parent=cwd; const char *name=path;
    if(slash){
        char tmp[128]; int n=slash-path; if(n>=128) return -1; memcpy(tmp,path,n); tmp[n]=0;
        parent = n==0 ? 0 : fs_lookup(tmp,cwd); name = slash+1;
    } else if(path[0]=='/') { parent=0; name=path+1; }
    if(parent<0 || !nodes[parent].dir) return -2;
    int nl=strlen(name); if(name[nl-1]=='/') nl--;
    if(nl<=0 || nl>=FS_NAME) return -1;
    if(find_child(parent,name,nl)>=0) return -3;
    if(!users_can_write(parent)) return -5;
    for(int i=1;i<MAXN;i++) if(!nodes[i].used){
        memset(&nodes[i],0,sizeof nodes[i]); nodes[i].used=true; nodes[i].dir=dir; nodes[i].parent=parent;
        memcpy(nodes[i].name,name,nl); nodes[i].mtime=timer_ticks(); return i; }
    return -4;
}
int fs_remove(int n){
    if(n<=0||!nodes[n].used) return -1;
    if(!users_can_write(n)) return -3;
    if(nodes[n].dir) for(int i=1;i<MAXN;i++) if(nodes[i].used && nodes[i].parent==n) return -2;   /* bos degil */
    kfree(nodes[n].data); memset(&nodes[n],0,sizeof nodes[n]); return 0;
}
int fs_write(int n,const void *d,size_t len,bool append){
    fsnode_t *f=fs_node(n); if(!f||f->dir) return -1;
    if(!users_can_write(n)) return -4;
    size_t start = append ? f->size : 0, need = start+len;
    if(need > FS_MAXFILE) return -2;
    if(need+1 > f->cap){ size_t nc = (need+1+255)&~255ull; uint8_t *nd = krealloc(f->data,nc); if(!nd) return -3; f->data=nd; f->cap=nc; }
    memcpy(f->data+start,d,len); f->size=need; f->data[need]=0; f->mtime=timer_ticks(); return 0;
}
/* yeniden adlandir/tasi; hedef dosya varsa uzerine yazar */
int fs_rename(int n,const char *to,int cwd){
    if(n<=0||!fs_node(n)||!users_can_write(n)) return -1; int old=fs_lookup(to,cwd); if(old==n) return 0;
    if(old>=0){ if(nodes[old].dir||nodes[n].dir||fs_remove(old)) return -1; }
    char dir[128]; size_t l=strlen(to); if(!l||l>=128) return -1; memcpy(dir,to,l+1); char *s=0; for(char *q=dir;*q;q++) if(*q=='/') s=q; const char *name=s?s+1:to; int par=cwd; if(s){ *s=0; par=fs_lookup(dir[0]?dir:"/",cwd); }
    if(par<0||!nodes[par].dir||!users_can_write(par)||!name[0]||strlen(name)>=FS_NAME) return -1; for(int a=par;a;a=nodes[a].parent) if(a==n) return -1;
    nodes[n].parent=par; strcpy(nodes[n].name,name); return 0; }
void fs_path(int n,char *out,size_t cap){
    int chain[16],c=0; while(n>0 && c<16){ chain[c++]=n; n=nodes[n].parent; }
    size_t o=0; if(!c){ strcpy(out,"/"); return; }
    for(int i=c-1;i>=0 && o+FS_NAME+2<cap;i--){ out[o++]='/'; size_t l=strlen(nodes[chain[i]].name); memcpy(out+o,nodes[chain[i]].name,l); o+=l; }
    out[o]=0;
}
int fs_children(int dir,int *out,int max){
    int c=0; for(int i=1;i<MAXN && c<max;i++) if(nodes[i].used && nodes[i].parent==dir) out[c++]=i; return c;
}

/* /proc: busybox top/ps icin bellekte uretilen kucuk alt kume. Izin denetimi yok (sistem yazar). */
static int proc_node(int parent,const char *name,bool dir){
    int i=find_child(parent,name,(int)strlen(name)); if(i>=0) return i;
    for(i=1;i<MAXN;i++) if(!nodes[i].used){ memset(&nodes[i],0,sizeof nodes[i]); nodes[i].used=true; nodes[i].dir=dir; nodes[i].parent=parent; strncpy(nodes[i].name,name,FS_NAME-1); nodes[i].mtime=timer_ticks(); return i; }
    return -1; }
static void proc_file(int parent,const char *name,const char *text){
    int i=proc_node(parent,name,false); if(i<0||nodes[i].dir) return; size_t n=strlen(text); fsnode_t *f=&nodes[i];
    if(n+1>f->cap){ size_t nc=(n+256)&~255ull; uint8_t *nd=krealloc(f->data,nc); if(!nd) return; f->data=nd; f->cap=nc; }
    memcpy(f->data,text,n+1); f->size=n; }
void procfs_update(void){
    static uint64_t last; uint64_t now=timer_ticks(); int root=proc_node(0,"proc",true); if(root<0) return;
    if(last&&now-last<timer_hz()/4) return; last=now;
    char b[512]; uint64_t idle=g_idle_ticks, busy=now>idle?now-idle:0, tot=pmm_total_pages()*4, fre=pmm_free_pages()*4;
    ksnprintf(b,sizeof b,"cpu  0 0 %lu %lu 0 0 0 0\ncpu0 0 0 %lu %lu 0 0 0 0\n",busy,idle,busy,idle); proc_file(root,"stat",b);
    ksnprintf(b,sizeof b,"MemTotal: %lu kB\nMemFree: %lu kB\nMemAvailable: %lu kB\nBuffers: 0 kB\nCached: 0 kB\n",tot,fre,fre); proc_file(root,"meminfo",b);
    ksnprintf(b,sizeof b,"%lu.00 0.00\n",now/timer_hz()); proc_file(root,"uptime",b);
    proc_file(root,"loadavg","0.00 0.00 0.00 1/1 1\n");
    bool alive[128]; memset(alive,0,sizeof alive); thread_info_t t;
    for(int k=0;sched_info(k,&t);k++){ int pid=100+t.pid; char nm[12]; ksnprintf(nm,sizeof nm,"%d",pid); int d=proc_node(root,nm,true); if(d<0) continue; if(pid-100<128) alive[pid-100]=true;
        uint64_t ut=t.pid==0?busy:t.ticks;
        ksnprintf(b,sizeof b,"%d (%s) %c 0 %d %d 0 -1 0 0 0 0 0 0 %lu 0 0 20 0 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n",pid,t.name,t.pid==sched_self()?'R':'S',pid,pid,ut); proc_file(d,"stat",b);
        ksnprintf(b,sizeof b,"%s\n",t.name); proc_file(d,"cmdline",t.name); proc_file(d,"comm",b); }
    for(int d=1;d<MAXN;d++){ if(!nodes[d].used||nodes[d].parent!=root||!nodes[d].dir) continue; int pid=0; for(const char *c=nodes[d].name;*c;c++) pid=pid*10+(*c-'0');
        if(pid>=100&&pid-100<128&&alive[pid-100]) continue;
        for(int i=1;i<MAXN;i++) if(nodes[i].used&&nodes[i].parent==d){ if(nodes[i].data) kfree(nodes[i].data); memset(&nodes[i],0,sizeof nodes[i]); }
        memset(&nodes[d],0,sizeof nodes[d]); }
}
