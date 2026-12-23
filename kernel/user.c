#include "orbix.h"
/* Userspace (ring 3): ELF64 yukleyici + int 0x80 sistem cagrilari. Her surecin kendi adres alani ve cekirdek yigini var; 8 surece kadar es zamanli (bg/gui), 'run' bitene kadar bekler.
   Bellek korumasi: kullanici sayfalari U/S bitiyle isaretlidir, cekirdek sayfalari kullaniciya kapali. Pencere: 11 win_open 12 win_rect 13 win_text 14 present 15 win_event. Sistem cagrilari: 1 write 2 exit 3 getpid 4 uptime 5 readfile 6 writefile 7 beep 8 sleep_ms 9 getargs 10 http_get. Ag/cizim sistem cagrisi YOK. */
#define UBASE 0x400000ull
#define UEND  0x4400000ull
typedef struct { uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax,rip,cs,rflags,rsp,ss; } sysregs_t;
extern long user_enter(uint64_t entry,uint64_t stack,uint64_t *kctx); extern long user_resume(sysregs_t *r,uint64_t *kctx); extern void user_return(uint64_t *kctx,long code);
#define UPG ((UEND-UBASE)>>12)
#define KSTK (64*1024)
#define NFD 32
typedef struct { uint8_t buf[4096]; int head,count,readers,writers; } pipe_t;
typedef struct { int ref,type,node,flags; size_t off; pipe_t *pipe; } ofile_t;   /* tip: 1 klavye 2 konsol 3 dosya/dizin 4 boru-oku 5 boru-yaz */
static ofile_t OF[96];
typedef struct { uint64_t cr3,kctx; uint64_t pg[UPG]; uint8_t *kstack; void (*out)(const char*,size_t); char args[160]; char name[16]; uint64_t brk0,brk,mmap_top,fsbase; int cwd,uid,pid,exe,tty; bool killed; int16_t fd[NFD]; uint32_t cloexec; } proc_t;
static struct { int pid,ppid,status; bool used,done; } kids[16];
static char tin[1024]; static int tin_n; static bool tin_eof; static int tty_procs; static bool tty_kill;
static int uexe=-1; static char uargs[160]; void user_set_args(const char *a){ size_t i=0; while(a&&a[i]&&i<sizeof uargs-1){ uargs[i]=a[i]; i++; } uargs[i]=0; }
static void (*uout)(const char*,size_t); static proc_t *win_owner; static int nprocs;
void user_set_output(void (*f)(const char*,size_t)){ uout=f; }
static proc_t *me(void){ return sched_proc(); }
int user_proc_uid(void){ proc_t *p=me(); return p?p->uid:-1; }
static int ucwd; void user_set_cwd(int c){ ucwd=c; }
static bool in_user(uint64_t a,uint64_t n); static int ucopystr(char *d,size_t cap,uint64_t va); static bool map_page(proc_t *p,uint64_t va);
bool user_active(void){ return me()!=0; }
int user_count(void){ return nprocs; }
static void of_drop(int i){ ofile_t *o=&OF[i]; if(--o->ref) return; if(o->pipe){ if(o->type==4) o->pipe->readers--; else o->pipe->writers--; if(!o->pipe->readers&&!o->pipe->writers) kfree(o->pipe); } memset(o,0,sizeof *o); }
void user_proc_free(void *v){ proc_t *p=v; uint64_t fl=irq_save();
    for(int i=0;i<NFD;i++) if(p->fd[i]>=0){ of_drop(p->fd[i]); p->fd[i]=-1; }
    for(int i=0;i<16;i++) if(kids[i].used){ if(p->pid&&kids[i].ppid==p->pid){ if(kids[i].done) kids[i].used=false; else kids[i].ppid=0; } if(p->pid&&kids[i].pid==p->pid&&!kids[i].done){ kids[i].done=true; if(!kids[i].ppid) kids[i].used=false; } }
    if(p->tty&&--tty_procs==0){ tty_kill=false; tin_n=0; tin_eof=false; }
    p->tty=0; if(win_owner==p){ win_owner=0; g_win[W_APP].open=false; } for(uint64_t i=0;i<UPG;i++) if(p->pg[i]) pmm_free_page(p->pg[i]); if(p->cr3) vmm_free_space(p->cr3); kfree(p->kstack); kfree(p); nprocs--; irq_restore(fl); }
/* adres araligi: hem sinir icinde hem de bu surecte eslenmis olmali */
static bool in_user(uint64_t a,uint64_t n){ if(!(a>=UBASE&&a+n<=UEND&&a+n>=a)) return false; proc_t *p=me(); if(!p) return false; for(uint64_t v=a&~4095ull;v<a+n;v+=4096) if(!p->pg[(v-UBASE)>>12]) return false; return true; }
static bool map_page(proc_t *p,uint64_t va){ uint64_t i=(va-UBASE)>>12; if(i>=UPG) return false; if(p->pg[i]) return true; uint64_t pg=pmm_alloc_page(); if(!pg) return false;
    if(!vmm_map_user(p->cr3,va&~4095ull,pg,true)){ pmm_free_page(pg); return false; } p->pg[i]=pg; return true; }
