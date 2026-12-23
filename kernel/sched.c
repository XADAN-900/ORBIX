#include "orbix.h"
/* Cekirdek thread'leri: her thread kendi yigininda calisir, PIT kesmesinde (100 Hz) round-robin ile degistirilir.
   Userspace / ring 3 YOK; tum thread'ler ring 0'da calisir. Tek CPU. */
enum { TS_FREE, TS_READY, TS_RUN, TS_DEAD, TS_WAIT };
#define MAXT 24
#define STK (64*1024)
typedef struct { int state; uint64_t rsp; uint8_t *stack; char name[16]; uint64_t ticks; uint64_t counter; void (*fn)(void*); void *arg; uint64_t cr3,rsp0; void *proc; uint64_t waddr,wkey,until; uint64_t fsbase; uint8_t fx[512] __attribute__((aligned(16))); } th_t;
static th_t T[MAXT] __attribute__((aligned(16))); static int cur=0; static bool on=false;
volatile uint64_t g_sched_switches;
static uint64_t kcr3;
static void load_space(const th_t *t){ uint64_t c=t->cr3?t->cr3:kcr3,o; __asm__ volatile("mov %%cr3,%0":"=r"(o)); if(c!=o) __asm__ volatile("mov %0,%%cr3"::"r"(c):"memory"); arch_set_rsp0(t->rsp0); arch_wrmsr(0xC0000100,t->fsbase); }
static void fx_fresh(th_t *t){ memset(t->fx,0,512); t->fx[0]=0x7F; t->fx[1]=0x03; t->fx[24]=0x80; t->fx[25]=0x1F; t->fsbase=0; }
void sched_set_fsbase(uint64_t v){ T[cur].fsbase=v; arch_wrmsr(0xC0000100,v); }
void sched_set_space(uint64_t cr3,uint64_t rsp0,void *proc){ uint64_t fl=irq_save(); T[cur].cr3=cr3; T[cur].rsp0=rsp0; T[cur].proc=proc; fx_fresh(&T[cur]); __asm__ volatile("fxrstor (%0)"::"r"(T[cur].fx)); load_space(&T[cur]); irq_restore(fl); }
void *sched_proc(void){ return T[cur].proc; }
int sched_self(void){ return cur; }
extern void switch_to(uint64_t *old,uint64_t nw); extern void thread_start(void);

void sched_init(void){ __asm__ volatile("mov %%cr3,%0":"=r"(kcr3)); memset(T,0,sizeof T); T[0].state=TS_RUN; strcpy(T[0].name,"orbix-kernel"); cur=0; on=true; }
static void reap(void){ for(int i=1;i<MAXT;i++) if(T[i].state==TS_DEAD && i!=cur){ if(T[i].proc){ user_proc_free(T[i].proc); T[i].proc=0; } http_unlock(i); if(T[i].stack) kfree(T[i].stack); T[i].stack=0; T[i].state=TS_FREE; } }
int sched_spawn(const char *name,void (*fn)(void*),void *arg){
    __asm__ volatile("cli"); reap(); int id=-1; for(int i=1;i<MAXT;i++) if(T[i].state==TS_FREE){ id=i; break; }
    __asm__ volatile("sti"); if(id<0) return -1;
    uint8_t *st=kmalloc(STK); if(!st) return -1;
    uint64_t top=((uint64_t)st+STK)&~15ull; uint64_t *sp=(uint64_t*)top;
    *--sp=(uint64_t)thread_start; *--sp=0; *--sp=0; *--sp=(uint64_t)fn; *--sp=(uint64_t)arg; *--sp=0; *--sp=0; /* rbx rbp r12 r13 r14 r15 */
    /* sira: pop r15,r14,r13,r12,rbp,rbx -> r15=0 r14=0 r13=arg r12=fn rbp=0 rbx=0 */
    __asm__ volatile("cli");
    T[id]=(th_t){ .state=TS_READY, .rsp=(uint64_t)sp, .stack=st, .fn=fn, .arg=arg }; fx_fresh(&T[id]); strncpy(T[id].name,name,15);
    __asm__ volatile("sti"); return id;
}
static void resched(void);
void sched_tick(void){
    if(!on) return; T[cur].ticks++; resched(); }
