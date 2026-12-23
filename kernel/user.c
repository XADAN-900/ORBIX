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
typedef struct proc { struct proc *leader; int nth; int tids[12]; uint64_t ctid; int exit_req; uint64_t cr3,kctx; uint64_t *pg; uint8_t *kstack; void (*out)(const char*,size_t); char args[160]; char name[16]; uint64_t brk0,brk,mmap_top,fsbase; int cwd,uid,pid,exe,tty; bool killed; int16_t fd[NFD]; uint32_t cloexec; } proc_t;
static struct { int pid,ppid,status; bool used,done; } kids[16];
typedef struct { uint32_t iflag,oflag,cflag,lflag; uint8_t line,cc[19]; } tios_t;
static tios_t tios; static int win_cols=80,win_rows=25;
static void tios_reset(void){ memset(&tios,0,sizeof tios); tios.iflag=0x500; tios.oflag=5; tios.cflag=0xBF; tios.lflag=0x8A3B; tios.cc[0]=3; tios.cc[2]=127; tios.cc[4]=4; tios.cc[6]=1; }
static char tin[1024]; static int tin_n; static bool tin_eof; static int tty_procs; static bool tty_kill;
static int uexe=-1; static char uargs[160]; void user_set_args(const char *a){ size_t i=0; while(a&&a[i]&&i<sizeof uargs-1){ uargs[i]=a[i]; i++; } uargs[i]=0; }
static void (*uout)(const char*,size_t); static proc_t *win_owner; static int nprocs;
void user_set_output(void (*f)(const char*,size_t)){ uout=f; }
static proc_t *me(void){ proc_t *p=sched_proc(); return p&&p->leader?p->leader:p; }
int user_proc_uid(void){ proc_t *p=me(); return p?p->uid:-1; }
static int ucwd; void user_set_cwd(int c){ ucwd=c; }
static bool in_user(uint64_t a,uint64_t n); static int ucopystr(char *d,size_t cap,uint64_t va); static bool map_page(proc_t *p,uint64_t va);
static bool nb(ofile_t *o); static long sock_send(ofile_t *o,uint64_t b,uint64_t len,uint64_t to,uint64_t tolen); static long sock_recv(proc_t *p,ofile_t *o,uint64_t b,uint64_t len,int flags,uint64_t from,uint64_t fromlen);
bool user_active(void){ return me()!=0; }
int user_count(void){ return nprocs; }
static void of_drop(int i){ ofile_t *o=&OF[i]; if(--o->ref) return; if(o->type==7) { if(o->node) tcp_close(); net_release(); } if(o->type==8) net_udp_drop(40100+i); if(o->pipe&&(o->type==4||o->type==5)){ if(o->type==4) o->pipe->readers--; else o->pipe->writers--; if(!o->pipe->readers&&!o->pipe->writers) kfree(o->pipe); } memset(o,0,sizeof *o); }
static void thread_free(proc_t *t){ proc_t *l=t->leader; for(int i=0;i<12;i++) if(l->tids[i]==t->pid){ l->tids[i]=0; l->nth--; } if(t->kstack) kfree(t->kstack); kfree(t); }
void user_proc_free(void *v){ proc_t *p=v; uint64_t fl=irq_save();
    if(p->leader){ thread_free(p); irq_restore(fl); return; }
    for(int i=0;i<12;i++) if(p->tids[i]){ proc_t *t=sched_destroy(p->tids[i]-100); if(t) thread_free(t); p->tids[i]=0; }
    for(int i=0;i<NFD;i++) if(p->fd[i]>=0){ of_drop(p->fd[i]); p->fd[i]=-1; }
    for(int i=0;i<16;i++) if(kids[i].used){ if(p->pid&&kids[i].ppid==p->pid){ if(kids[i].done) kids[i].used=false; else kids[i].ppid=0; } if(p->pid&&kids[i].pid==p->pid&&!kids[i].done){ kids[i].done=true; if(!kids[i].ppid) kids[i].used=false; } }
    if(p->tty&&--tty_procs==0){ tty_kill=false; tin_n=0; tin_eof=false; }
    p->tty=0; if(win_owner==p){ win_owner=0; g_win[W_APP].open=false; } if(p->pg){ for(uint64_t i=0;i<UPG;i++) if(p->pg[i]) pmm_free_page(p->pg[i]); kfree(p->pg); } if(p->cr3) vmm_free_space(p->cr3); kfree(p->kstack); kfree(p); nprocs--; irq_restore(fl); }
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
    proc_t *p=kzalloc(sizeof *p); if(!p) return -3; memset(p->fd,0xFF,sizeof p->fd); p->exit_req=-1; p->pg=kzalloc(UPG*8); p->kstack=kmalloc(KSTK); p->cr3=vmm_new_space(); nprocs++; if(!p->pg||!p->kstack||!p->cr3){ user_proc_free(p); return -3; }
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
    char *env[]={"PATH=/bin","HOME=/home","PS1=sh$ ","TERM=linux"}; int r=load(elf,n,ac,argv,4,env,out,e,sp); if(r) return r; proc_t *p=*out;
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
    if(tty){ tios_reset(); j->p->tty=1; tty_procs++; tin_n=0; tin_eof=false; tty_kill=false; }
    int id=sched_spawn(name,bg_thread,j); if(id<0){ user_proc_free(j->p); kfree(j); return -8; } return 100+id; }