static int ucopystr(char *d,size_t cap,uint64_t va){ for(size_t i=0;i<cap;i++){ if(!in_user(va+i,1)) return -1; d[i]=*(const char*)(va+i); if(!d[i]) return 0; } return -1; }
long user_syscall(sysregs_t *r){
    switch(r->rax){
    case 1: { uint64_t b=r->rsi,n=r->rdx; if(r->rdi!=1&&r->rdi!=2) return -1; if(n>4096||!in_user(b,n)) return -2; if(me()->out) me()->out((const char*)b,n); return (long)n; }
    case 2: user_return(&me()->kctx,(long)(int)r->rdi); return 0;
    case 3: return 100+sched_self();
    case 4: return (long)timer_ticks();
    case 5: { /* readfile(path,buf,cap) -> bytes or <0 */
        char p[96]; if(ucopystr(p,sizeof p,r->rdi)) return -2; int nd=fs_lookup(p,fs_root()); if(nd<0) return -3; fsnode_t *f=fs_node(nd); if(f->dir) return -4;
        uint64_t b=r->rsi,cap=r->rdx; if(!in_user(b,cap)) return -2; size_t n=f->size<cap?f->size:cap; if(n) memcpy((void*)b,f->data,n); return (long)n; }
    case 6: { /* writefile(path,buf,n) (creates/overwrites) */
        char p[96]; if(ucopystr(p,sizeof p,r->rdi)) return -2; uint64_t b=r->rsi,n=r->rdx; if(n>65536||!in_user(b,n)) return -2;
        if(!strncmp(p,"/bin",4)) return -5; int nd=fs_lookup(p,fs_root()); if(nd<0) nd=fs_create(p,fs_root(),false); if(nd<0) return -3; if(fs_node(nd)->dir) return -4;
        kprintf("[user] writefile %s %lu bytes\n",p,n); return fs_write(nd,(void*)b,n,false)<0?-6:(long)n; }
    case 7: kprintf("[user] beep %lu Hz\n",r->rdi); spk_beep((uint32_t)r->rdi,(uint32_t)r->rsi); return 0;
    case 8: { uint64_t t=timer_ticks()+(r->rdi*timer_hz()+999)/1000; while(timer_ticks()<t) __asm__ volatile("sti;hlt"); return 0; }
    case 9: { /* getargs(buf,cap) -> length */ uint64_t b=r->rdi,cap=r->rsi; const char *ua=me()->args; size_t n=strlen(ua); if(!in_user(b,cap)||cap==0) return -2; if(n>=cap) n=cap-1; memcpy((void*)b,ua,n); ((char*)b)[n]=0; return (long)n; }
    case 10: { /* http_get(url,buf,cap) -> body bytes, <0 error (http:// only) */
        char u[160]; if(ucopystr(u,sizeof u,r->rdi)) return -2; uint64_t b=r->rsi,cap=r->rdx; if(cap>(256<<10)||!in_user(b,cap)) return -2;
        uint8_t *hb=kmalloc(cap?cap:1); if(!hb) return -8; char er[64]; int st=0; kprintf("[user] http_get %s\n",u); __asm__ volatile("sti"); int n=http_get(u,hb,(int)cap,&st,er,sizeof er); __asm__ volatile("cli");
        if(n<0){ kprintf("[user] http_get failed: %s\n",er); kfree(hb); return -7; } memcpy((void*)b,hb,n); kfree(hb); kprintf("[user] http_get ok %d bytes status %d\n",n,st); return n; }
    case 11: { char t[48]; if(ucopystr(t,sizeof t,r->rdi)) return -2; if(win_owner&&win_owner!=me()) return -1; win_owner=me(); return app_open(t,(int)r->rsi,(int)r->rdx); }
    case 12: { if(win_owner!=me()) return -1; app_rect((int)r->rdi,(int)r->rsi,(int)r->rdx,(int)r->r10,(uint32_t)r->r8); return 0; }
    case 13: { if(win_owner!=me()) return -1; char t[96]; if(ucopystr(t,sizeof t,r->rdx)) return -2; app_text((int)r->rdi,(int)r->rsi,(uint32_t)r->r8,t); return 0; }
    case 14: return 0; /* present: pencere her karede arka tampondan okur */
    case 15: return win_owner==me()?app_event():-1;
    default: return -38; }
}
void user_kill(int vec,uint64_t rip,uint64_t cr2){ kprintf("[user] process killed by exception #%d at rip=%lx addr=%lx\n",vec,rip,cr2); user_return(&me()->kctx,-1000-vec); }
/* ELF'i yeni bir adres alanina yukler (calistirmaz). Statik ve dinamik (PT_INTERP; musl) Linux x86-64 ELF'leri ile ORBIX programlari. <0 hata */
static void poke(proc_t *p,uint64_t a,const void *src,size_t n){ const uint8_t *s=src; while(n){ size_t c=4096-(a&4095); if(c>n) c=n; memcpy((void*)(g_boot.hhdm+p->pg[(a-UBASE)>>12]+(a&4095)),s,c); a+=c; s+=c; n-=c; } }
typedef struct { uint64_t entry,phdr,top; uint16_t phn,phes; char interp[64]; } img_t;
static int load_img(proc_t *p,const uint8_t *elf,size_t n,uint64_t pie,img_t *im){
    memset(im,0,sizeof *im);
    if(n<64||memcmp(elf,"\x7f""ELF",4)||elf[4]!=2||elf[5]!=1) return -1;
    uint16_t type=*(uint16_t*)(elf+16), mach=*(uint16_t*)(elf+18); if((type!=2&&type!=3)||mach!=62) return -2;
    uint64_t phoff=*(uint64_t*)(elf+32), bias=type==3?pie:0; uint16_t phes=*(uint16_t*)(elf+54), phn=*(uint16_t*)(elf+56);
    if(phes<56||phn>64||phoff>n||(uint64_t)phn*phes>n-phoff) return -2;
    for(int i=0;i<phn;i++){ const uint8_t *ph=elf+phoff+(size_t)i*phes; uint32_t t=*(uint32_t*)ph;
        uint64_t off=*(uint64_t*)(ph+8), va=*(uint64_t*)(ph+16)+bias, fsz=*(uint64_t*)(ph+32), msz=*(uint64_t*)(ph+40);
        if(t==3){ if(off>n||fsz>n-off||!fsz||fsz>63) return -2; memcpy(im->interp,elf+off,fsz); im->interp[fsz]=0; continue; }
        if(t!=1) continue;
        if(va<UBASE||va>UEND||msz>UEND-0x40000||va+msz>UEND-0x40000||off>n||fsz>n-off||fsz>msz) return -2;
        for(uint64_t v=va&~4095ull;v<va+msz;v+=4096) if(!map_page(p,v)) return -3;
        poke(p,va,elf+off,fsz); if(va+msz>im->top) im->top=va+msz; if(phoff>=off&&phoff<off+fsz) im->phdr=va+(phoff-off); }
    im->entry=*(uint64_t*)(elf+24)+bias; im->phn=phn; im->phes=phes; return 0; }
