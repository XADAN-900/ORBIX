#include "orbix.h"

/* ---------------- GDT + TSS ---------------- */
struct gdt_entry { uint16_t lim, base0; uint8_t base1, access, gran, base2; } __attribute__((packed));
struct tss { uint32_t r0; uint64_t rsp[3]; uint64_t r1; uint64_t ist[7]; uint64_t r2; uint16_t r3, iomap; } __attribute__((packed));
struct gdtr { uint16_t limit; uint64_t base; } __attribute__((packed));
static struct { struct gdt_entry e[5]; struct { uint16_t lim, b0; uint8_t b1, acc, gran, b2; uint32_t b3, res; } __attribute__((packed)) tss; } __attribute__((packed)) gdt;
static struct tss tss;
static uint8_t ist1_stack[16384] __attribute__((aligned(16)));
static uint8_t rsp0_stack[16384] __attribute__((aligned(16)));
extern void gdt_flush(struct gdtr *);
uint64_t sc_user_rsp, sc_kernel_rsp;
void arch_set_rsp0(uint64_t v){ tss.rsp[0]=v?v:(uint64_t)(rsp0_stack+sizeof rsp0_stack); sc_kernel_rsp=tss.rsp[0]; }
void arch_wrmsr(uint32_t m,uint64_t v){ __asm__ volatile("wrmsr"::"c"(m),"a"((uint32_t)v),"d"((uint32_t)(v>>32))); }
static uint64_t rdmsr_(uint32_t m){ uint32_t a,d; __asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(m)); return ((uint64_t)d<<32)|a; }
/* SYSCALL komutu + SSE (Linux programlari icin). Cekirdek SSE kullanmaz; FPU durumu thread degisiminde saklanir. */
void arch_user_features(void){ extern void syscall_entry(void); uint64_t c;
    __asm__ volatile("mov %%cr0,%0":"=r"(c)); c=(c&~(1ull<<2))|(1ull<<1); __asm__ volatile("mov %0,%%cr0"::"r"(c));
    __asm__ volatile("mov %%cr4,%0":"=r"(c)); c|=(1ull<<9)|(1ull<<10); __asm__ volatile("mov %0,%%cr4"::"r"(c));
    arch_wrmsr(0xC0000080,rdmsr_(0xC0000080)|1); arch_wrmsr(0xC0000081,(uint64_t)0x08<<32); arch_wrmsr(0xC0000082,(uint64_t)syscall_entry); arch_wrmsr(0xC0000084,0x700); arch_set_rsp0(0); }

static void gdt_set(int i, uint8_t access, uint8_t gran){
    gdt.e[i] = (struct gdt_entry){ 0, 0, 0, access, gran, 0 };
}
static void gdt_init(void){
    gdt_set(0,0,0);
    gdt_set(1,0x9A,0x20);   /* 0x08 kernel kod (64-bit) */
    gdt_set(2,0x92,0x00);   /* 0x10 kernel veri */
    gdt_set(3,0xF2,0x00);   /* 0x18 kullanici veri (ileride) */
    gdt_set(4,0xFA,0x20);   /* 0x20 kullanici kod (ileride) */
    tss.ist[0] = (uint64_t)(ist1_stack + sizeof ist1_stack);
    tss.rsp[0] = (uint64_t)(rsp0_stack + sizeof rsp0_stack);
    tss.iomap = sizeof tss;
    uint64_t b = (uint64_t)&tss;
    gdt.tss.lim = sizeof tss - 1; gdt.tss.b0 = b & 0xFFFF; gdt.tss.b1 = (b>>16)&0xFF;
    gdt.tss.acc = 0x89; gdt.tss.gran = 0; gdt.tss.b2 = (b>>24)&0xFF;
    gdt.tss.b3 = b >> 32; gdt.tss.res = 0;
    struct gdtr r = { sizeof gdt - 1, (uint64_t)&gdt };
    gdt_flush(&r);
}

/* ---------------- IDT ---------------- */
struct idt_entry { uint16_t o0, sel; uint8_t ist, attr; uint16_t o1; uint32_t o2, res; } __attribute__((packed));
static struct idt_entry idt[256];
extern uint64_t isr_table[48]; extern void isr_syscall(void);
extern void idt_load(struct gdtr *);

static void idt_init(void){
    for(int i=0;i<48;i++){
        uint64_t a = isr_table[i];
        idt[i] = (struct idt_entry){ a&0xFFFF, 0x08, (i==8)?1:0, 0x8E, (a>>16)&0xFFFF, a>>32, 0 };
    }
    { uint64_t a=(uint64_t)isr_syscall; idt[0x80]=(struct idt_entry){ a&0xFFFF, 0x08, 0, 0xEE, (a>>16)&0xFFFF, a>>32, 0 }; }   /* int 0x80: DPL3 */
    struct gdtr r = { sizeof idt - 1, (uint64_t)idt };
    idt_load(&r);
}