/* arka planda, digerleriyle es zamanli. >=0 pid, <0 hata */
int user_run_bg(const uint8_t *elf,size_t n,const char *name){ return start_bg(elf,n,name,uargs,false); }
/* terminale bagli (klavye girdisi alan) program */
int user_run_tty(const uint8_t *elf,size_t n,const char *name,const char *args){ if(tty_procs) return -9; return start_bg(elf,n,name,args,true); }
bool user_tty_active(void){ return tty_procs>0; }
void user_tty_size(int c,int rw){ win_cols=c; win_rows=rw; }
/* 1: ham (ICANON kapali), 2: yanki kapali, 4: sinyaller kapali, 8: CR->NL acik */
int user_tty_mode(void){ return (!(tios.lflag&2)?1:0)|(!(tios.lflag&8)?2:0)|(!(tios.lflag&1)?4:0)|((tios.iflag&0x100)?8:0); }
void user_tty_input(const char *s,size_t n){ uint64_t fl=irq_save(); for(size_t i=0;i<n&&tin_n<(int)sizeof tin;i++) tin[tin_n++]=s[i]; irq_restore(fl); }
void user_tty_eof(void){ tin_eof=true; }
void user_tty_kill(void){ if(tty_procs) tty_kill=true; }

/* fork: adres alani kopyalanir */
typedef struct { sysregs_t r; proc_t *p; uint8_t fx[512] __attribute__((aligned(16))); } fjob_t;
static void fork_thread(void *a){ fjob_t *j=a; proc_t *p=j->p; p->pid=100+sched_self();
    sched_set_space(p->cr3,((uint64_t)p->kstack+KSTK)&~15ull,p); __asm__ volatile("cli"); sched_set_fsbase(p->fsbase); __asm__ volatile("fxrstor (%0)"::"r"(j->fx));
    long rc=user_resume(&j->r,&p->kctx); sched_set_space(0,0,0); kfree(j); finish(p,rc); }
static long lx_fork(proc_t *p,sysregs_t *r,uint64_t flags,uint64_t stack,uint64_t ctid){ uint64_t tfs=((proc_t*)sched_proc())->fsbase;
    int k=-1; for(int i=0;i<16;i++) if(!kids[i].used){ k=i; break; } if(k<0||nprocs>=8) return -11;
    proc_t *c=kzalloc(sizeof *c); fjob_t *j=kmalloc(sizeof *j+16); if(!c||!j){ if(c) kfree(c); if(j) kfree(j); return -12; }
    memcpy(c,p,sizeof *c); c->pg=kzalloc(UPG*8); c->leader=0; c->nth=0; memset(c->tids,0,sizeof c->tids); c->ctid=0; c->exit_req=-1; memset(c->fd,0xFF,sizeof c->fd); c->pid=0; c->tty=0; c->kstack=kmalloc(KSTK); c->cr3=vmm_new_space(); nprocs++;
    bool ok=c->pg&&c->kstack&&c->cr3; for(uint64_t i=0;i<UPG&&ok;i++) if(p->pg[i]){ if(!map_page(c,UBASE+(i<<12))) ok=false; else memcpy((void*)(g_boot.hhdm+c->pg[i]),(void*)(g_boot.hhdm+p->pg[i]),4096); }
    if(!ok){ user_proc_free(c); kfree(j); return -12; }
    for(int i=0;i<NFD;i++) if(p->fd[i]>=0){ c->fd[i]=p->fd[i]; OF[p->fd[i]].ref++; }
    if(p->tty){ c->tty=1; tty_procs++; }
    c->fsbase=tfs; j->r=*r; j->r.rax=0; if(stack) j->r.rsp=stack; j->p=c; __asm__ volatile("fxsave (%0)"::"r"(j->fx):"memory");
    int id=sched_spawn(c->name,fork_thread,j); __asm__ volatile("cli"); if(id<0){ user_proc_free(c); kfree(j); return -11; }
    c->pid=100+id; kids[k].used=true; kids[k].done=false; kids[k].pid=c->pid; kids[k].ppid=p->pid; kids[k].status=0;
    if((flags&0x01000000)&&ctid>=UBASE&&ctid+4<=UEND&&c->pg[(ctid-UBASE)>>12]){ int32_t t=c->pid; poke(c,ctid,&t,4); }
    return c->pid; }