static int load(const uint8_t *elf,size_t n,int argc,char **argv,int envc,char **envv,proc_t **out,uint64_t *entry_out,uint64_t *sp_out){
    proc_t *p=kzalloc(sizeof *p); if(!p) return -3; memset(p->fd,0xFF,sizeof p->fd); p->kstack=kmalloc(KSTK); p->cr3=vmm_new_space(); nprocs++; if(!p->kstack||!p->cr3){ user_proc_free(p); return -3; }
    img_t im,ld; int r=load_img(p,elf,n,UBASE,&im); uint64_t entry=im.entry, base=0; p->mmap_top=UEND-0x100000;
    if(!r&&im.interp[0]){ int nd=fs_lookup(im.interp,0); fsnode_t *f=nd>=0?fs_node(nd):0; if(!f||f->dir) r=-4; else { base=UEND-0x200000; r=load_img(p,f->data,f->size,base,&ld); entry=ld.entry; p->mmap_top=base; } }
    for(uint64_t v=UEND-0x40000;v<UEND&&!r;v+=4096) if(!map_page(p,v)) r=-3;
    if(!r&&(entry<UBASE||entry>=UEND)) r=-2;
    if(r){ user_proc_free(p); return r; }
    /* Linux baslangic yigini: argc argv envp auxv */
    uint64_t sp=UEND-64, av[33], ev[33]; if(argc>32) argc=32; if(envc>32) envc=32;
    for(int i=0;i<argc;i++){ size_t l=strlen(argv[i])+1; sp-=l; poke(p,sp,argv[i],l); av[i]=sp; }
    for(int i=0;i<envc;i++){ size_t l=strlen(envv[i])+1; sp-=l; poke(p,sp,envv[i],l); ev[i]=sp; }
    uint64_t rnd[2]={rdtsc()*0x9E3779B97F4A7C15ull,rdtsc()^timer_ticks()}; sp=(sp-16)&~15ull; poke(p,sp,rnd,16); uint64_t rva=sp;
    uint64_t v[96]; int m=0; v[m++]=argc; for(int j=0;j<argc;j++) v[m++]=av[j]; v[m++]=0; for(int j=0;j<envc;j++) v[m++]=ev[j]; v[m++]=0;
    uint64_t aux[]={3,im.phdr, 4,im.phes, 5,im.phn, 6,4096, 7,base, 9,im.entry, 11,0, 12,0, 13,0, 14,0, 23,0, 25,rva, 0,0}; for(unsigned j=0;j<sizeof aux/8;j++) v[m++]=aux[j];
    sp=(sp-(uint64_t)m*8)&~15ull; poke(p,sp,v,(size_t)m*8);
    p->brk0=p->brk=(im.top+4095)&~4095ull; *out=p; *entry_out=entry; *sp_out=sp; return 0; }

static int of_new(int type,int node,int flags,pipe_t *pp){ for(int i=0;i<96;i++) if(!OF[i].ref){ OF[i]=(ofile_t){1,type,node,flags,0,pp}; return i; } return -1; }
/* ORBIX shell'inden baslatma: argumanlar bosluktan ayrilir, 0/1/2 kurulur */
static int spawn_prep(const uint8_t *elf,size_t n,const char *name,const char *args,proc_t **out,uint64_t *e,uint64_t *sp){
    static char buf[200]; char *argv[32]; int ac=1; ksnprintf(buf,sizeof buf,"%s",args); argv[0]=(char*)name;
    for(char *q=buf;*q&&ac<31;){ while(*q==' ') *q++=0; if(!*q) break; argv[ac++]=q; while(*q&&*q!=' ') q++; }
    char *env[]={"PATH=/bin","HOME=/home","PS1=sh$ "}; int r=load(elf,n,ac,argv,3,env,out,e,sp); if(r) return r; proc_t *p=*out;
    memcpy(p->args,args,strlen(args)<159?strlen(args):159); strncpy(p->name,name,15); p->out=uout; p->cwd=ucwd; p->uid=users_current(); p->exe=uexe;
    p->fd[0]=of_new(1,-1,0,0); p->fd[1]=of_new(2,-1,1,0); p->fd[2]=of_new(2,-1,1,0); return 0; }