/* ---------------- PIC ---------------- */
static void pic_init(void){
    outb(0x20,0x11); io_wait(); outb(0xA0,0x11); io_wait();
    outb(0x21,0x20); io_wait(); outb(0xA1,0x28); io_wait();
    outb(0x21,0x04); io_wait(); outb(0xA1,0x02); io_wait();
    outb(0x21,0x01); io_wait(); outb(0xA1,0x01); io_wait();
    outb(0x21,0xFF); outb(0xA1,0xFF);
}
static void pic_unmask(int irq){
    uint16_t p = irq<8 ? 0x21 : 0xA1; int b = irq<8 ? irq : irq-8;
    outb(p, inb(p) & ~(1<<b));
    if(irq>=8) outb(0x21, inb(0x21) & ~(1<<2));
}
static irq_fn irq_handlers[16];
void irq_register(int irq, irq_fn fn){ irq_handlers[irq]=fn; pic_unmask(irq); }

/* ---------------- panic ekrani ---------------- */
static void raw_text(int x,int y,const char *s,uint32_t c){
    if(!g_boot.fb) return;
    for(;*s;s++,x+=8)
        for(int r=0;r<16;r++) for(int b=0;b<8;b++) if(orbix_font_a[(uint8_t)*s & 255][r][b] > 100){
            uint32_t *p = (uint32_t*)((uint8_t*)g_boot.fb + (size_t)(y+r)*g_boot.fb_pitch) + x+b; *p=c; }
}
void panic(const char *fmt,...){
    cli();
    char b[256]; va_list ap; va_start(ap,fmt); kvsnprintf(b,sizeof b,fmt,ap); va_end(ap);
    kprintf("\n*** ORBIX KERNEL PANIC ***\n%s\n", b);
    if(g_boot.fb){
        for(uint32_t y=0;y<g_boot.fb_h;y++){ uint32_t *row=(uint32_t*)((uint8_t*)g_boot.fb+(size_t)y*g_boot.fb_pitch);
            for(uint32_t x=0;x<g_boot.fb_w;x++) row[x]=RGB(60,10,20); }
        raw_text(32,32,"ORBIX KERNEL PANIC",RGB(255,255,255));
        raw_text(32,64,b,RGB(255,200,200));
        raw_text(32,96,"Sistem durduruldu. Yeniden baslatmak icin makineyi resetleyin.",RGB(255,200,200));
    }
    for(;;) hlt();
}

static const char *exc_names[32] = {
 "Divide Error","Debug","NMI","Breakpoint","Overflow","Bound Range","Invalid Opcode","Device N/A",
 "Double Fault","Coproc Overrun","Invalid TSS","Segment Not Present","Stack Fault","General Protection",
 "Page Fault","Reserved","x87 FP","Alignment Check","Machine Check","SIMD FP","Virtualization",
 "Control Protection","R","R","R","R","R","R","R","R","R","R" };

volatile uint64_t g_idle_ticks;
void isr_handler(frame_t *f){
    if(f->vec < 32){
        uint64_t cr2; __asm__ volatile("mov %%cr2,%0":"=r"(cr2));
        if((f->cs&3)==3 && user_active()) user_kill((int)f->vec,f->rip,cr2);
        panic("Exception #%d (%s)  err=%lx\nRIP=%lx  RSP=%lx  CR2=%lx  CS=%lx",
              (int)f->vec, exc_names[f->vec], f->err, f->rip, f->rsp, cr2, f->cs);
    }
    int irq = (int)f->vec - 32;
    if(irq_handlers[irq]) irq_handlers[irq]();
    if(irq >= 8) outb(0xA0,0x20);
    outb(0x20,0x20);
    if(irq==0){ if((f->cs&3)==0&&f->rip>0xffffffff80000000ull&&*(const uint8_t*)(f->rip-1)==0xF4) g_idle_ticks++; sched_tick(); }
}

void cpu_vendor(char *out){
    uint32_t a,b,c,d; __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(0));
    memcpy(out,&b,4); memcpy(out+4,&d,4); memcpy(out+8,&c,4); out[12]=0;
}
void cpu_brand(char *out){
    uint32_t a,b,c,d; __asm__ volatile("cpuid":"=a"(a):"a"(0x80000000):"ebx","ecx","edx");
    if(a < 0x80000004){ strcpy(out,"(bilinmiyor)"); return; }
    uint32_t *o=(uint32_t*)out;
    for(uint32_t i=0;i<3;i++){ __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(0x80000002+i));
        o[i*4]=a;o[i*4+1]=b;o[i*4+2]=c;o[i*4+3]=d; }
    out[48]=0; char *p=out; while(*p==' ') p++; if(p!=out) memmove(out,p,strlen(p)+1);
}

void arch_init(void){
    gdt_init(); idt_init(); pic_init();
}

void cpu_features(char *out,size_t n){
    uint32_t a,b,c,d; __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(1));
    uint32_t a7=0,b7=0,c7=0,d7=0; __asm__ volatile("cpuid":"=a"(a7),"=b"(b7),"=c"(c7),"=d"(d7):"a"(7),"c"(0));
    out[0]=0; size_t o=0;
    #define F(cond,name) if(cond){ o+=ksnprintf(out+o,n-o,"%s ",name); }
    F(d&(1<<25),"sse") F(d&(1<<26),"sse2") F(c&1,"sse3") F(c&(1<<19),"sse4.1") F(c&(1<<20),"sse4.2")
    F(c&(1<<25),"aes") F(c&(1<<28),"avx") F(c&(1<<30),"rdrand") F(c&(1<<21),"x2apic") F(d&(1<<9),"apic")
    F(b7&(1<<5),"avx2") F(c&(1u<<31),"hypervisor") F(d&(1<<4),"tsc")
    #undef F
    (void)a;(void)a7;(void)c7;(void)d7;
}