/* sirayi hemen devret (kesmeler kapaliyken cagrilir) */
void sched_yield(void){ if(on) resched(); }
static void resched(void){
    for(int i=0;i<MAXT;i++) if(T[i].state==TS_WAIT&&timer_ticks()>=T[i].until) T[i].state=TS_READY;
    int n=cur; for(int k=1;k<=MAXT;k++){ int i=(cur+k)%MAXT; if(T[i].state==TS_READY){ n=i; break; } }
    if(n==cur) return;
    if(T[cur].state==TS_RUN) T[cur].state=TS_READY;
    int old=cur; cur=n; T[n].state=TS_RUN; g_sched_switches++;
    load_space(&T[n]); __asm__ volatile("fxsave (%0)"::"r"(T[old].fx):"memory"); __asm__ volatile("fxrstor (%0)"::"r"(T[n].fx)); switch_to(&T[old].rsp,T[n].rsp);
}
void sched_exit(void){ __asm__ volatile("cli"); T[cur].state=TS_DEAD; __asm__ volatile("sti"); }
int sched_kill(int pid){ if(pid<=0||pid>=MAXT) return -1; __asm__ volatile("cli"); int r=-1;
    if(T[pid].state==TS_READY||T[pid].state==TS_RUN||T[pid].state==TS_WAIT){ T[pid].state=TS_DEAD; r=0; } __asm__ volatile("sti"); return r; }
/* baska bir thread'i hemen yok et; proc isaretcisini dondurur (cagiran serbest birakir). Tek CPU. */
void *sched_destroy(int id){ if(id<=0||id>=MAXT||id==cur) return 0; uint64_t fl=irq_save(); void *p=0; if(T[id].state!=TS_FREE){ p=T[id].proc; T[id].proc=0; http_unlock(id); if(T[id].stack) kfree(T[id].stack); T[id].stack=0; T[id].state=TS_FREE; } irq_restore(fl); return p; }
/* futex: (adres alani, adres) uzerinde uyu; en cok 'ticks' (sahte uyanma serbest). Kesmeler kapaliyken cagrilir. */
void sched_block(uint64_t key,uint64_t addr,uint64_t ticks){ T[cur].wkey=key; T[cur].waddr=addr; T[cur].until=timer_ticks()+(ticks?ticks:1); T[cur].state=TS_WAIT;
    while(T[cur].state==TS_WAIT){ resched(); if(T[cur].state!=TS_WAIT) break; __asm__ volatile("sti;hlt;cli"); }
    T[cur].state=TS_RUN; }
int sched_wake(uint64_t key,uint64_t addr,int n){ int w=0; uint64_t fl=irq_save(); for(int i=0;i<MAXT&&w<n;i++) if(T[i].state==TS_WAIT&&T[i].wkey==key&&T[i].waddr==addr){ T[i].state=TS_READY; w++; } irq_restore(fl); return w; }
int sched_count(void){ int n=0; for(int i=0;i<MAXT;i++) if(T[i].state==TS_READY||T[i].state==TS_RUN||T[i].state==TS_WAIT) n++; return n; }
bool sched_info(int idx,thread_info_t *o){ int k=0; for(int i=0;i<MAXT;i++){ if(T[i].state!=TS_READY&&T[i].state!=TS_RUN&&T[i].state!=TS_WAIT) continue;
    if(k++==idx){ o->pid=i; strncpy(o->name,T[i].name,15); o->name[15]=0; o->state=T[i].state; o->ticks=T[i].ticks; o->counter=T[i].counter; return true; } } return false; }
/* thread'in kendi sayacini guncellemesi icin */
uint64_t *sched_my_counter(void){ return &T[cur].counter; }