static long enter(proc_t *p,uint64_t entry,uint64_t sp){ p->pid=100+sched_self(); sched_set_space(p->cr3,((uint64_t)p->kstack+KSTK)&~15ull,p); long rc=user_enter(entry,sp,&p->kctx); sched_set_space(0,0,0); return rc; }
static void finish(proc_t *p,long rc){ for(int i=0;i<16;i++) if(kids[i].used&&kids[i].pid==p->pid) kids[i].status=rc<=-1000?11:(int)((rc&255)<<8); user_proc_free(p); }
static char uname_[16]="run"; void user_set_name(const char *nm){ const char *q=nm; for(const char *p=nm;*p;p++) if(*p=='/') q=p+1; strncpy(uname_,q,15); uname_[15]=0; uexe=fs_lookup(nm,ucwd); }
/* donus: 0 basarili (code dolu), <0 yukleme hatasi */
int user_run(const uint8_t *elf,size_t n,int *code){ proc_t *p; uint64_t e,sp; int r=spawn_prep(elf,n,uname_,uargs,&p,&e,&sp); if(r) return r; long rc=enter(p,e,sp); finish(p,rc); *code=(int)rc; return 0; }
typedef struct { proc_t *p; uint64_t entry,sp; } job_t;
static void bg_thread(void *a){ job_t j=*(job_t*)a; kfree(a); char nm[16]; memcpy(nm,j.p->name,16); int pid=100+sched_self(); kprintf("[user] bg %s start pid %d\n",nm,pid); long rc=enter(j.p,j.entry,j.sp); finish(j.p,rc); kprintf("[user] bg %s exit code=%d pid %d\n",nm,(int)rc,pid); }
static int start_bg(const uint8_t *elf,size_t n,const char *name,const char *args,bool tty){ if(nprocs>=8) return -9; job_t *j=kmalloc(sizeof *j); if(!j) return -3; int r=spawn_prep(elf,n,name,args,&j->p,&j->entry,&j->sp); if(r){ kfree(j); return r; }
    if(tty){ j->p->tty=1; tty_procs++; tin_n=0; tin_eof=false; tty_kill=false; }
    int id=sched_spawn(name,bg_thread,j); if(id<0){ user_proc_free(j->p); kfree(j); return -8; } return 100+id; }
/* arka planda, digerleriyle es zamanli. >=0 pid, <0 hata */
int user_run_bg(const uint8_t *elf,size_t n,const char *name){ return start_bg(elf,n,name,uargs,false); }
/* terminale bagli (klavye girdisi alan) program */
int user_run_tty(const uint8_t *elf,size_t n,const char *name,const char *args){ if(tty_procs) return -9; return start_bg(elf,n,name,args,true); }
bool user_tty_active(void){ return tty_procs>0; }
void user_tty_input(const char *s,size_t n){ uint64_t fl=irq_save(); for(size_t i=0;i<n&&tin_n<(int)sizeof tin;i++) tin[tin_n++]=s[i]; irq_restore(fl); }
void user_tty_eof(void){ tin_eof=true; }
void user_tty_kill(void){ if(tty_procs) tty_kill=true; }

/* fork: adres alani kopyalanir */
typedef struct { sysregs_t r; proc_t *p; uint8_t fx[512] __attribute__((aligned(16))); } fjob_t;
static void fork_thread(void *a){ fjob_t *j=a; proc_t *p=j->p; p->pid=100+sched_self();
    sched_set_space(p->cr3,((uint64_t)p->kstack+KSTK)&~15ull,p); __asm__ volatile("cli"); sched_set_fsbase(p->fsbase); __asm__ volatile("fxrstor (%0)"::"r"(j->fx));
    long rc=user_resume(&j->r,&p->kctx); sched_set_space(0,0,0); kfree(j); finish(p,rc); }
static long lx_fork(proc_t *p,sysregs_t *r,uint64_t flags,uint64_t stack,uint64_t ctid){
    int k=-1; for(int i=0;i<16;i++) if(!kids[i].used){ k=i; break; } if(k<0||nprocs>=8) return -11;
    proc_t *c=kzalloc(sizeof *c); fjob_t *j=kmalloc(sizeof *j+16); if(!c||!j){ if(c) kfree(c); if(j) kfree(j); return -12; }
    memcpy(c,p,sizeof *c); memset(c->pg,0,sizeof c->pg); memset(c->fd,0xFF,sizeof c->fd); c->pid=0; c->tty=0; c->kstack=kmalloc(KSTK); c->cr3=vmm_new_space(); nprocs++;
    bool ok=c->kstack&&c->cr3; for(uint64_t i=0;i<UPG&&ok;i++) if(p->pg[i]){ if(!map_page(c,UBASE+(i<<12))) ok=false; else memcpy((void*)(g_boot.hhdm+c->pg[i]),(void*)(g_boot.hhdm+p->pg[i]),4096); }
    if(!ok){ user_proc_free(c); kfree(j); return -12; }
    for(int i=0;i<NFD;i++) if(p->fd[i]>=0){ c->fd[i]=p->fd[i]; OF[p->fd[i]].ref++; }
    if(p->tty){ c->tty=1; tty_procs++; }
    j->r=*r; j->r.rax=0; if(stack) j->r.rsp=stack; j->p=c; __asm__ volatile("fxsave (%0)"::"r"(j->fx):"memory");
    int id=sched_spawn(c->name,fork_thread,j); if(id<0){ user_proc_free(c); kfree(j); return -11; }
    c->pid=100+id; kids[k].used=true; kids[k].done=false; kids[k].pid=c->pid; kids[k].ppid=p->pid; kids[k].status=0;
    if((flags&0x01000000)&&ctid>=UBASE&&ctid+4<=UEND&&c->pg[(ctid-UBASE)>>12]){ int32_t t=c->pid; poke(c,ctid,&t,4); }
    return c->pid; }