/* thread: ayni adres alani ve dosya tablosu (lider), kendi yigini */
static void thread_run(void *a){ fjob_t *j=a; proc_t *t=j->p, *l=t->leader; t->pid=100+sched_self();
    sched_set_space(t->cr3,((uint64_t)t->kstack+KSTK)&~15ull,t); __asm__ volatile("cli"); sched_set_fsbase(t->fsbase); __asm__ volatile("fxrstor (%0)"::"r"(j->fx));
    user_resume(&j->r,&t->kctx); __asm__ volatile("cli");
    if(t->ctid>=UBASE&&t->ctid+4<=UEND&&l->pg[(t->ctid-UBASE)>>12]){ int32_t z=0; poke(l,t->ctid,&z,4); sched_wake(l->cr3,t->ctid,8); }
    sched_set_space(0,0,0); kfree(j); thread_free(t); __asm__ volatile("sti"); }
static long lx_thread(proc_t *l,sysregs_t *r,uint64_t flags,uint64_t stack,uint64_t ptid,uint64_t ctid,uint64_t tls){
    int k=-1; for(int i=0;i<12;i++) if(!l->tids[i]){ k=i; break; } if(k<0||!stack) return -11;
    proc_t *t=kzalloc(sizeof *t); fjob_t *j=kmalloc(sizeof *j+16); if(t) t->kstack=kmalloc(KSTK); if(!t||!j||!t->kstack){ if(t){ if(t->kstack) kfree(t->kstack); kfree(t); } if(j) kfree(j); return -12; }
    t->leader=l; t->cr3=l->cr3; t->pg=l->pg; memset(t->fd,0xFF,sizeof t->fd); memcpy(t->name,l->name,16); t->exit_req=-1;
    t->fsbase=(flags&0x80000)?tls:((proc_t*)sched_proc())->fsbase; t->ctid=(flags&0x200000)?ctid:0;
    j->r=*r; j->r.rax=0; j->r.rsp=stack; j->p=t; __asm__ volatile("fxsave (%0)"::"r"(j->fx):"memory");
    int id=sched_spawn(l->name,thread_run,j); __asm__ volatile("cli"); if(id<0){ kfree(t->kstack); kfree(t); kfree(j); return -11; }
    t->pid=100+id; l->tids[k]=t->pid; l->nth++; int32_t tid=t->pid;
    if((flags&0x100000)&&ptid>=UBASE&&ptid+4<=UEND&&l->pg[(ptid-UBASE)>>12]) poke(l,ptid,&tid,4);
    return tid; }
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
    { uint64_t *t=p->pg; p->pg=np->pg; np->pg=t; }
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
static void proc_touch(proc_t *p,const char *path){ int pn=fs_lookup("/proc",0); if(!strncmp(path,"/proc",5)||(pn>=0&&(p->cwd==pn||(fs_node(p->cwd)&&fs_node(p->cwd)->parent==pn)))) procfs_update(); }
static long lx_open(proc_t *p,uint64_t upath,int flags){ char path[96]; if(ucopystr(path,sizeof path,upath)) return -14; proc_touch(p,path);
    if(!strcmp(path,"/dev/null")) return fd_put(p,6,-1,flags,0); if(!strcmp(path,"/dev/tty")) return -6;
    int nd=fs_lookup(path,p->cwd);
    if(nd<0){ if(!(flags&0100)) return -2; nd=fs_create(path,p->cwd,false); if(nd<0) return -13; }
    else if((flags&0300)==0300) return -17; fsnode_t *f=fs_node(nd); if(!f) return -2; if((flags&0200000)&&!f->dir) return -20; if(f->dir&&(flags&3)) return -21;
    if((flags&3)&&!users_can_write(nd)) return -13; if((flags&01000)&&(flags&3)) if(fs_write(nd,"",0,false)) return -13;
    return fd_put(p,3,nd,flags,0); }
static long lx_pipe(proc_t *p,uint64_t uf,int flags){ if(!in_user(uf,8)) return -14; pipe_t *q=kzalloc(sizeof *q); if(!q) return -12; q->readers=q->writers=1;
    long r=fd_put(p,4,-1,flags&02000000,q); if(r<0){ kfree(q); return r; } long w=fd_put(p,5,-1,(flags&02000000)|1,q); if(w<0){ q->writers=0; of_drop(p->fd[r]); p->fd[r]=-1; return w; } ((int*)uf)[0]=(int)r; ((int*)uf)[1]=(int)w; return 0; }
