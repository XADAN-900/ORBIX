#include "orbix.h"
/* Userspace (ring 3): ELF64 yukleyici + int 0x80 sistem cagrilari. Tek ortak adres alani, ayni anda tek kullanici islemi (calisana kadar bekler).
   Bellek korumasi: kullanici sayfalari U/S bitiyle isaretlidir, cekirdek sayfalari kullaniciya kapali. Pencere: 11 win_open 12 win_rect 13 win_text 14 present 15 win_event. Sistem cagrilari: 1 write 2 exit 3 getpid 4 uptime 5 readfile 6 writefile 7 beep 8 sleep_ms 9 getargs 10 http_get. Ag/cizim sistem cagrisi YOK. */
#define UBASE 0x400000ull
#define UEND  0x800000ull
typedef struct { uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax,rip,cs,rflags,rsp,ss; } sysregs_t;
extern long user_enter(uint64_t entry,uint64_t stack,uint64_t *kctx); extern void user_return(uint64_t *kctx,long code);
bool vmm_map_user(uint64_t va,uint64_t phys,bool w); void vmm_unmap_user(uint64_t va); void pmm_free_page(uint64_t phys);
static char uargs[160]; void user_set_args(const char *a){ size_t i=0; while(a&&a[i]&&i<sizeof uargs-1){ uargs[i]=a[i]; i++; } uargs[i]=0; }
static bool active; typedef struct { uint8_t *e; size_t n; char name[16]; } bg_t; static bg_t bgj;
static void bg_thread(void *a){ (void)a; int code=0; kprintf("[user] gui %s start\n",bgj.name); int r=user_run(bgj.e,bgj.n,&code); kprintf("[user] gui %s exit r=%d code=%d\n",bgj.name,r,code); g_win[W_APP].open=false; }
int user_run_bg(const uint8_t *elf,size_t n,const char *name){ if(active) return -9; bgj.e=(uint8_t*)elf; bgj.n=n; strncpy(bgj.name,name,15); bgj.name[15]=0; app_reset(); return sched_spawn("gui-app",bg_thread,0)<0?-8:0; }
static uint64_t kctx; static bool active; static uint64_t upages[1100], uva[1100]; static int nup; static void (*uout)(const char*,size_t);
void user_set_output(void (*f)(const char*,size_t)){ uout=f; }
bool user_active(void){ return active; }
static bool in_user(uint64_t p,uint64_t n){ return p>=UBASE&&p+n<=UEND&&p+n>=p; }
static void cleanup(void){ for(int i=0;i<nup;i++){ vmm_unmap_user(uva[i]); pmm_free_page(upages[i]); } nup=0; }
static bool map_page(uint64_t va){ for(int i=0;i<nup;i++) if(uva[i]==va) return true; if(nup>=1100) return false; uint64_t pg=pmm_alloc_page(); if(!pg) return false;
    if(!vmm_map_user(va,pg,true)){ pmm_free_page(pg); return false; } upages[nup]=pg; uva[nup++]=va; return true; }