static long lx_wait(proc_t *p,long pid,uint64_t status,int opt){
    for(;;){ bool any=false; for(int i=0;i<16;i++) if(kids[i].used&&kids[i].ppid==p->pid&&(pid<=0||kids[i].pid==pid)){ any=true;
                if(kids[i].done){ if(status){ if(!in_user(status,4)) return -14; *(int*)status=kids[i].status; } kids[i].used=false; return kids[i].pid; } }
        if(!any) return -10; if(opt&1) return 0; if(tty_kill&&p->tty) return -4; __asm__ volatile("sti;hlt;cli"); } }
/* argv/envp dizisini kullanicidan cekirdege kopyala */
static int copy_vec(uint64_t uv,char **vec,char *store,size_t cap){ int n=0; size_t o=0; if(!uv) return 0; for(;n<32;n++){ if(!in_user(uv+n*8,8)) return -1; uint64_t s=((uint64_t*)uv)[n]; if(!s) break; if(cap-o<2||ucopystr(store+o,cap-o,s)) return -1; vec[n]=store+o; o+=strlen(store+o)+1; } return n; }
static long lx_exec(proc_t *p,sysregs_t *r,uint64_t upath,uint64_t uargv,uint64_t uenvp){
    char path[96]; if(ucopystr(path,sizeof path,upath)) return -14; static char as[2048], es[1024]; char *argv[33], *env[33];
    int ac=copy_vec(uargv,argv,as,sizeof as), ec=copy_vec(uenvp,env,es,sizeof es); if(ac<0||ec<0) return -7;
    int nd=!strcmp(path,"/proc/self/exe")?p->exe:fs_lookup(path,p->cwd);
    /* busybox: /bin/ls gibi dosyalar yoksa ayni ikili applet adiyla calisir */
    if(nd<0&&p->exe>=0&&fs_node(p->exe)&&!strcmp(fs_node(p->exe)->name,"busybox")&&(!strncmp(path,"/bin/",5)||!strchr(path,'/'))) nd=p->exe;
    fsnode_t *f=nd>=0?fs_node(nd):0; if(!f) return -2; if(f->dir) return -13;
    proc_t *np; uint64_t e,sp; int rc=load(f->data,f->size,ac,argv,ec,env,&np,&e,&sp); if(rc) return rc==-3?-12:-8;
    uint64_t old=p->cr3; p->cr3=np->cr3; np->cr3=old; sched_set_space(p->cr3,((uint64_t)p->kstack+KSTK)&~15ull,p); __asm__ volatile("cli");
    for(uint64_t i=0;i<UPG;i++){ uint64_t t=p->pg[i]; p->pg[i]=np->pg[i]; np->pg[i]=t; }
    p->brk0=np->brk0; p->brk=np->brk; p->mmap_top=np->mmap_top; p->exe=nd; p->fsbase=0; sched_set_fsbase(0); strncpy(p->name,f->name,15);
    user_proc_free(np);
    for(int i=0;i<NFD;i++) if((p->cloexec>>i&1)&&p->fd[i]>=0){ of_drop(p->fd[i]); p->fd[i]=-1; } p->cloexec=0;
    r->r15=r->r14=r->r13=r->r12=r->r11=r->r10=r->r9=r->r8=r->rbp=r->rdi=r->rsi=r->rdx=r->rcx=r->rbx=0; r->rip=e; r->rsp=sp; return 0; }

/* ================= Linux x86-64 sistem cagrisi uyumlulugu (alt kume) =================
   Statik programlar icin. fork/exec, sinyaller, thread'ler, soketler, stdin girisi YOK. */
typedef struct { uint64_t dev,ino,nlink; uint32_t mode,uid,gid,pad; uint64_t rdev; int64_t size,blksize,blocks,atime,atime_ns,mtime,mtime_ns,ctime,ctime_ns,res[3]; } lstat_t;
static bool ubuf(uint64_t a,uint64_t n){ return n<=FS_MAXFILE&&in_user(a,n); }
static void fill_stat(lstat_t *s,int node){ memset(s,0,sizeof *s); fsnode_t *f=node>=0?fs_node(node):0; s->dev=1; s->ino=node>=0?node+1:1; s->nlink=1; s->blksize=512;
    if(!f){ s->mode=0020620; return; } s->mode=f->dir?0040755:0100755; s->size=f->dir?0:(int64_t)f->size; s->blocks=(s->size+511)/512; s->mtime=(int64_t)(f->mtime/timer_hz()); }
