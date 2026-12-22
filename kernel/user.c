#include "orbix.h"
/* Userspace (ring 3): ELF64 yukleyici + int 0x80 sistem cagrilari. Her surecin kendi adres alani ve cekirdek yigini var; 8 surece kadar es zamanli (bg/gui), 'run' bitene kadar bekler.
   Bellek korumasi: kullanici sayfalari U/S bitiyle isaretlidir, cekirdek sayfalari kullaniciya kapali. Pencere: 11 win_open 12 win_rect 13 win_text 14 present 15 win_event. Sistem cagrilari: 1 write 2 exit 3 getpid 4 uptime 5 readfile 6 writefile 7 beep 8 sleep_ms 9 getargs 10 http_get. Ag/cizim sistem cagrisi YOK. */
#define UBASE 0x400000ull
#define UEND  0x800000ull
typedef struct { uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax,rip,cs,rflags,rsp,ss; } sysregs_t;
extern long user_enter(uint64_t entry,uint64_t stack,uint64_t *kctx); extern void user_return(uint64_t *kctx,long code);
#define UPG ((UEND-UBASE)>>12)
#define KSTK (64*1024)
typedef struct { uint64_t cr3,kctx; uint64_t pg[UPG]; uint8_t *kstack; void (*out)(const char*,size_t); char args[160]; char name[16]; } proc_t;
static char uargs[160]; void user_set_args(const char *a){ size_t i=0; while(a&&a[i]&&i<sizeof uargs-1){ uargs[i]=a[i]; i++; } uargs[i]=0; }
static void (*uout)(const char*,size_t); static proc_t *win_owner; static int nprocs;
void user_set_output(void (*f)(const char*,size_t)){ uout=f; }
static proc_t *me(void){ return sched_proc(); }
bool user_active(void){ return me()!=0; }
int user_count(void){ return nprocs; }
void user_proc_free(void *v){ proc_t *p=v; uint64_t fl=irq_save(); if(win_owner==p){ win_owner=0; g_win[W_APP].open=false; } for(uint64_t i=0;i<UPG;i++) if(p->pg[i]) pmm_free_page(p->pg[i]); if(p->cr3) vmm_free_space(p->cr3); kfree(p->kstack); kfree(p); nprocs--; irq_restore(fl); }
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
/* ELF'i yeni bir adres alanina yukler (calistirmaz). <0 hata */
static int load(const uint8_t *elf,size_t n,const char *name,proc_t **out,uint64_t *entry_out){
    if(n<64||memcmp(elf,"\x7f""ELF",4)||elf[4]!=2||elf[5]!=1) return -1;
    uint16_t type=*(uint16_t*)(elf+16), mach=*(uint16_t*)(elf+18); if(type!=2||mach!=62) return -2;
    uint64_t entry=*(uint64_t*)(elf+24), phoff=*(uint64_t*)(elf+32); uint16_t phes=*(uint16_t*)(elf+54), phn=*(uint16_t*)(elf+56);
    proc_t *p=kzalloc(sizeof *p); if(!p) return -3; p->kstack=kmalloc(KSTK); p->cr3=vmm_new_space(); nprocs++; if(!p->kstack||!p->cr3){ user_proc_free(p); return -3; }
    bool ok=true;
    for(int i=0;i<phn&&ok;i++){ if(phoff+(size_t)(i+1)*phes>n){ ok=false; break; } const uint8_t *ph=elf+phoff+(size_t)i*phes; if(*(uint32_t*)ph!=1) continue;
        uint64_t off=*(uint64_t*)(ph+8), va=*(uint64_t*)(ph+16), fsz=*(uint64_t*)(ph+32), msz=*(uint64_t*)(ph+40);
        if(va<UBASE||va>UEND||msz>UEND-0x10000||va+msz>UEND-0x10000||off>n||fsz>n-off||fsz>msz){ ok=false; break; }
        for(uint64_t v=va&~4095ull;v<va+msz;v+=4096) if(!map_page(p,v)){ ok=false; break; }
        if(!ok) break; for(uint64_t k=0;k<fsz;k++){ uint64_t a=va+k; *((uint8_t*)(g_boot.hhdm+p->pg[(a-UBASE)>>12]+(a&4095)))=elf[off+k]; } }
    for(uint64_t v=UEND-0x8000;v<UEND&&ok;v+=4096) if(!map_page(p,v)) ok=false;
    if(!ok||entry<UBASE||entry>=UEND){ user_proc_free(p); return -3; }
    memcpy(p->args,uargs,sizeof p->args); strncpy(p->name,name,15); p->out=uout; *out=p; *entry_out=entry; return 0; }
static long enter(proc_t *p,uint64_t entry){ sched_set_space(p->cr3,((uint64_t)p->kstack+KSTK)&~15ull,p); long rc=user_enter(entry,UEND-16,&p->kctx); sched_set_space(0,0,0); return rc; }
/* donus: 0 basarili (code dolu), <0 yukleme hatasi */
int user_run(const uint8_t *elf,size_t n,int *code){ proc_t *p; uint64_t e; int r=load(elf,n,"run",&p,&e); if(r) return r; long rc=enter(p,e); user_proc_free(p); *code=(int)rc; return 0; }
typedef struct { proc_t *p; uint64_t entry; } job_t;
static void bg_thread(void *a){ job_t j=*(job_t*)a; kfree(a); char nm[16]; memcpy(nm,j.p->name,16); kprintf("[user] bg %s start pid %d\n",nm,100+sched_self()); long rc=enter(j.p,j.entry); user_proc_free(j.p); kprintf("[user] bg %s exit code=%d pid %d\n",nm,(int)rc,100+sched_self()); }
/* arka planda, digerleriyle es zamanli. >=0 pid, <0 hata */
int user_run_bg(const uint8_t *elf,size_t n,const char *name){ if(nprocs>=8) return -9; job_t *j=kmalloc(sizeof *j); if(!j) return -3; int r=load(elf,n,name,&j->p,&j->entry); if(r){ kfree(j); return r; }
    int id=sched_spawn(name,bg_thread,j); if(id<0){ user_proc_free(j->p); kfree(j); return -8; } return 100+id; }
