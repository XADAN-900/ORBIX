/* ORBIX userspace: ring 3 ornek programlar. Sistem cagrilari: int 0x80 (1=write 2=exit 3=getpid 4=uptime 5=readfile 6=writefile 7=beep 8=sleep_ms 9=getargs 10=http_get) */
static long sc(long n,long a,long b,long c){ long r; __asm__ volatile("int $0x80":"=a"(r):"a"(n),"D"(a),"S"(b),"d"(c):"memory"); return r; }
static long sc5(long n,long a,long b,long c,long d,long e){ register long r10 __asm__("r10")=d; register long r8 __asm__("r8")=e; long r; __asm__ volatile("int $0x80":"=a"(r):"a"(n),"D"(a),"S"(b),"d"(c),"r"(r10),"r"(r8):"memory"); return r; }
static void puts_(const char *s){ long n=0; while(s[n]) n++; sc(1,1,(long)s,n); }
static void putnum(long v){ char b[24]; int i=23; b[i]=0; if(!v) b[--i]='0'; while(v){ b[--i]='0'+v%10; v/=10; } puts_(b+i); }
int main(void){
#ifdef PROG_HELLO
    puts_("Hello from ring 3! (ORBIX userspace, pid "); putnum(sc(3,0,0,0)); puts_(")\n"); return 0;
#elif defined(PROG_GUIDEMO)
    sc(11,(long)"ORBIX GUI demo",360,sizeof(int)*0+220); int x=10,dx=3,keys=0; long last=0; char buf[48];
    for(;;){ long e=sc(15,0,0,0); if(e<0) return 0; if(e=='q') return 0; if(e) { keys++; last=e; }
        sc5(12,0,0,360,220,0x101828); sc5(12,x,90,40,40,0xF8DE70); sc5(12,0,0,360,2,0x6C5CE7);

        { long c=0xFFFFFF; sc5(13,12,10,(long)"Ring 3 GUI program (q = quit)",0,c); sc5(13,12,34,(long)"keys pressed:",0,0x9AA4C8); buf[0]=0; int n=keys,i=0; char t[12]; int k=0; if(!n) t[k++]='0'; while(n){ t[k++]='0'+n%10; n/=10; } while(k) buf[i++]=t[--k]; buf[i]=0; sc5(13,120,34,(long)buf,0,0x7DF9FF);
          if(last){ char l[2]={(char)last,0}; sc5(13,12,56,(long)"last key:",0,0x9AA4C8); sc5(13,90,56,(long)l,0,0x7DF9FF); } }
        x+=dx; if(x<4||x>316) dx=-dx; sc(14,0,0,0); sc(8,16,0,0); }
#elif defined(PROG_ISOTEST)
    static volatile long mine; mine=sc(3,0,0,0); for(int i=0;i<20;i++){ sc(8,150,0,0); if(mine!=sc(3,0,0,0)){ puts_("isotest: MEMORY CORRUPTED\n"); return 1; } }
    puts_("isotest: pid "); putnum(mine); puts_(" kept its own memory\n"); return (int)mine;
#elif defined(PROG_WGET)
    char url[160]; if(sc(9,(long)url,sizeof url,0)<=0){ puts_("usage: run wget <http(s)://host[:port]/path>\n"); return 1; }
    static char body[8192]; long n=sc(10,(long)url,(long)body,sizeof body-1); if(n<0){ puts_("http error\n"); return 2; }
    body[n]=0; puts_("--- "); putnum(n); puts_(" bytes ---\n"); long o=0; while(o<n){ long c=n-o>1000?1000:n-o; sc(1,1,(long)body+o,c); o+=c; } puts_("\n"); return 0;
#elif defined(PROG_FILEIO)
    const char *m="written by a ring 3 program via syscall 6\n"; long n=0; while(m[n]) n++;
    if(sc(6,(long)"/home/user_io.txt",(long)m,n)!=n){ puts_("write failed\n"); return 1; }
    char b[96]; long r=sc(5,(long)"/home/user_io.txt",(long)b,sizeof b); if(r!=n){ puts_("read failed\n"); return 2; }
    puts_("read back: "); sc(1,1,(long)b,r); sc(7,880,120,0); sc(8,50,0,0); sc(7,1320,120,0); return 0;
#elif defined(PROG_SYSINFO)
    puts_("uptime ticks (100 Hz): "); putnum(sc(4,0,0,0)); puts_("\n"); long s=0; for(long i=1;i<=1000000;i++) s+=i; puts_("sum 1..1000000 = "); putnum(s); puts_("\n"); return 7;
#else
    puts_("about to write to address 0 ...\n"); *(volatile int*)0=1; puts_("not reached\n"); return 0;
#endif
}
__attribute__((naked)) void _start(void){ __asm__ volatile("and $-16,%rsp\n call main\n mov %eax,%edi\n mov $2,%eax\n int $0x80\n 1: jmp 1b"); }