static int fd_new(proc_t *p,int from){ for(int i=from;i<NFD;i++) if(p->fd[i]<0) return i; return -1; }
static ofile_t *fd_get(proc_t *p,uint64_t n){ return n<NFD&&p->fd[n]>=0?&OF[p->fd[n]]:0; }
static long fd_put(proc_t *p,int type,int node,int flags,pipe_t *pp){ int i=fd_new(p,0); if(i<0) return -24; int o=of_new(type,node,flags,pp); if(o<0) return -23; p->fd[i]=o; p->cloexec&=~(1u<<i); if(flags&02000000) p->cloexec|=1u<<i; return i; }
static long fd_dup(proc_t *p,uint64_t a,int to,bool cloexec){ if(!fd_get(p,a)||to<0||to>=NFD) return -9; int o=p->fd[a]; if((int)a!=to){ OF[o].ref++; if(p->fd[to]>=0) of_drop(p->fd[to]); p->fd[to]=o; } p->cloexec&=~(1u<<to); if(cloexec) p->cloexec|=1u<<to; return to; }
static long lx_open(proc_t *p,uint64_t upath,int flags){ char path[96]; if(ucopystr(path,sizeof path,upath)) return -14;
    if(!strcmp(path,"/dev/null")) return fd_put(p,6,-1,flags,0); if(!strcmp(path,"/dev/tty")) return -6;
    int nd=fs_lookup(path,p->cwd);
    if(nd<0){ if(!(flags&0100)) return -2; nd=fs_create(path,p->cwd,false); if(nd<0) return -13; }
    else if((flags&0300)==0300) return -17; fsnode_t *f=fs_node(nd); if(!f) return -2; if((flags&0200000)&&!f->dir) return -20; if(f->dir&&(flags&3)) return -21;
    if((flags&3)&&!users_can_write(nd)) return -13; if((flags&01000)&&(flags&3)) if(fs_write(nd,"",0,false)) return -13;
    return fd_put(p,3,nd,flags,0); }
static long lx_pipe(proc_t *p,uint64_t uf,int flags){ if(!in_user(uf,8)) return -14; pipe_t *q=kzalloc(sizeof *q); if(!q) return -12; q->readers=q->writers=1;
    long r=fd_put(p,4,-1,flags&02000000,q); if(r<0){ kfree(q); return r; } long w=fd_put(p,5,-1,(flags&02000000)|1,q); if(w<0){ q->writers=0; of_drop(p->fd[r]); p->fd[r]=-1; return w; } ((int*)uf)[0]=(int)r; ((int*)uf)[1]=(int)w; return 0; }
static long lx_write(proc_t *p,uint64_t n,uint64_t b,uint64_t len){ ofile_t *d=fd_get(p,n); if(!d) return -9; if(!ubuf(b,len)) return -14;
    if(d->type==2){ if(p->out) p->out((const char*)b,len); return (long)len; }
    if(d->type==6) return (long)len;
    if(d->type==5){ pipe_t *q=d->pipe; uint64_t done=0; while(done<len){ if(!q->readers) return -32; if(q->count<4096){ q->buf[(q->head+q->count)%4096]=((uint8_t*)b)[done++]; q->count++; } else { if(tty_kill&&p->tty) return -4; __asm__ volatile("sti;hlt;cli"); } } return (long)done; }
    if(d->type!=3||!(d->flags&3)) return -9; fsnode_t *f=fs_node(d->node); if(!f||f->dir) return -9; if(d->flags&02000) d->off=f->size; size_t off=d->off;
    if(off+len>FS_MAXFILE) return -27; static const char zero[512]; while(f->size<off){ size_t c=off-f->size<512?off-f->size:512; if(fs_write(d->node,zero,c,true)) return -28; }
    size_t in=off<f->size?f->size-off:0; if(in>len) in=len; if(in){ if(!users_can_write(d->node)) return -13; memcpy(f->data+off,(void*)b,in); }
    if(len>in && fs_write(d->node,(void*)(b+in),len-in,true)) return -28; d->off+=len; return (long)len; }
static long lx_read(proc_t *p,uint64_t n,uint64_t b,uint64_t len){ ofile_t *d=fd_get(p,n); if(!d) return -9; if(!ubuf(b,len)) return -14;
    if(d->type==6) return 0;
    if(d->type==1){ if(!p->tty) return 0; while(!tin_n&&!tin_eof){ if(tty_kill) return -4; __asm__ volatile("sti;hlt;cli"); } size_t c=(size_t)tin_n<len?(size_t)tin_n:len; if(c){ memcpy((void*)b,tin,c); memmove(tin,tin+c,tin_n-c); tin_n-=(int)c; } else tin_eof=false; return (long)c; }
    if(d->type==4){ pipe_t *q=d->pipe; while(!q->count&&q->writers){ if(tty_kill&&p->tty) return -4; __asm__ volatile("sti;hlt;cli"); } size_t c=0; while(c<len&&q->count){ ((uint8_t*)b)[c++]=q->buf[q->head]; q->head=(q->head+1)%4096; q->count--; } return (long)c; }
    if(d->type!=3) return -9; fsnode_t *f=fs_node(d->node); if(!f) return -9; if(f->dir) return -21; size_t c=d->off<f->size?f->size-d->off:0; if(c>len) c=len; if(c) memcpy((void*)b,f->data+d->off,c); d->off+=c; return (long)c; }
