#include "orbix.h"

/* ---------------- seri port (COM1) ---------------- */
#define COM1 0x3F8
void serial_init(void){
    outb(COM1+1,0); outb(COM1+3,0x80); outb(COM1+0,1); outb(COM1+1,0);   /* 115200 baud */
    outb(COM1+3,0x03); outb(COM1+2,0xC7); outb(COM1+4,0x0B);
}
void serial_putc(char c){
    for(int i=0;i<100000 && !(inb(COM1+5)&0x20);i++);
    outb(COM1,c);
}

/* ---------------- PIT zamanlayici ---------------- */
static volatile uint64_t ticks; static uint32_t thz;
static void timer_irq(void){ ticks++; }
void timer_init(uint32_t hz){
    thz = hz; uint32_t div = 1193182 / hz;
    outb(0x43,0x36); outb(0x40,div&0xFF); outb(0x40,div>>8);
    irq_register(0,timer_irq);
}
uint64_t timer_ticks(void){ return ticks; }
uint32_t timer_hz(void){ return thz; }

/* ---------------- PS/2 ---------------- */
static void ps2_wait_w(void){ for(int i=0;i<100000 && (inb(0x64)&2);i++); }
static bool ps2_wait_r(void){ for(int i=0;i<100000;i++) if(inb(0x64)&1) return true; return false; }
static void ps2_drain(void){ while(inb(0x64)&1) inb(0x60); }

#define KQ 64
static key_event_t kq[KQ]; static volatile int kh, kt;
static bool k_shift,k_ctrl,k_alt,k_caps,k_e0,k_altgr; bool g_trkb;
static const char sc_lo[128] = {0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
 'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s','d','f','g','h','j','k','l',';','\'','`',
 0,'\\','z','x','c','v','b','n','m',',','.','/',0,'*',0,' '};
static const char sc_hi[128] = {0,27,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
 'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,'A','S','D','F','G','H','J','K','L',':','"','~',
 0,'|','Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '};
/* Turkce Q: 128 c, 129 C, 130 g, 131 G, 132 dotless-i, 133 I-dot, 134 o, 135 O, 136 s, 137 S, 138 u, 139 U */
static const unsigned char tr_lo[128] = {0,27,'1','2','3','4','5','6','7','8','9','0','*','-','\b','\t',
 'q','w','e','r','t','y','u',132,'o','p',130,138,'\n',0,'a','s','d','f','g','h','j','k','l',136,'i','"',
 0,',','z','x','c','v','b','n','m',134,128,'.',0,'*',0,' ',[0x56]='<'};
static const unsigned char tr_hi[128] = {0,27,'!','\'','^','+','%','&','/','(',')','=','?','_','\b','\t',
 'Q','W','E','R','T','Y','U','I','O','P',131,139,'\n',0,'A','S','D','F','G','H','J','K','L',137,133,'"',
 0,';','Z','X','C','V','B','N','M',135,129,':',0,'*',0,' ',[0x56]='>'};