static long lx_write(proc_t *p,uint64_t n,uint64_t b,uint64_t len){ ofile_t *d=fd_get(p,n); if(!d) return -9; if(!ubuf(b,len)) return -14;
    if(d->type==2||(d->type==1&&p->tty)){ if(p->out) p->out((const char*)b,len); return (long)len; }
    if(d->type==6) return (long)len;
    if(d->type>=7) return sock_send(d,b,len,0,0);
    if(d->type==5){ pipe_t *q=d->pipe; uint64_t done=0; while(done<len){ if(!q->readers) return -32; if(q->count<4096){ q->buf[(q->head+q->count)%4096]=((uint8_t*)b)[done++]; q->count++; } else { if(tty_kill&&p->tty) return -4; __asm__ volatile("sti;hlt;cli"); } } return (long)done; }
    if(d->type!=3||!(d->flags&3)) return -9; fsnode_t *f=fs_node(d->node); if(!f||f->dir) return -9; if(d->flags&02000) d->off=f->size; size_t off=d->off;
    if(off+len>FS_MAXFILE) return -27; static const char zero[512]; while(f->size<off){ size_t c=off-f->size<512?off-f->size:512; if(fs_write(d->node,zero,c,true)) return -28; }
    size_t in=off<f->size?f->size-off:0; if(in>len) in=len; if(in){ if(!users_can_write(d->node)) return -13; memcpy(f->data+off,(void*)b,in); }
    if(len>in && fs_write(d->node,(void*)(b+in),len-in,true)) return -28; d->off+=len; return (long)len; }