static long lx_mmap(proc_t *p,uint64_t addr,uint64_t len,int flags,uint64_t fd,uint64_t off){
    if(!len||len>UEND-UBASE) return -12; uint64_t sz=(len+4095)&~4095ull, at;
    if(flags&0x10){ at=addr; if((at&4095)||at<UBASE||at+sz>UEND-0x100000) return -12; }
    else { if(sz>p->mmap_top-p->brk) return -12; at=p->mmap_top-sz; p->mmap_top=at; }
    for(uint64_t v=at;v<at+sz;v+=4096){ if(!map_page(p,v)) return -12; memset((void*)(g_boot.hhdm+p->pg[(v-UBASE)>>12]),0,4096); }
    if(!(flags&0x20)){ ofile_t *d=fd_get(p,fd); if(!d||d->type!=3) return -9; fsnode_t *f=fs_node(d->node); if(!f||f->dir) return -9; if(off<f->size){ size_t c=f->size-off<len?f->size-off:len; poke(p,at,f->data+off,c); } }
    return (long)at; }
static long lx_getdents(proc_t *p,uint64_t n,uint64_t b,uint64_t len){ ofile_t *d=fd_get(p,n); if(!d||d->type!=3) return -9; fsnode_t *dir=fs_node(d->node); if(!dir||!dir->dir) return -20; if(!ubuf(b,len)) return -14;
    static int kids[256]; int cnt=fs_children(d->node,kids,256); size_t o=0;
    while(d->off<(size_t)cnt+2){ const char *nm; int node; if(d->off==0){ nm="."; node=d->node; } else if(d->off==1){ nm=".."; node=dir->parent; } else { node=kids[d->off-2]; nm=fs_node(node)->name; }
        size_t nl=strlen(nm), rl=(19+nl+1+7)&~7ull; if(o+rl>len) return o?(long)o:-22; uint8_t *e=(uint8_t*)b+o; memset(e,0,rl); *(uint64_t*)e=node+1; *(int64_t*)(e+8)=(int64_t)d->off+1; *(uint16_t*)(e+16)=(uint16_t)rl; e[18]=fs_node(node)->dir?4:8; memcpy(e+19,nm,nl); o+=rl; d->off++; }
    return (long)o; }