static char tr_altgr(uint8_t c){ switch(c){ case 0x10:return '@'; case 0x08:return '{'; case 0x09:return '['; case 0x0A:return ']'; case 0x0B:return '}'; case 0x0C:return '\\'; case 0x1B:return '~'; case 0x56:return '|'; case 0x05:return '$'; } return 0; }
char g_clip[2048]; int g_cliplen;
void clip_set(const char *s,int n){ if(n>2047) n=2047; memcpy(g_clip,s,n); g_clip[n]=0; g_cliplen=n; }
static void kq_push(int key){
    int n=(kt+1)%KQ; if(n==kh) return;
    kq[kt]=(key_event_t){ key,k_ctrl,k_alt,k_shift }; kt=n;
}
void kbd_inject(int key,bool ctrl,bool alt,bool shift){ cli(); int n=(kt+1)%KQ; if(n!=kh){ kq[kt]=(key_event_t){ key,ctrl,alt,shift }; kt=n; } sti(); }
static void kbd_irq(void){
    uint8_t sc = inb(0x60);
    if(sc==0xE0){ k_e0=true; return; }
    bool rel = sc & 0x80; uint8_t c = sc & 0x7F; bool e0=k_e0; k_e0=false;
    if(c==0x2A||c==0x36){ k_shift=!rel; return; }
    if(c==0x1D){ k_ctrl=!rel; return; }
    if(c==0x38){ if(e0) k_altgr=!rel; if(!(e0&&g_trkb)) k_alt=!rel; return; }
    if(c==0x3A){ if(!rel) k_caps=!k_caps; return; }
    if(e0 && (c==0x5B||c==0x5C)){ if(!rel) kq_push(KEY_SUPER); return; }
    if(rel) return;
    if(e0){
        switch(c){ case 0x48:kq_push(KEY_UP);break; case 0x50:kq_push(KEY_DOWN);break;
            case 0x4B:kq_push(KEY_LEFT);break; case 0x4D:kq_push(KEY_RIGHT);break;
            case 0x47:kq_push(KEY_HOME);break; case 0x4F:kq_push(KEY_END);break;
            case 0x53:kq_push(KEY_DEL);break; case 0x49:kq_push(KEY_PGUP);break; case 0x51:kq_push(KEY_PGDN);break; }
        return;
    }
    if(c>=0x3B && c<=0x3E){ kq_push(KEY_F1 + (c-0x3B)); return; }
    if(c>=sizeof sc_lo) return;
    if(g_trkb){
        if(k_altgr){ char a=tr_altgr(c); if(a) kq_push((uint8_t)a); return; }
        unsigned char lo=tr_lo[c]; bool let=(lo>='a'&&lo<='z')||lo>=128;
        unsigned char o = (k_shift ^ (k_caps&&let)) ? tr_hi[c] : lo; if(o) kq_push(o); return; }
    char ch = (k_shift ? sc_hi : sc_lo)[c];
    if(k_caps && ch>='a' && ch<='z') ch -= 32; else if(k_caps && k_shift && ch>='A' && ch<='Z') ch += 32;
    if(ch) kq_push((uint8_t)ch);
}
bool kbd_poll(key_event_t *e){
    if(kh==kt) return false; *e = kq[kh]; kh=(kh+1)%KQ; return true;
}
void kbd_init(void){ ps2_drain(); irq_register(1,kbd_irq); }