static long lx_read(proc_t *p,uint64_t n,uint64_t b,uint64_t len){ ofile_t *d=fd_get(p,n); if(!d) return -9; if(!ubuf(b,len)) return -14;
    if(d->type==6) return 0;
    if(d->type>=7) return sock_recv(p,d,b,len,0,0,0);
    if(d->type==1||(d->type==2&&p->tty)){ if(!p->tty) return 0; while(!tin_n&&!tin_eof){ if(nb(d)) return -11; if(!(tios.lflag&2)&&!tios.cc[6]) return 0; if(tty_kill) return -4; __asm__ volatile("sti;hlt;cli"); } size_t c=(size_t)tin_n<len?(size_t)tin_n:len; if(c){ memcpy((void*)b,tin,c); memmove(tin,tin+c,tin_n-c); tin_n-=(int)c; } else tin_eof=false; return (long)c; }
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
/* ---- soketler: TCP (ayni anda tek baglanti, yalniz istemci) ve UDP ---- */
static bool nb(ofile_t *o){ return o->flags&04000; }
static int sa_get(uint64_t va,uint64_t len,uint32_t *ip,uint16_t *port){ if(len<8||!in_user(va,8)) return -14; const uint8_t *a=(const uint8_t*)va; if(a[0]!=2) return -97; *port=(a[2]<<8)|a[3]; *ip=((uint32_t)a[4]<<24)|(a[5]<<16)|(a[6]<<8)|a[7]; return 0; }
static void sa_put(uint64_t va,uint64_t lenp,uint32_t ip,uint16_t port){ if(!va||!lenp||!in_user(lenp,4)) return; uint8_t a[16]={2,0,port>>8,port,ip>>24,ip>>16,ip>>8,ip}; uint32_t n=*(uint32_t*)lenp; if(n>16) n=16; if(in_user(va,n)) memcpy((void*)va,a,n); *(uint32_t*)lenp=16; }
static long lx_socket(proc_t *p,int dom,int type){ if(dom!=2) return -97; int t=type&15; if(t!=1&&t!=2) return -93; if(!net_present()) return -100;
    if(fs_lookup("/etc/resolv.conf",0)<0){ if(fs_lookup("/etc",0)<0) fs_create("/etc",0,true); int n=fs_create("/etc/resolv.conf",0,false); if(n>=0){ char l[48]; uint32_t d=net_getdns(); ksnprintf(l,sizeof l,"nameserver %u.%u.%u.%u\n",d>>24,d>>16&255,d>>8&255,d&255); fs_write(n,l,strlen(l),false); } }
    if(t==1&&!net_claim()) return -105; long fd=fd_put(p,t==1?7:8,0,2|(type&04000)|(type&02000000),0); if(fd<0&&t==1) net_release(); return fd; }
static long lx_connect(ofile_t *o,uint64_t va,uint64_t len){ uint32_t ip; uint16_t port; int r=sa_get(va,len,&ip,&port); if(r) return r;
    if(o->type==8){ o->off=ip; o->pipe=(void*)(uint64_t)port; return 0; }
    if(o->node) return -106; __asm__ volatile("sti"); r=tcp_connect(ip,port); __asm__ volatile("cli"); if(r) return r==-1?-101:-111; o->node=1; o->off=ip; o->pipe=(void*)(uint64_t)port; return 0; }
static long sock_send(ofile_t *o,uint64_t b,uint64_t len,uint64_t to,uint64_t tolen){
    if(!ubuf(b,len)) return -14;
    if(o->type==7){ if(!o->node) return -107; __asm__ volatile("sti"); int r=tcp_send((const void*)b,(int)len); __asm__ volatile("cli"); return r?-32:(long)len; }
    uint32_t ip=(uint32_t)o->off; uint16_t port=(uint16_t)(uint64_t)o->pipe; if(to){ int r=sa_get(to,tolen,&ip,&port); if(r) return r; } if(!ip) return -89;
    __asm__ volatile("sti"); int r=net_udp_send(ip,(uint16_t)(40100+(o-OF)),port,(const void*)b,(int)len); __asm__ volatile("cli"); return r<0?-101:r; }
static long sock_recv(proc_t *p,ofile_t *o,uint64_t b,uint64_t len,int flags,uint64_t from,uint64_t fromlen){
    if(!ubuf(b,len)) return -14; bool dont=nb(o)||(flags&0x40); uint64_t t0=timer_ticks();
    for(;;){ if(o->type==7){ if(!o->node) return -107; __asm__ volatile("sti"); int n=tcp_ready()?tcp_recv((void*)b,(int)len,1):-1; __asm__ volatile("cli"); if(n>=0){ sa_put(from,fromlen,(uint32_t)o->off,(uint16_t)(uint64_t)o->pipe); return n; } if(n==-3) return -104; }
        else { uint32_t ip; uint16_t sp; int n=net_udp_recv((uint16_t)(40100+(o-OF)),(void*)b,(int)len,&ip,&sp); if(n>=0){ sa_put(from,fromlen,ip,sp); return n; } }
        if(dont) return -11; if(tty_kill&&p->tty) return -4; if(timer_ticks()-t0>60u*timer_hz()) return -110; __asm__ volatile("sti;hlt;cli"); } }
static long lx_msg(proc_t *p,ofile_t *o,uint64_t m,int flags,bool send){ if(!ubuf(m,56)) return -14; uint64_t *h=(uint64_t*)m; uint64_t name=h[0]; uint32_t nl=(uint32_t)h[1]; uint64_t iov=h[2], cnt=h[3]; if(cnt>16||!ubuf(iov,cnt*16)) return -22;
    if(send){ static uint8_t tmp[1500]; size_t n=0; for(uint64_t i=0;i<cnt;i++){ uint64_t base=((uint64_t*)iov)[i*2], l=((uint64_t*)iov)[i*2+1]; if(l>sizeof tmp-n||(l&&!ubuf(base,l))) return -90; if(l) memcpy(tmp+n,(void*)base,l); n+=l; }
        uint32_t ip=(uint32_t)o->off; uint16_t port=(uint16_t)(uint64_t)o->pipe; if(name){ int r=sa_get(name,nl,&ip,&port); if(r) return r; }
        __asm__ volatile("sti"); int r=o->type==7?(o->node&&!tcp_send(tmp,(int)n)?(int)n:-1):net_udp_send(ip,(uint16_t)(40100+(o-OF)),port,tmp,(int)n); __asm__ volatile("cli"); return r<0?-101:r; }
    for(uint64_t i=0;i<cnt;i++){ uint64_t base=((uint64_t*)iov)[i*2], l=((uint64_t*)iov)[i*2+1]; if(!l) continue; uint32_t namelen=nl; h[1]=(h[1]&~0xFFFFFFFFull)|16; long n=sock_recv(p,o,base,l,flags,name,name?m+8:0); if(n<0){ h[1]=(h[1]&~0xFFFFFFFFull)|namelen; } else h[6]&=~0xFFFFFFFFull; return n; }
    return 0; }
static int ready(proc_t *p,int fd){ ofile_t *o=fd_get(p,(uint64_t)(int64_t)fd); if(!o) return 0x20;
    switch(o->type){ case 1: return (p->tty?((tin_n||tin_eof)?1:0):1); case 2: return 4|(p->tty&&tin_n?1:0); case 4: return (o->pipe->count?1:0)|(!o->pipe->writers?0x10:0); case 5: return o->pipe->count<4096?4:0;
        case 7: { if(!o->node) return 4; __asm__ volatile("sti"); int r=tcp_ready(); __asm__ volatile("cli"); return (r?1:0)|4; } case 8: return (net_udp_recv((uint16_t)(40100+(o-OF)),0,0,0,0)>=0?1:0)|4; default: return 5; } }
static long lx_poll(proc_t *p,uint64_t fds,uint64_t n,long ms){ if(n>64||(n&&!ubuf(fds,n*8))) return -22; uint64_t end=timer_ticks()+(ms>0?(uint64_t)(ms*timer_hz()+999)/1000:0);
    for(;;){ long got=0; for(uint64_t i=0;i<n;i++){ uint8_t *e=(uint8_t*)fds+i*8; int fd=*(int*)e; uint16_t ev=*(uint16_t*)(e+4), rv=fd<0?0:(uint16_t)(ready(p,fd)&(ev|0x38)); *(uint16_t*)(e+6)=rv; if(rv) got++; }
        if(got||ms==0||(ms>0&&timer_ticks()>=end)) return got; if((tty_kill&&p->tty)||p->exit_req>=0) return -4; __asm__ volatile("sti;hlt;cli"); } }
static long lx_select(proc_t *p,int n,uint64_t rd,uint64_t wr,uint64_t ex,long ms){ if(n<0||n>64) n=64; if((rd&&!ubuf(rd,8))||(wr&&!ubuf(wr,8))||(ex&&!ubuf(ex,8))) return -14; uint64_t r0=rd?*(uint64_t*)rd:0, w0=wr?*(uint64_t*)wr:0, end=timer_ticks()+(ms>0?(uint64_t)(ms*timer_hz()+999)/1000:0);
    for(;;){ uint64_t ro=0,wo=0; long got=0; for(int i=0;i<n;i++){ bool wantr=r0>>i&1, wantw=w0>>i&1; if(!wantr&&!wantw) continue; int m=ready(p,i); if(wantr&&(m&0x19)){ ro|=1ull<<i; got++; } if(wantw&&(m&4)){ wo|=1ull<<i; got++; } }
        if(got||ms==0||(ms>0&&timer_ticks()>=end)){ if(rd) *(uint64_t*)rd=ro; if(wr) *(uint64_t*)wr=wo; if(ex) *(uint64_t*)ex=0; return got; } if((tty_kill&&p->tty)||p->exit_req>=0) return -4; __asm__ volatile("sti;hlt;cli"); } }
static long lx_ioctl(proc_t *p,uint64_t fd,uint64_t req,uint64_t arg){ ofile_t *o=fd_get(p,fd); if(!o) return -9; if(!p->tty||(o->type!=1&&o->type!=2)) return -25;
    switch(req){ case 0x5401: if(!ubuf(arg,sizeof tios)) return -14; memcpy((void*)arg,&tios,sizeof tios); return 0;
        case 0x5402: case 0x5403: case 0x5404: if(!ubuf(arg,sizeof tios)) return -14; memcpy(&tios,(void*)arg,sizeof tios); if(req==0x5404) tin_n=0; return 0;
        case 0x5413: { if(!ubuf(arg,8)) return -14; uint16_t w[4]={win_rows,win_cols,0,0}; memcpy((void*)arg,w,8); return 0; }
        default: return -25; } }

long linux_syscall(sysregs_t *r){
    proc_t *t=sched_proc(); if(!t) return -38; proc_t *p=me(); uint64_t a=r->rdi,b=r->rsi,c=r->rdx,d=r->r10,e=r->r8,f=r->r9; char path[96];
    if(p->tty&&tty_kill){ if(t!=p){ p->exit_req=130; user_return(&t->kctx,0); } user_return(&p->kctx,130); }
    if(p->exit_req>=0){ if(t!=p) user_return(&t->kctx,0); user_return(&p->kctx,p->exit_req); }
    switch(r->rax){
    case 0: return lx_read(p,a,b,c);
    case 1: return lx_write(p,a,b,c);
    case 2: return lx_open(p,a,(int)b);
    case 257: return lx_open(p,b,(int)c);
    case 3: { if(!fd_get(p,a)) return -9; of_drop(p->fd[a]); p->fd[a]=-1; return 0; }
    case 22: return lx_pipe(p,a,0);
    case 293: return lx_pipe(p,a,(int)b);
    case 56: if(a&0x10000) return lx_thread(p,r,a,b,c,d,e); return lx_fork(p,r,a,b,d);   /* thread yok */
    case 57: case 58: return lx_fork(p,r,0,0,0);
    case 59: return lx_exec(p,r,a,b,c);
    case 61: return lx_wait(p,(long)(int)a,b,(int)c);
    case 82: case 264: case 316: { char to[96]; if(ucopystr(path,sizeof path,r->rax==82?a:b)||ucopystr(to,sizeof to,r->rax==82?b:d)) return -14; int nd=fs_lookup(path,p->cwd); if(nd<0) return -2; return fs_rename(nd,to,p->cwd)?-13:0; }
    case 95: return 022;
    case 105: case 106: case 109: case 280: return 0;
    case 111: return p->pid;
    case 157: case 267: case 302: case 334: return -38;
    case 269: case 439: { if(ucopystr(path,sizeof path,b)) return -14; return fs_lookup(path,p->cwd)<0?-2:0; }
    case 4: case 6: { if(ucopystr(path,sizeof path,a)) return -14; proc_touch(p,path); int nd=fs_lookup(path,p->cwd); if(nd<0) return -2; if(!ubuf(b,sizeof(lstat_t))) return -14; fill_stat((lstat_t*)b,nd); return 0; }
    case 5: { ofile_t *x=fd_get(p,a); if(!x) return -9; if(!ubuf(b,sizeof(lstat_t))) return -14; fill_stat((lstat_t*)b,x->type==3?x->node:-1); if(x->type==4||x->type==5) ((lstat_t*)b)->mode=0010600; return 0; }
    case 262: { if(ucopystr(path,sizeof path,b)) return -14; proc_touch(p,path); int nd; if(!path[0]&&(d&0x1000)){ ofile_t *x=fd_get(p,a); if(!x) return -9; nd=x->type==3?x->node:-1; } else { nd=fs_lookup(path,p->cwd); if(nd<0) return -2; } if(!ubuf(c,sizeof(lstat_t))) return -14; fill_stat((lstat_t*)c,nd); return 0; }
    case 7: return lx_poll(p,a,b,(long)(int)c);
    case 8: { ofile_t *x=fd_get(p,a); if(!x) return -9; if(x->type!=3) return -29; fsnode_t *n=fs_node(x->node); int64_t o=(int64_t)b+(c==1?(int64_t)x->off:c==2?(int64_t)n->size:0); if(o<0||o>(int64_t)FS_MAXFILE) return -22; x->off=(size_t)o; return o; }
    case 9: return lx_mmap(p,a,b,(int)d,e,f);
    case 10: case 11: case 13: case 14: case 28: case 131: case 273: return 0;
    case 12: { if(a>=p->brk0&&a<p->mmap_top){ for(uint64_t v=(p->brk+4095)&~4095ull;v<a;v+=4096){ if(!map_page(p,v)) return (long)p->brk; memset((void*)(g_boot.hhdm+p->pg[(v-UBASE)>>12]),0,4096); } p->brk=a; } return (long)p->brk; }
    case 16: return lx_ioctl(p,a,b,c);
    case 17: { ofile_t *x=fd_get(p,a); if(!x||x->type!=3) return -9; size_t old=x->off; x->off=d; long n=lx_read(p,a,b,c); x->off=old; return n; }
    case 19: case 20: { if(c>64||!ubuf(b,c*16)) return -22; long tot=0; for(uint64_t i=0;i<c;i++){ uint64_t base=((uint64_t*)b)[i*2], len=((uint64_t*)b)[i*2+1]; if(!len) continue; long n=r->rax==20?lx_write(p,a,base,len):lx_read(p,a,base,len); if(n<0) return tot?tot:n; tot+=n; if((uint64_t)n<len) break; } return tot; }
    case 21: { if(ucopystr(path,sizeof path,a)) return -14; return fs_lookup(path,p->cwd)<0?-2:0; }
    case 32: { int i=fd_new(p,0); return i<0?-24:fd_dup(p,a,i,false); }
    case 33: return fd_dup(p,a,(int)b,false);
    case 292: return fd_dup(p,a,(int)b,c&02000000);
    case 35: case 230: { uint64_t req=r->rax==35?a:c; if(!ubuf(req,16)) return -14; uint64_t ms=((uint64_t*)req)[0]*1000+((uint64_t*)req)[1]/1000000; if(ms>60000) ms=60000; uint64_t t=timer_ticks()+(ms*timer_hz()+999)/1000; while(timer_ticks()<t) __asm__ volatile("sti;hlt;cli"); return 0; }
    case 39: return p->pid;
    case 186: return t->pid;
    case 218: t->ctid=a; return t->pid;
    case 40: return -38;
    case 60: if(t!=p) user_return(&t->kctx,0); user_return(&p->kctx,(long)(int)a); return 0;
    case 231: if(t!=p){ p->exit_req=(int)(a&255); user_return(&t->kctx,0); } user_return(&p->kctx,(long)(int)a); return 0;
    case 202: { int op=b&127; if(!ubuf(a,4)) return -14;
        if(op==1||op==10) return sched_wake(p->cr3,a,(int)c);
        if(op!=0&&op!=9) return 0; if(*(volatile uint32_t*)a!=(uint32_t)c) return -11;
        uint64_t tk=timer_hz()/10; if(op==0&&d&&ubuf(d,16)){ uint64_t w=((uint64_t*)d)[0]*timer_hz()+((uint64_t*)d)[1]*timer_hz()/1000000000ull; if(w<tk) tk=w; }
        sched_block(p->cr3,a,tk); return 0; }   /* sahte uyanma serbest */
    case 24: sched_yield(); return 0;
    case 41: return lx_socket(p,(int)a,(int)b);
    case 42: { ofile_t *o=fd_get(p,a); return o&&o->type>=7?lx_connect(o,b,c):-88; }
    case 44: { ofile_t *o=fd_get(p,a); return o&&o->type>=7?sock_send(o,b,c,e,f):-88; }
    case 45: { ofile_t *o=fd_get(p,a); return o&&o->type>=7?sock_recv(p,o,b,c,(int)d,e,f):-88; }
    case 46: case 47: { ofile_t *o=fd_get(p,a); return o&&o->type>=7?lx_msg(p,o,b,(int)c,r->rax==46):-88; }
    case 307: { ofile_t *o=fd_get(p,a); if(!o||o->type<7) return -88; if(c>8||!ubuf(b,c*64)) return -22; uint64_t i=0; for(;i<c;i++){ long n=lx_msg(p,o,b+i*64,(int)d,true); if(n<0) return i?(long)i:n; *(uint32_t*)(b+i*64+56)=(uint32_t)n; } return (long)i; }
    case 48: case 49: case 54: return fd_get(p,a)?0:-9;
    case 50: case 43: case 288: return -95;   /* sunucu soketi yok */
    case 55: if(e&&ubuf(f,4)&&*(uint32_t*)f>=4&&ubuf(e,4)){ *(int*)e=0; *(uint32_t*)f=4; } return 0;
    case 51: sa_put(b,c,net_getip(),40000); return 0;
    case 52: { ofile_t *o=fd_get(p,a); if(!o||o->type<7||!o->off) return -107; sa_put(b,c,(uint32_t)o->off,(uint16_t)(uint64_t)o->pipe); return 0; }
    case 271: { long ms=-1; if(c){ if(!ubuf(c,16)) return -14; ms=((long*)c)[0]*1000+((long*)c)[1]/1000000; } return lx_poll(p,a,b,ms); }
    case 23: { long ms=-1; if(e){ if(!ubuf(e,16)) return -14; ms=((long*)e)[0]*1000+((long*)e)[1]/1000; } return lx_select(p,(int)a,b,c,d,ms); }
    case 270: { long ms=-1; if(e){ if(!ubuf(e,16)) return -14; ms=((long*)e)[0]*1000+((long*)e)[1]/1000000; } return lx_select(p,(int)a,b,c,d,ms); }
    case 76: case 77: { int nd; if(r->rax==77){ ofile_t *x=fd_get(p,a); if(!x||x->type!=3||!(x->flags&3)) return -9; nd=x->node; } else { if(ucopystr(path,sizeof path,a)) return -14; nd=fs_lookup(path,p->cwd); } fsnode_t *fn=nd<0?0:fs_node(nd); if(!fn||fn->dir) return -2; if(b>FS_MAXFILE) return -27; if(!users_can_write(nd)) return -13;
        static const char z[512]; while(fn->size<b){ size_t k=b-fn->size<512?b-fn->size:512; if(fs_write(nd,z,k,true)) return -28; } fn->size=b; return 0; }
    case 74: case 75: return 0;
    case 63: { if(!ubuf(a,390)) return -14; char *u=(char*)a; memset(u,0,390); strcpy(u,"Linux"); strcpy(u+65,"orbix"); strcpy(u+130,"5.15.0-orbix-compat"); strcpy(u+195,"ORBIX " ORBIX_VERSION); strcpy(u+260,"x86_64"); return 0; }
    case 72: { ofile_t *x=fd_get(p,a); if(!x) return -9; if(b==0||b==1030){ int i=fd_new(p,(int)c<NFD?(int)c:0); return i<0?-24:fd_dup(p,a,i,b==1030); } if(b==1) return p->cloexec>>a&1; if(b==2){ if(c&1) p->cloexec|=1u<<a; else p->cloexec&=~(1u<<a); return 0; } return b==3?x->flags:0; }
    case 79: { char t[96]; fs_path(p->cwd,t,sizeof t); size_t n=strlen(t)+1; if(n>b) return -34; if(!ubuf(a,n)) return -14; memcpy((void*)a,t,n); return (long)n; }
    case 80: { if(ucopystr(path,sizeof path,a)) return -14; proc_touch(p,path); int nd=fs_lookup(path,p->cwd); if(nd<0) return -2; if(!fs_node(nd)->dir) return -20; p->cwd=nd; return 0; }
    case 83: case 258: { if(ucopystr(path,sizeof path,r->rax==83?a:b)) return -14; if(fs_lookup(path,p->cwd)>=0) return -17; return fs_create(path,p->cwd,true)<0?-13:0; }
    case 84: case 87: case 263: { if(ucopystr(path,sizeof path,r->rax==263?b:a)) return -14; int nd=fs_lookup(path,p->cwd); if(nd<0) return -2; return fs_remove(nd)?-13:0; }
    case 96: { if(!ubuf(a,16)) return -14; ((uint64_t*)a)[0]=timer_ticks()/timer_hz(); ((uint64_t*)a)[1]=0; return 0; }
    case 102: case 104: case 107: case 108: return p->uid;
    case 110: { for(int i=0;i<16;i++) if(kids[i].used&&kids[i].pid==p->pid) return kids[i].ppid; return 1; }
    case 158: { if(a!=0x1002) return -22; if(b>=0x800000000000ull) return -1; t->fsbase=b; sched_set_fsbase(b); return 0; }
    case 201: { long t=(long)(timer_ticks()/timer_hz()); if(a){ if(!ubuf(a,8)) return -14; *(long*)a=t; } return t; }
    case 217: return lx_getdents(p,a,b,c);
    case 228: { if(!ubuf(b,16)) return -14; uint64_t t=timer_ticks(); ((uint64_t*)b)[0]=t/timer_hz(); ((uint64_t*)b)[1]=(t%timer_hz())*(1000000000ull/timer_hz()); return 0; }
    case 318: { if(!ubuf(a,b)) return -14; for(uint64_t i=0;i<b;i++) ((uint8_t*)a)[i]=(uint8_t)(rdtsc()>>3)^(uint8_t)(i*37); return (long)b; }
    default: kprintf("[linux] unimplemented syscall %lu\n",r->rax); return -38; }
}