long linux_syscall(sysregs_t *r){
    proc_t *p=me(); if(!p) return -38; uint64_t a=r->rdi,b=r->rsi,c=r->rdx,d=r->r10,e=r->r8,f=r->r9; char path[96];
    if(p->tty&&tty_kill) user_return(&p->kctx,130);
    switch(r->rax){
    case 0: return lx_read(p,a,b,c);
    case 1: return lx_write(p,a,b,c);
    case 2: return lx_open(p,a,(int)b);
    case 257: return lx_open(p,b,(int)c);
    case 3: { if(!fd_get(p,a)) return -9; of_drop(p->fd[a]); p->fd[a]=-1; return 0; }
    case 22: return lx_pipe(p,a,0);
    case 293: return lx_pipe(p,a,(int)b);
    case 56: if(a&0x10000) return -38; return lx_fork(p,r,a,b,d);   /* thread yok */
    case 57: case 58: return lx_fork(p,r,0,0,0);
    case 59: return lx_exec(p,r,a,b,c);
    case 61: return lx_wait(p,(long)(int)a,b,(int)c);
    case 82: case 264: case 316: { char to[96]; if(ucopystr(path,sizeof path,r->rax==82?a:b)||ucopystr(to,sizeof to,r->rax==82?b:d)) return -14; int nd=fs_lookup(path,p->cwd); if(nd<0) return -2; return fs_rename(nd,to,p->cwd)?-13:0; }
    case 95: return 022;
    case 105: case 106: case 109: case 280: return 0;
    case 111: return p->pid;
    case 157: case 267: case 302: case 334: return -38;
    case 269: case 439: { if(ucopystr(path,sizeof path,b)) return -14; return fs_lookup(path,p->cwd)<0?-2:0; }
    case 4: case 6: { if(ucopystr(path,sizeof path,a)) return -14; int nd=fs_lookup(path,p->cwd); if(nd<0) return -2; if(!ubuf(b,sizeof(lstat_t))) return -14; fill_stat((lstat_t*)b,nd); return 0; }
    case 5: { ofile_t *x=fd_get(p,a); if(!x) return -9; if(!ubuf(b,sizeof(lstat_t))) return -14; fill_stat((lstat_t*)b,x->type==3?x->node:-1); if(x->type==4||x->type==5) ((lstat_t*)b)->mode=0010600; return 0; }
    case 262: { if(ucopystr(path,sizeof path,b)) return -14; int nd; if(!path[0]&&(d&0x1000)){ ofile_t *x=fd_get(p,a); if(!x) return -9; nd=x->type==3?x->node:-1; } else { nd=fs_lookup(path,p->cwd); if(nd<0) return -2; } if(!ubuf(c,sizeof(lstat_t))) return -14; fill_stat((lstat_t*)c,nd); return 0; }
    case 7: { if(b>64||!ubuf(a,b*8)) return -22; for(uint64_t i=0;i<b;i++){ uint16_t *q=(uint16_t*)(a+i*8+4); q[1]=q[0]&5; } return (long)b; }
    case 8: { ofile_t *x=fd_get(p,a); if(!x) return -9; if(x->type!=3) return -29; fsnode_t *n=fs_node(x->node); int64_t o=(int64_t)b+(c==1?(int64_t)x->off:c==2?(int64_t)n->size:0); if(o<0||o>(int64_t)FS_MAXFILE) return -22; x->off=(size_t)o; return o; }
    case 9: return lx_mmap(p,a,b,(int)d,e,f);
    case 10: case 11: case 13: case 14: case 28: case 131: case 202: case 273: return 0;
    case 12: { if(a>=p->brk0&&a<p->mmap_top){ for(uint64_t v=(p->brk+4095)&~4095ull;v<a;v+=4096){ if(!map_page(p,v)) return (long)p->brk; memset((void*)(g_boot.hhdm+p->pg[(v-UBASE)>>12]),0,4096); } p->brk=a; } return (long)p->brk; }
    case 16: return -25;
    case 17: { ofile_t *x=fd_get(p,a); if(!x||x->type!=3) return -9; size_t old=x->off; x->off=d; long n=lx_read(p,a,b,c); x->off=old; return n; }
    case 19: case 20: { if(c>64||!ubuf(b,c*16)) return -22; long tot=0; for(uint64_t i=0;i<c;i++){ uint64_t base=((uint64_t*)b)[i*2], len=((uint64_t*)b)[i*2+1]; if(!len) continue; long n=r->rax==20?lx_write(p,a,base,len):lx_read(p,a,base,len); if(n<0) return tot?tot:n; tot+=n; if((uint64_t)n<len) break; } return tot; }
    case 21: { if(ucopystr(path,sizeof path,a)) return -14; return fs_lookup(path,p->cwd)<0?-2:0; }
    case 32: { int i=fd_new(p,0); return i<0?-24:fd_dup(p,a,i,false); }
    case 33: return fd_dup(p,a,(int)b,false);
    case 292: return fd_dup(p,a,(int)b,c&02000000);
    case 35: case 230: { uint64_t req=r->rax==35?a:c; if(!ubuf(req,16)) return -14; uint64_t ms=((uint64_t*)req)[0]*1000+((uint64_t*)req)[1]/1000000; if(ms>60000) ms=60000; uint64_t t=timer_ticks()+(ms*timer_hz()+999)/1000; while(timer_ticks()<t) __asm__ volatile("sti;hlt;cli"); return 0; }
    case 39: case 186: case 218: return p->pid;
    case 40: return -38;
    case 60: case 231: user_return(&p->kctx,(long)(int)a); return 0;
    case 63: { if(!ubuf(a,390)) return -14; char *u=(char*)a; memset(u,0,390); strcpy(u,"Linux"); strcpy(u+65,"orbix"); strcpy(u+130,"5.15.0-orbix-compat"); strcpy(u+195,"ORBIX " ORBIX_VERSION); strcpy(u+260,"x86_64"); return 0; }
    case 72: { ofile_t *x=fd_get(p,a); if(!x) return -9; if(b==0||b==1030){ int i=fd_new(p,(int)c<NFD?(int)c:0); return i<0?-24:fd_dup(p,a,i,b==1030); } if(b==1) return p->cloexec>>a&1; if(b==2){ if(c&1) p->cloexec|=1u<<a; else p->cloexec&=~(1u<<a); return 0; } return b==3?x->flags:0; }
    case 79: { char t[96]; fs_path(p->cwd,t,sizeof t); size_t n=strlen(t)+1; if(n>b) return -34; if(!ubuf(a,n)) return -14; memcpy((void*)a,t,n); return (long)n; }
    case 80: { if(ucopystr(path,sizeof path,a)) return -14; int nd=fs_lookup(path,p->cwd); if(nd<0) return -2; if(!fs_node(nd)->dir) return -20; p->cwd=nd; return 0; }
    case 83: case 258: { if(ucopystr(path,sizeof path,r->rax==83?a:b)) return -14; if(fs_lookup(path,p->cwd)>=0) return -17; return fs_create(path,p->cwd,true)<0?-13:0; }
    case 84: case 87: case 263: { if(ucopystr(path,sizeof path,r->rax==263?b:a)) return -14; int nd=fs_lookup(path,p->cwd); if(nd<0) return -2; return fs_remove(nd)?-13:0; }
    case 96: { if(!ubuf(a,16)) return -14; ((uint64_t*)a)[0]=timer_ticks()/timer_hz(); ((uint64_t*)a)[1]=0; return 0; }
    case 102: case 104: case 107: case 108: return p->uid;
    case 110: { for(int i=0;i<16;i++) if(kids[i].used&&kids[i].pid==p->pid) return kids[i].ppid; return 1; }
    case 158: { if(a!=0x1002) return -22; if(b>=0x800000000000ull) return -1; p->fsbase=b; sched_set_fsbase(b); return 0; }
    case 201: { long t=(long)(timer_ticks()/timer_hz()); if(a){ if(!ubuf(a,8)) return -14; *(long*)a=t; } return t; }
    case 217: return lx_getdents(p,a,b,c);
    case 228: { if(!ubuf(b,16)) return -14; uint64_t t=timer_ticks(); ((uint64_t*)b)[0]=t/timer_hz(); ((uint64_t*)b)[1]=(t%timer_hz())*(1000000000ull/timer_hz()); return 0; }
    case 318: { if(!ubuf(a,b)) return -14; for(uint64_t i=0;i<b;i++) ((uint8_t*)a)[i]=(uint8_t)(rdtsc()>>3)^(uint8_t)(i*37); return (long)b; }
    default: kprintf("[linux] unimplemented syscall %lu\n",r->rax); return -38; }
}
