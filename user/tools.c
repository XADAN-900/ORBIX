/* ORBIX repository programs (ring 3). One source, selected with -DPROG_*. Syscalls: int 0x80 (1=write 2=exit 3=getpid 4=uptime) */
static long sc(long n,long a,long b,long c){ long r; __asm__ volatile("int $0x80":"=a"(r):"a"(n),"D"(a),"S"(b),"d"(c):"memory"); return r; }
static void puts_(const char *s){ long n=0; while(s[n]) n++; sc(1,1,(long)s,n); }
static void putnum(long v){ char b[24]; int i=23; b[i]=0; if(!v) b[--i]='0'; while(v){ b[--i]='0'+v%10; v/=10; } puts_(b+i); }
int main(void){
#ifdef PROG_PRIMES
    puts_("Prime numbers below 200:\n"); int col=0;
    for(long n=2;n<200;n++){ int p=1; for(long d=2;d*d<=n;d++) if(n%d==0){ p=0; break; } if(p){ putnum(n); puts_(++col%12?" ":"\n"); } }
    puts_("\n"); return 0;
#elif defined(PROG_FIB)
    puts_("First 25 Fibonacci numbers:\n"); long a=0,b=1; for(int i=0;i<25;i++){ putnum(a); puts_(i%10==9?"\n":" "); long t=a+b; a=b; b=t; } puts_("\n"); return 0;
#else
    puts_("   ___  ____  ____ ___ __  __\n");
    puts_("  / _ \\|  _ \\| __ )_ _\\ \\/ /\n");
    puts_(" | | | | |_) |  _ \\| | \\  /\n");
    puts_(" | |_| |  _ <| |_) | | /  \\\n");
    puts_("  \\___/|_| \\_\\____/___/_/\\_\\\n\n");
    puts_("  a small operating system, built from scratch\n"); return 0;
#endif
}
__attribute__((naked)) void _start(void){ __asm__ volatile("and $-16,%rsp\n call main\n mov %eax,%edi\n mov $2,%eax\n int $0x80\n 1: jmp 1b"); }