static int ucopystr(char *d,size_t cap,uint64_t va){ for(size_t i=0;i<cap;i++){ if(!in_user(va+i,1)) return -1; d[i]=*(const char*)(va+i); if(!d[i]) return 0; } return -1; }
long user_syscall(sysregs_t *r){
    switch(r->rax){
    case 1: { uint64_t b=r->rsi,n=r->rdx; if(r->rdi!=1&&r->rdi!=2) return -1; if(n>4096||!in_user(b,n)) return -2; if(uout) uout((const char*)b,n); return (long)n; }
    case 2: user_return(&kctx,(long)(int)r->rdi); return 0;
    case 3: return 100;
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
    case 9: { /* getargs(buf,cap) -> length */ uint64_t b=r->rdi,cap=r->rsi; size_t n=strlen(uargs); if(!in_user(b,cap)||cap==0) return -2; if(n>=cap) n=cap-1; memcpy((void*)b,uargs,n); ((char*)b)[n]=0; return (long)n; }
    case 10: { /* http_get(url,buf,cap) -> body bytes, <0 error (http:// only) */
        char u[160]; if(ucopystr(u,sizeof u,r->rdi)) return -2; uint64_t b=r->rsi,cap=r->rdx; if(cap>(256<<10)||!in_user(b,cap)) return -2;
        static uint8_t hb[256<<10]; char er[64]; int st=0; kprintf("[user] http_get %s\n",u); __asm__ volatile("sti"); int n=http_get(u,hb,(int)cap,&st,er,sizeof er); if(n<0){ kprintf("[user] http_get failed: %s\n",er); return -7; } memcpy((void*)b,hb,n); kprintf("[user] http_get ok %d bytes status %d\n",n,st); return n; }
    case 11: { char t[48]; if(ucopystr(t,sizeof t,r->rdi)) return -2; return app_open(t,(int)r->rsi,(int)r->rdx); }
    case 12: { /* win_rect(x,y,w,h,color): r10=color via rcx slot -> use r10 */ app_rect((int)r->rdi,(int)r->rsi,(int)r->rdx,(int)r->r10,(uint32_t)r->r8); return 0; }
    case 13: { char t[96]; if(ucopystr(t,sizeof t,r->rdx)) return -2; app_text((int)r->rdi,(int)r->rsi,(uint32_t)r->r8,t); return 0; }
    case 14: return 0; /* present: pencere her karede arka tampondan okur */
    case 15: return app_event();
    default: return -38; }
}
void user_kill(int vec,uint64_t rip,uint64_t cr2){ kprintf("[user] process killed by exception #%d at rip=%lx addr=%lx\n",vec,rip,cr2); user_return(&kctx,-1000-vec); }
/* donus: 0 basarili (code dolu), <0 yukleme hatasi */
int user_run(const uint8_t *elf,size_t n,int *code){
    if(active) return -9; if(n<64||memcmp(elf,"\x7f""ELF",4)||elf[4]!=2||elf[5]!=1) return -1;
    uint16_t type=*(uint16_t*)(elf+16), mach=*(uint16_t*)(elf+18); if(type!=2||mach!=62) return -2;
    uint64_t entry=*(uint64_t*)(elf+24), phoff=*(uint64_t*)(elf+32); uint16_t phes=*(uint16_t*)(elf+54), phn=*(uint16_t*)(elf+56);
    nup=0; bool ok=true;
    for(int i=0;i<phn&&ok;i++){ const uint8_t *ph=elf+phoff+(size_t)i*phes; if(phoff+(size_t)(i+1)*phes>n){ ok=false; break; } if(*(uint32_t*)ph!=1) continue;
        uint64_t off=*(uint64_t*)(ph+8), va=*(uint64_t*)(ph+16), fsz=*(uint64_t*)(ph+32), msz=*(uint64_t*)(ph+40);
        if(va<UBASE||va+msz>UEND-0x10000||off+fsz>n||fsz>msz){ ok=false; break; }
        for(uint64_t p=va&~4095ull;p<va+msz;p+=4096) if(!map_page(p)){ ok=false; break; }
        if(!ok) break; for(uint64_t k=0;k<fsz;k++){ uint64_t a=va+k; uint64_t ph_=0; for(int j=0;j<nup;j++) if(uva[j]==(a&~4095ull)){ ph_=upages[j]; break; } *((uint8_t*)(g_boot.hhdm+ph_+(a&4095)))=elf[off+k]; } }
    for(uint64_t p=UEND-0x8000;p<UEND&&ok;p+=4096) if(!map_page(p)) ok=false;
    if(!ok||entry<UBASE||entry>=UEND){ cleanup(); return -3; }
    active=true; long rc=user_enter(entry,UEND-16,&kctx); active=false; cleanup(); *code=(int)rc; return 0; }