static mouse_state_t ms; static bool ms_dirty; static uint8_t mpk[4]; static int mpi, mplen=3;
static void mouse_irq(void){
    uint8_t b = inb(0x60);
    if(mpi==0 && !(b&8)) return;                  /* senkron degil */
    mpk[mpi++]=b; if(mpi<mplen) return; mpi=0;
    int dx = (int8_t)mpk[1], dy = -(int8_t)mpk[2];
    if(mpk[0] & 0xC0) return;                     /* tasma */
    ms.x += dx; ms.y += dy;
    if(ms.x<0) ms.x=0; if(ms.y<0) ms.y=0;
    if(ms.x>=(int)gfx_w()) ms.x=gfx_w()-1; if(ms.y>=(int)gfx_h()) ms.y=gfx_h()-1;
    if(mplen==4){ int z=(int8_t)(mpk[3]&0x0F); if(z&8) z-=16; ms.wheel+=z; }
    ms.l = mpk[0]&1; ms.r = mpk[0]&2; ms.m = mpk[0]&4; ms_dirty = true;
}
void mouse_inject(int dx,int dy,int btn,int wheel){ cli(); ms.x+=dx; ms.y+=dy; if(ms.x<0) ms.x=0; if(ms.y<0) ms.y=0; if(ms.x>=(int)gfx_w()) ms.x=gfx_w()-1; if(ms.y>=(int)gfx_h()) ms.y=gfx_h()-1; ms.wheel+=wheel; ms.l=btn&1; ms.r=btn&2; ms.m=btn&4; ms_dirty=true; sti(); }
static bool mouse_cmd(uint8_t c){
    ps2_wait_w(); outb(0x64,0xD4); ps2_wait_w(); outb(0x60,c);
    return ps2_wait_r() && inb(0x60)==0xFA;
}
void mouse_init(void){
    ms.x = gfx_w()/2; ms.y = gfx_h()/2;
    ps2_wait_w(); outb(0x64,0xA8);
    ps2_wait_w(); outb(0x64,0x20); ps2_wait_r(); uint8_t cfg = inb(0x60);
    cfg |= 2; cfg &= ~0x20;
    ps2_wait_w(); outb(0x64,0x60); ps2_wait_w(); outb(0x60,cfg);
    bool ok = mouse_cmd(0xF6);
    /* IntelliMouse (tekerlek) acilisi: ornekleme 200,100,80 sonra kimlik 3 ise 4 baytlik paket */
    if(ok){ mouse_cmd(0xF3); mouse_cmd(200); mouse_cmd(0xF3); mouse_cmd(100); mouse_cmd(0xF3); mouse_cmd(80);
        if(mouse_cmd(0xF2) && ps2_wait_r() && inb(0x60)==3) mplen=4; }
    ok = ok && mouse_cmd(0xF4);
    ps2_drain();
    kprintf("[mouse] PS/2 fare %s%s\n", ok ? "etkin" : "BULUNAMADI", mplen==4?" (tekerlek)":"");
    if(ok) irq_register(12,mouse_irq);
}
bool mouse_poll(mouse_state_t *m){
    if(!ms_dirty) return false;
    cli(); *m = ms; ms.wheel=0; ms_dirty=false; sti(); return true;
}

/* ---------------- RTC ---------------- */
static uint8_t cmos(uint8_t r){ outb(0x70,r); return inb(0x71); }
void rtc_get(int *y,int *mo,int *d,int *h,int *mi,int *s){
    while(cmos(0x0A)&0x80);
    uint8_t sec=cmos(0),min=cmos(2),hr=cmos(4),day=cmos(7),mon=cmos(8),yr=cmos(9),b=cmos(0x0B);
    if(!(b&4)){
        #define BCD(x) (((x)&0xF)+((x)>>4)*10)
        bool pm = hr & 0x80; sec=BCD(sec);min=BCD(min);hr=BCD(hr&0x7F);day=BCD(day);mon=BCD(mon);yr=BCD(yr);
        if(!(b&2) && pm) hr=(hr+12)%24;
    }
    *y=2000+yr; *mo=mon; *d=day; *h=hr; *mi=min; *s=sec;
}

/* ---------------- guc ---------------- */
void system_reboot(void){
    cli();
    for(int i=0;i<100000 && (inb(0x64)&2);i++);
    outb(0x64,0xFE);
    acpi_reset(); outb(0xCF9,0x06);
    for(;;) hlt();
}
void system_shutdown(void){
    cli();
    acpi_poweroff();
    outw(0x604,0x2000);    /* QEMU / ACPI PM1a (QEMU) */
    outw(0xB004,0x2000);   /* eski QEMU / Bochs */
    outw(0x4004,0x3400);   /* VirtualBox */
    kprintf("[power] kapatma yazmaci calismadi, CPU durduruluyor\n");
    for(;;) hlt();
}

/* PC speaker (PIT kanal 2). Gercek ses cikisi: yalnizca kare dalga bip; ses karti (HDA/AC97) surucusu yok. */
void spk_beep(uint32_t hz,uint32_t ms){
    if(hz<20||hz>20000) return; if(ms>5000) ms=5000; uint32_t div=1193182/hz; outb(0x43,0xB6); outb(0x42,div&255); outb(0x42,div>>8);
    outb(0x61,inb(0x61)|3); uint64_t t=timer_ticks()+(ms*timer_hz()+999)/1000; while(timer_ticks()<t) __asm__ volatile("sti;hlt"); outb(0x61,inb(0x61)&~3); }
