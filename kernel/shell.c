#include "orbix.h"
/* ORBIX Shell: yerel komut yorumlayici. Bash/PowerShell degildir: "<isim> <eylem> [argumanlar]" bicimi. */
void term_get_cursor(term_t *t,int *x,int *y,int *sc);
void term_set_cursor(term_t *t,int x,int y);
int  term_cols(term_t *t);

#define C_OK   RGB(46,185,115)
#define C_WARN RGB(224,160,40)
#define C_ERR  RGB(235,75,90)
#define C_ACC  RGB(70,170,235)
#define C_DIM  RGB(130,138,165)

static void strcat_(char *d,size_t n,const char *s){ size_t l=strlen(d); size_t i=0; while(s[i] && l+i+1<n){ d[l+i]=s[i]; i++; } d[l+i]=0; }
static const char *strchr_(const char *s,char c){ for(;*s;s++) if(*s==c) return s; return 0; }
static term_t *T; static int cwd; static bool exit_req;
static char line[256]; static int len, pos;
static char hist[16][256]; static int hn, hi = -1;
static int sx, sy;                     /* girdi satirinin baslangic konumu */
static char *cap; static size_t cap_n, cap_max;   /* yakalama (pipe / yonlendirme) */
static uint32_t cur_col;

static void out_col(uint32_t c){ cur_col=c; }
static void out(const char *fmt,...){
    char b[1024]; va_list ap; va_start(ap,fmt); kvsnprintf(b,sizeof b,fmt,ap); va_end(ap);
    if(cap){ size_t l=strlen(b); if(cap_n+l<cap_max){ memcpy(cap+cap_n,b,l); cap_n+=l; cap[cap_n]=0; } }
    else { term_color(T,cur_col); term_puts(T,b); term_color(T,0); }
}
static void outc(uint32_t c,const char *fmt,...){
    char b[1024]; va_list ap; va_start(ap,fmt); kvsnprintf(b,sizeof b,fmt,ap); va_end(ap); out_col(c); out("%s",b); out_col(0);
}
static void not_impl(const char *what,const char *plan){
    outc(C_WARN,"[not implemented] "); out("%s\n",what); outc(C_DIM,"  %s\n",plan);
}

typedef struct { const char *name; int (*fn)(int,char**); const char *usage; const char *desc; } cmd_t;
static const cmd_t cmds[];

/* ---------- genel ---------- */
static int c_help(int ac,char **av);
static int c_clear(int ac,char **av){ (void)ac;(void)av; term_clear(T); return 0; }
static int c_version(int ac,char **av){ (void)ac;(void)av; out("ORBIX %s \"%s\"  (x86_64, build %s %s)\n",ORBIX_VERSION,ORBIX_CODENAME,__DATE__,__TIME__); return 0; }
static int c_about(int ac,char **av){ (void)ac;(void)av;
    outc(C_ACC,"ORBIX"); out(" - ground-up 64-bit operating system.\n");
    out("Kernel, shell, terminal, filesystem and desktop are written from scratch in C and x86_64 assembly.\n");
    out("Bootloader: Limine. Status: early development (v%s). Unfinished subsystems say so openly.\n",ORBIX_VERSION); return 0; }
static int c_exit(int ac,char **av){ (void)ac;(void)av;
    if(g_boot.mode==MODE_RECOVERY){ outc(C_WARN,"Recovery terminal cannot be closed. Use: system reboot\n"); return 1; }
    exit_req=true; return 0; }
static int c_echo(int ac,char **av){ for(int i=1;i<ac;i++) out("%s%s",av[i],i+1<ac?" ":""); out("\n"); return 0; }
static void fmt_up(char *b,size_t n){ uint64_t s=timer_ticks()/timer_hz(); ksnprintf(b,n,"%luh %02lum %02lus",s/3600,(s/60)%60,s%60); }
static void user_write(const char *p,size_t n);
static int c_gui(int ac,char **av){ if(g_boot.mode==MODE_RECOVERY){ outc(C_ERR,"gui programs need the desktop (not available in Recovery)\n"); return 1; } if(ac<2){ out("usage: gui <program>\n"); return 1; } const char *nm=av[1]; char pa[64]; const char *q=nm; if(*nm!='/'){ ksnprintf(pa,sizeof pa,"/bin/%s",nm); q=pa; }
    int n=fs_lookup(q,cwd); fsnode_t *f=fs_node(n); if(!f||f->dir){ ksnprintf(pa,sizeof pa,"/pkg/%s/bin/%s",nm,nm); n=fs_lookup(pa,cwd); f=fs_node(n); } if(!f||f->dir){ outc(C_ERR,"no such program: %s\n",nm); return 1; }
    char ab[160]=""; size_t k=0; for(int i=2;i<ac;i++){ for(const char *p2=av[i];*p2&&k<158;p2++) ab[k++]=*p2; if(i+1<ac&&k<158) ab[k++]=' '; } ab[k]=0; user_set_args(ab);
    user_set_output(user_write); user_set_cwd(cwd); int r=user_run_bg(f->data,f->size,nm); if(r==-9){ outc(C_ERR,"too many user programs running (max 8)\n"); return 1; } if(r<0){ outc(C_ERR,"cannot start\n"); return 1; } out("started %s in the background (pid %d)\n",nm,r); return 0; }
static int c_browse(int ac,char **av){ if(g_boot.mode==MODE_RECOVERY){ outc(C_ERR,"the web browser needs the desktop (not available in Recovery)\n"); return 1; } browser_open(ac>1?av[1]:0); return 0; }
static int c_bg(int ac,char **av){ if(ac<2){ out("usage: bg <program> [args]   (runs alongside other programs, own memory)\n"); return 1; } return c_gui(ac,av); }
static long katoi(const char *s){ long v=0; while(*s>='0'&&*s<='9') v=v*10+(*s++-'0'); return v; }
static int c_clip(int ac,char **av){ if(ac>=2&&!strcmp(av[1],"set")){ char b[256]; int n=0; for(int i=2;i<ac;i++){ if(i>2&&n<255) b[n++]=' '; for(const char *p=av[i];*p&&n<255;p++) b[n++]=*p; } clip_set(b,n); }
    if(!g_cliplen) out("(clipboard empty)\n"); else out("%s\n",g_clip); return 0; }
static int c_keymap(int ac,char **av){ if(ac>=2){ if(!strcmp(av[1],"tr")) g_trkb=true; else if(!strcmp(av[1],"us")) g_trkb=false; else { out("usage: keymap tr|us\n"); return 1; } } out("keyboard layout: %s (AltGr: @ { [ ] } \\ ~ |)\n",g_trkb?"Turkish Q":"US"); return 0; }
static int c_tls(int ac,char **av){ if(ac>=3&&!strcmp(av[1],"addca")){ int nd=fs_lookup(av[2],cwd); fsnode_t *fn=nd>=0?fs_node(nd):0; if(!fn||fn->dir){ outc(C_ERR,"no such file: %s\n",av[2]); return 1; } int r=tls_addca(fn->data,fn->size); if(r){ outc(C_ERR,"not a usable PEM CA certificate (%d)\n",r); return 1; } out("added CA certificate (session only)\n"); return 0; }
    out("TLS 1.0-1.2 client (BearSSL), certificate validation ON, %d trusted CAs (Mozilla bundle + added). TLS 1.3, client certificates: not supported.\nUsage: tls addca <pem file> | use https:// URLs with: http get, download, wget, orb.\n",tls_nanchors()); return 0; }
static int c_audio(int ac,char **av){ (void)ac;(void)av; if(hda_ready()) out("Intel HDA audio: ready (16-bit stereo, 44.1/48 kHz, playback only). Try: play 440 500   or   play file.wav\n"); else out("Intel HDA audio: %s\n",hda_status()); return 0; }
static int16_t *pcmb; static uint32_t pcmn;
static int c_play(int ac,char **av){ if(!hda_ready()){ outc(C_ERR,"no audio device (%s)\n",hda_status()); return 1; } if(ac<2){ outc(C_ERR,"usage: play <hz> [ms] | play <file.wav>   (WAV: 16-bit PCM, 44100 or 48000 Hz)\n"); return 1; }
    int hz=(int)katoi(av[1]);
    if(hz>0){ int ms=ac>2?(int)katoi(av[2]):500; if(hz<20||hz>12000||ms<10||ms>5000){ outc(C_ERR,"frequency 20..12000 Hz, duration 10..5000 ms\n"); return 1; } uint32_t n=48000u*ms/1000; int16_t *b=kmalloc(n*4); if(!b){ outc(C_ERR,"out of memory\n"); return 1; }
        uint32_t ph=0,step=(uint32_t)((uint64_t)hz*65536*2/48000); /* 0..131071 = tam dalga */
        for(uint32_t i=0;i<n;i++){ uint32_t x=ph&65535; int32_t y=(int32_t)((4*(int64_t)x*(65536-x))>>16); /* 0..65536 */ int32_t v=(int32_t)((int64_t)y*9000>>16); if(ph&65536) v=-v; b[2*i]=b[2*i+1]=(int16_t)v; ph+=step; }
        int r=hda_play(b,n,48000); kfree(b); if(r){ outc(C_ERR,"playback failed (%d)\n",r); return 1; } out("played %d Hz for %d ms\n",hz,ms); return 0; }
    int nd=fs_lookup(av[1],cwd); fsnode_t *f=nd>=0?fs_node(nd):0; if(!f||f->dir||f->size<44){ outc(C_ERR,"no such WAV file: %s\n",av[1]); return 1; } const uint8_t *w=f->data; size_t sz=f->size;
    if(memcmp(w,"RIFF",4)||memcmp(w+8,"WAVE",4)){ outc(C_ERR,"not a WAV file\n"); return 1; } uint32_t rate=0; int ch=0,bits=0,fmt=0; const uint8_t *dp=0; uint32_t dl=0; size_t o=12;
    while(o+8<=sz){ uint32_t cl=w[o+4]|(w[o+5]<<8)|(w[o+6]<<16)|((uint32_t)w[o+7]<<24); const uint8_t *c=w+o+8; if(!memcmp(w+o,"fmt ",4)&&cl>=16){ fmt=c[0]|(c[1]<<8); ch=c[2]|(c[3]<<8); rate=c[4]|(c[5]<<8)|(c[6]<<16)|((uint32_t)c[7]<<24); bits=c[14]|(c[15]<<8); }
        else if(!memcmp(w+o,"data",4)){ dp=c; dl=cl; if(o+8+dl>sz) dl=(uint32_t)(sz-o-8); break; } o+=8+cl+(cl&1); }
    if(fmt!=1||bits!=16||(ch!=1&&ch!=2)||(rate!=44100&&rate!=48000)||!dp){ outc(C_ERR,"unsupported WAV (need 16-bit PCM, mono/stereo, 44100 or 48000 Hz)\n"); return 1; }
    uint32_t fr=dl/(2*ch); if(fr>48000*20){ fr=48000*20; } int16_t *b=kmalloc(fr*4); if(!b){ outc(C_ERR,"out of memory\n"); return 1; } const int16_t *s=(const int16_t*)dp;
    for(uint32_t i=0;i<fr;i++){ b[2*i]=s[i*ch]; b[2*i+1]=s[i*ch+(ch-1)]; } int r=hda_play(b,fr,rate); kfree(b); if(r){ outc(C_ERR,"playback failed (%d)\n",r); return 1; } out("played %u frames at %u Hz\n",fr,rate); return 0; }
static int c_beep(int ac,char **av){ uint32_t hz=ac>1?(uint32_t)katoi(av[1]):880, ms=ac>2?(uint32_t)katoi(av[2]):200; if(hz<20||hz>20000){ out("frequency must be 20..20000 Hz\n"); return 1; } spk_beep(hz,ms); out("beep %u Hz %u ms (PC speaker; silent if the host has none)\n",hz,ms); return 0; }
static int c_uptime(int ac,char **av){ (void)ac;(void)av; char b[32]; fmt_up(b,sizeof b); out("up %s (%lu ticks @ %u Hz)\n",b,timer_ticks(),timer_hz()); return 0; }
static int c_date(int ac,char **av){ (void)ac;(void)av; int y,mo,d,h,mi,s; rtc_get(&y,&mo,&d,&h,&mi,&s);
    out("%04d-%02d-%02d %02d:%02d:%02d (RTC, UTC varsayimi)\n",y,mo,d,h,mi,s); return 0; }
static int c_theme(int ac,char **av){
    if(ac<2){ out("theme: %s\n",g_theme?"light":"dark"); return 0; }
    if(!strcmp(av[1],"dark")) g_theme=0; else if(!strcmp(av[1],"light")) g_theme=1;
    else { outc(C_ERR,"usage: theme dark|light\n"); return 1; }
    return 0; }

/* ---------- system ---------- */
static const char *mode_name(void){ return g_boot.mode==MODE_RECOVERY?"Recovery Mode":"Live Mode"; }
static int c_sysinfo(int ac,char **av){ (void)ac;(void)av; char v[16],b[64],up[32]; cpu_vendor(v); cpu_brand(b); fmt_up(up,sizeof up);
    outc(C_ACC,"ORBIX %s \"%s\"\n",ORBIX_VERSION,ORBIX_CODENAME);
    out("  Mode        : %s\n",mode_name());
    out("  CPU         : %s (%s)\n",b,v);
    out("  Memory      : %lu MiB total, %lu MiB usable, %lu MiB free\n",g_boot.mem_total>>20,g_boot.mem_usable>>20,(pmm_free_pages()*4096)>>20);
    out("  Display     : %ux%u, %u bpp framebuffer\n",g_boot.fb_w,g_boot.fb_h,g_boot.fb_bpp);
    out("  Bootloader  : %s\n",g_boot.bootloader);
    out("  Cmdline     : %s\n",g_boot.cmdline[0]?g_boot.cmdline:"(none)");
    out("  Uptime      : %s\n",up); return 0; }
static int c_sysstatus(int ac,char **av){ (void)ac;(void)av;
    outc(C_OK,"kernel  "); out("running  (single CPU, interrupts on, PIT %u Hz)\n",timer_hz());
    outc(C_OK,"memory  "); out("heap %lu/%lu KiB used, PMM %lu/%lu frames free\n",heap_used()>>10,heap_size()>>10,pmm_free_pages(),pmm_total_pages());
    outc(C_OK,"fs      "); out("ramfs, %d nodes (volatile)\n",fs_count());
    outc(C_WARN,"smp     "); out("not implemented (BSP only)\n");
    if(disk_count()){ outc(C_OK,"storage "); out("%d disk(s) (SATA, NVMe or USB mass storage)\n",disk_count()); } else { outc(C_WARN,"storage "); out("no disk found\n"); }
    if(net_present()){ outc(C_OK,"network "); out("e1000, ARP/IPv4/ICMP/UDP, DHCP, DNS, TCP, TLS (https)\n"); } else { outc(C_WARN,"network "); out("no supported NIC\n"); } return 0; }
static int c_sysupdate(int ac,char **av){ (void)ac;(void)av; not_impl("system update","Needs OPM and a repository (roadmap v0.0.9+)."); return 1; }
static int c_sysreboot(int ac,char **av){ (void)ac;(void)av; out("Rebooting...\n"); system_reboot(); }
static int c_sysshutdown(int ac,char **av){ (void)ac;(void)av; out("Shutting down...\n"); system_shutdown(); }
static int c_syslog(int ac,char **av){ (void)ac;(void)av; static char b[16384]; klog_read(b,sizeof b); out("%s",b); return 0; }

/* ---------- ORBFS (persistent, on disk) ---------- */
static int c_orbfs(int ac,char **av){ bool o; const char *sub=ac>1?av[1]:"";
    if(!strcmp(sub,"format")){ if(ac<4||strcmp(av[3],"--yes")){ outc(C_ERR,"usage: orbfs format <disk> --yes   (ERASES the ORBFS header on that disk)\n"); return 1; }
        int d=(int)parse_u64(av[2],&o); int r=orbfs_format(d); if(r){ outc(C_ERR,"format failed (%d)\n",r); return 1; } out("disk %d formatted as ORBFS v1\n",d); return 0; }
    if(!strcmp(sub,"mount")){ if(ac<3){ outc(C_ERR,"usage: orbfs mount <disk>\n"); return 1; } int r=orbfs_mount((int)parse_u64(av[2],&o)); if(r){ outc(C_ERR,r==-2?"no ORBFS on that disk\n":"mount failed\n"); return 1; } out("mounted\n"); return 0; }
    if(!orbfs_mounted()){ outc(C_ERR,"ORBFS not mounted. Use: orbfs format <disk> --yes  or  orbfs mount <disk>\n"); return 1; }
    if(!strcmp(sub,"list")||!strcmp(sub,"info")){ out("%-32s %s\n","NAME","SIZE"); const orbfs_ent_t *e; for(int i=0;(e=orbfs_entry(i));i++) out("%-32s %u\n",e->name,e->size);
        outc(C_DIM,"%lu MiB free (flat namespace, deleted space is not reclaimed)\n",orbfs_free_sectors()>>11); return 0; }
    if(!strcmp(sub,"save")){ if(ac<3){ outc(C_ERR,"usage: orbfs save <ramfs-file> [name]\n"); return 1; } int n=fs_lookup(av[2],cwd); fsnode_t *f=fs_node(n); if(!f||f->dir){ outc(C_ERR,"no such file\n"); return 1; }
        const char *nm=ac>3?av[3]:f->name; int r=orbfs_save(nm,f->data,f->size); if(r){ outc(C_ERR,"save failed (%d)\n",r); return 1; } kprintf("[orbfs] saved %s %lu bytes\n",nm,(unsigned long)f->size); out("saved %s (%lu bytes)\n",nm,(unsigned long)f->size); return 0; }
    if(!strcmp(sub,"load")){ if(ac<3){ outc(C_ERR,"usage: orbfs load <name> [ramfs-file]\n"); return 1; } uint8_t *b=kmalloc(1<<20); if(!b){ outc(C_ERR,"out of memory\n"); return 1; } size_t sz=0;
        int r=orbfs_load(av[2],b,1<<20,&sz); if(r){ kfree(b); outc(C_ERR,"load failed (%d)\n",r); return 1; }
        const char *dst=ac>3?av[3]:av[2]; int n=fs_lookup(dst,cwd); if(n<0) n=fs_create(dst,cwd,false); if(n<0||fs_write(n,b,sz,false)<0){ kfree(b); outc(C_ERR,"cannot write ramfs file\n"); return 1; }
        kfree(b); kprintf("[orbfs] loaded %s %lu bytes\n",av[2],(unsigned long)sz); out("loaded %s (%lu bytes)\n",dst,(unsigned long)sz); return 0; }
    if(!strcmp(sub,"remove")){ if(ac<3){ outc(C_ERR,"usage: orbfs remove <name>\n"); return 1; } if(orbfs_remove(av[2])){ outc(C_ERR,"no such file\n"); return 1; } out("removed\n"); return 0; }
    outc(C_ERR,"usage: orbfs format|mount|list|save|load|remove\n"); return 1; }
static int c_install(int ac,char **av){ bool o; if(ac<3||strcmp(av[2],"--yes")){ outc(C_ERR,"usage: install <disk> --yes\nThis ERASES the whole disk (MBR + 128 MiB EFI System Partition) and makes it UEFI-bootable.\n"); return 1; }
    int d=(int)parse_u64(av[1],&o); out("installing ORBIX to disk %d ...\n",d); int r=install_to_disk(d);
    if(r){ outc(C_ERR,"install failed (%d)\n",r); return 1; } out("done. Remove the ISO and boot this disk with UEFI. (no BIOS boot, no ORBFS on this disk)\n"); return 0; }
/* ---------- process / memory / disk ---------- */
static void worker_fn(void *arg){ (void)arg; extern uint64_t *sched_my_counter(void); volatile uint64_t *c=sched_my_counter();
    kprintf("[sched] worker alive\n"); for(;;){ (*c)++; } }
static int c_proclist(int ac,char **av){ (void)ac;(void)av; thread_info_t t;
    out("%-5s %-14s %-9s %-10s %s\n","PID","NAME","STATE","CPU TICKS","COUNTER");
    for(int i=0;sched_info(i,&t);i++) out("%-5d %-14s %-9s %-10lu %lu\n",t.pid,t.name,t.state==2?"running":"ready",t.ticks,t.counter);
    outc(C_DIM,"(1 CPU; kernel threads in ring 0; ring 3 programs run one at a time via `run`)  context switches: %lu\n",g_sched_switches); return 0; }
static int c_procspawn(int ac,char **av){ (void)ac;(void)av; int id=sched_spawn("worker",worker_fn,0);
    if(id<0){ outc(C_ERR,"cannot spawn: no free slot or memory\n"); return 1; } out("spawned kernel thread pid %d (busy counter loop, preempted by the timer)\n",id); return 0; }
static int c_prockill(int ac,char **av){ if(ac<2){ outc(C_ERR,"usage: process kill <pid>\n"); return 1; }
    int pid=0; for(const char*p=av[1];*p;p++){ if(*p<'0'||*p>'9'){ outc(C_ERR,"bad pid\n"); return 1; } pid=pid*10+(*p-'0'); }
    if(sched_kill(pid)){ outc(C_ERR,"cannot kill %s\n",pid==0?"pid 0 (kernel)":"- no such thread"); return 1; } out("killed pid %d\n",pid); return 0; }
static int c_procinfo(int ac,char **av){ if(ac<2){ outc(C_ERR,"usage: process info <pid>\n"); return 1; } int pid=0; for(const char*p=av[1];*p;p++) pid=pid*10+(*p-'0');
    thread_info_t t; for(int i=0;sched_info(i,&t);i++) if(t.pid==pid){ out("PID %d  %s  kernel thread  state %s  cpu ticks %lu  counter %lu\n",t.pid,t.name,t.state==2?"running":"ready",t.ticks,t.counter); return 0; }
    outc(C_ERR,"no such process: %s\n",av[1]); return 1; }
static int c_meminfo(int ac,char **av){ (void)ac;(void)av;
    out("Physical (usable) : %lu MiB\n",g_boot.mem_usable>>20);
    out("  PMM frames     : %lu total, %lu free (4 KiB each)\n",pmm_total_pages(),pmm_free_pages());
    out("Kernel heap      : %lu KiB used of %lu KiB\n",heap_used()>>10,heap_size()>>10);
    out("HHDM offset      : %lx\n",g_boot.hhdm);
    outc(C_DIM,"Paging: bootloader page tables (own VMM not implemented yet)\n"); return 0; }
static void fat_emit(const char *n,bool dir,uint32_t sz){ if(dir) out("%-40s <DIR>\n",n); else out("%-40s %u bytes\n",n,sz); }
static int c_fat(int ac,char **av){ if(ac<2){ out("usage: fat mount <disk> | fat ls [path] | fat cat <path> | fat copy <path> [name] | fat put <file> <path> | fat mkdir <path> | fat rm <path>   (FAT12/16/32/exFAT)\n"); return 1; }
    if(!strcmp(av[1],"mount")){ int d=ac>2?(int)katoi(av[2]):0; int r=fat_mount(d); if(r<0){ outc(C_ERR,"cannot mount disk %d as FAT (error %d)\n",d,r); return 1; } out("Mounted disk %d (%s)\n",d,r==4?"exFAT":r==3?"FAT32":r==2?"FAT16":"FAT12"); return 0; }
    if(fat_mounted_disk()<0){ outc(C_ERR,"no FAT disk mounted (use: fat mount <disk>)\n"); return 1; }
    if(!strcmp(av[1],"ls")){ int r=fat_ls(ac>2?av[2]:"/",fat_emit); if(r){ outc(C_ERR,"no such directory\n"); return 1; } return 0; }
    if(!strcmp(av[1],"cat")||!strcmp(av[1],"copy")){ if(ac<3){ outc(C_ERR,"path needed\n"); return 1; } uint8_t *b; uint32_t n; int r=fat_read(av[2],&b,&n); if(r){ outc(C_ERR,"cannot read %s (%d; files up to 8 MiB)\n",av[2],r); return 1; }
        if(!strcmp(av[1],"cat")){ for(uint32_t i=0;i<n&&i<4000;i++) out("%c",(b[i]>=32&&b[i]<127)||b[i]=='\n'?b[i]:(b[i]=='\r'?' ':'.')); out("\n"); kfree(b); return 0; }
        const char *nm=ac>3?av[3]:av[2]; if(ac<=3){ for(const char *p=av[2];*p;p++) if(*p=='/') nm=p+1; } int nd=fs_lookup(nm,cwd); if(nd<0) nd=fs_create(nm,cwd,false); if(nd<0||fs_write(nd,b,n,false)<0){ outc(C_ERR,"cannot save %s\n",nm); kfree(b); return 1; } kprintf("[fat] copied %s -> %s (%u bytes)\n",av[2],nm,n); out("Copied %s (%u bytes)\n",nm,n); kfree(b); return 0; }
    if(!strcmp(av[1],"put")){ if(ac<4){ outc(C_ERR,"usage: fat put <local file> <fat path>\n"); return 1; } int nd=fs_lookup(av[2],cwd); fsnode_t *fn=nd>=0?fs_node(nd):0; if(!fn||fn->dir){ outc(C_ERR,"no such file: %s\n",av[2]); return 1; }
        int r=fat_write(av[3],fn->data,(uint32_t)fn->size); if(r){ outc(C_ERR,"cannot write %s (%d)\n",av[3],r); return 1; } kprintf("[fat] wrote %s -> %s (%u bytes)\n",av[2],av[3],(unsigned)fn->size); out("wrote %u bytes to %s\n",(unsigned)fn->size,av[3]); return 0; }
    if(!strcmp(av[1],"mkdir")){ if(ac<3||fat_mkdir(av[2])){ outc(C_ERR,"cannot create directory\n"); return 1; } return 0; }
    if(!strcmp(av[1],"rm")){ if(ac<3||fat_rm(av[2])){ outc(C_ERR,"cannot remove (missing, or directory not empty)\n"); return 1; } return 0; }
    outc(C_ERR,"unknown fat command\n"); return 1; }
static int c_ext4(int ac,char **av){ if(ac<2){ out("usage: ext4 mount <disk> | ext4 ls [path] | ext4 cat <path> | ext4 copy <path> [name]   (ext2/3/4, read-only)\n"); return 1; }
    if(!strcmp(av[1],"mount")){ int d=ac>2?(int)katoi(av[2]):0; int r=ext4_mount(d); if(r){ outc(C_ERR,"cannot mount disk %d as ext2/3/4 (error %d)\n",d,r); return 1; } out("Mounted disk %d (ext, read-only)\n",d); return 0; }
    if(!ext4_mounted()){ outc(C_ERR,"no ext disk mounted (use: ext4 mount <disk>)\n"); return 1; }
    if(!strcmp(av[1],"ls")){ if(ext4_ls(ac>2?av[2]:"/",fat_emit)){ outc(C_ERR,"no such directory\n"); return 1; } return 0; }
    if((!strcmp(av[1],"cat")||!strcmp(av[1],"copy"))&&ac>2){ uint8_t *b; uint32_t n; int r=ext4_read(av[2],&b,&n); if(r){ outc(C_ERR,"cannot read %s (%d; regular files up to 8 MiB)\n",av[2],r); return 1; }
        if(!strcmp(av[1],"cat")){ for(uint32_t i=0;i<n&&i<4000;i++) out("%c",(b[i]>=32&&b[i]<127)||b[i]=='\n'?b[i]:'.'); out("\n"); kfree(b); return 0; }
        const char *nm=ac>3?av[3]:av[2]; if(ac<=3){ for(const char *p=av[2];*p;p++) if(*p=='/') nm=p+1; } int nd=fs_lookup(nm,cwd); if(nd<0) nd=fs_create(nm,cwd,false); if(nd<0||fs_write(nd,b,n,false)<0){ outc(C_ERR,"cannot save %s\n",nm); kfree(b); return 1; }
        kprintf("[ext4] copied %s -> %s (%u bytes)\n",av[2],nm,(unsigned)n); out("copied %u bytes to %s\n",(unsigned)n,nm); kfree(b); return 0; }
    outc(C_ERR,"unknown ext4 command\n"); return 1; }
static int c_ntfs(int ac,char **av){ if(ac<2){ out("usage: ntfs mount <disk> | ntfs ls [path] | ntfs cat <path> | ntfs copy <path> [name]   (NTFS, read-only)\n"); return 1; }
    if(!strcmp(av[1],"mount")){ int d=ac>2?(int)katoi(av[2]):0; int r=ntfs_mount(d); if(r){ outc(C_ERR,"cannot mount disk %d as NTFS (error %d)\n",d,r); return 1; } out("Mounted disk %d (NTFS, read-only)\n",d); return 0; }
    if(!ntfs_mounted()){ outc(C_ERR,"no NTFS disk mounted (use: ntfs mount <disk>)\n"); return 1; }
    if(!strcmp(av[1],"ls")){ if(ntfs_ls(ac>2?av[2]:"/",fat_emit)){ outc(C_ERR,"no such directory\n"); return 1; } return 0; }
    if((!strcmp(av[1],"cat")||!strcmp(av[1],"copy"))&&ac>2){ uint8_t *b; uint32_t n; int r=ntfs_read(av[2],&b,&n); if(r){ outc(C_ERR,"cannot read %s (%d; regular files up to 8 MiB)\n",av[2],r); return 1; }
        if(!strcmp(av[1],"cat")){ for(uint32_t i=0;i<n&&i<4000;i++) out("%c",(b[i]>=32&&b[i]<127)||b[i]=='\n'?b[i]:'.'); out("\n"); kfree(b); return 0; }
        const char *nm=ac>3?av[3]:av[2]; if(ac<=3){ for(const char *p=av[2];*p;p++) if(*p=='/') nm=p+1; } int nd=fs_lookup(nm,cwd); if(nd<0) nd=fs_create(nm,cwd,false); if(nd<0||fs_write(nd,b,n,false)<0){ outc(C_ERR,"cannot save %s\n",nm); kfree(b); return 1; }
        kprintf("[ntfs] copied %s -> %s (%u bytes)\n",av[2],nm,(unsigned)n); out("copied %u bytes to %s\n",(unsigned)n,nm); kfree(b); return 0; }
    outc(C_ERR,"unknown ntfs command\n"); return 1; }
static int c_disklist(int ac,char **av){ (void)ac;(void)av;
    if(!disk_count()){ outc(C_WARN,"No disks found. "); out("Supported: SATA (AHCI), NVMe and USB mass storage (BOT, 512-byte sectors, no hubs).\n"); return 1; }
    out("%-5s %-34s %-10s %s\n","DISK","MODEL","SIZE","BUS"); for(int i=0;i<disk_count();i++){ const disk_t *d=disk_get(i); out("%-5d %-34s %-6lu MiB %s\n",i,d->model,d->sectors>>11,d->port==100?"NVMe":"SATA/AHCI"); } return 0; }
static int c_diskread(int ac,char **av){ if(ac<4){ outc(C_ERR,"usage: disk read <disk> <lba>\n"); return 1; } bool o1,o2; uint64_t dk=parse_u64(av[2],&o1), lba=parse_u64(av[3],&o2);
    if(!o1||!o2){ outc(C_ERR,"numbers expected\n"); return 1; } static uint8_t b[512]; int r=odisk_read((int)dk,lba,1,b);
    if(r){ outc(C_ERR,"read failed (%d)\n",r); return 1; } kprintf("[ahci] read lba=%lu ok: %.16s\n",lba,(char*)b);
    for(int i=0;i<128;i+=16){ out("%04x  ",i); for(int j=0;j<16;j++) out("%02x ",b[i+j]); out(" "); for(int j=0;j<16;j++) out("%c",b[i+j]>=32&&b[i+j]<127?b[i+j]:'.'); out("\n"); }
    outc(C_DIM,"(first 128 of 512 bytes; raw sector writes are not exposed; use orbfs)\n"); return 0; }
static int c_diskusage(int ac,char **av){ (void)ac;(void)av; size_t u=0; for(int i=0;i<256;i++){ fsnode_t *n=fs_node(i); if(n) u+=n->size; }
    out("ramfs: %d nodes, %lu bytes in files. Persistent disks: not implemented.\n",fs_count(),(uint64_t)u); return 0; }

/* ---------- file ---------- */
static int flist(int ac,char **av){ int d=cwd; if(ac>2){ d=fs_lookup(av[2],cwd); if(d<0){ outc(C_ERR,"not found: %s\n",av[2]); return 1; } }
    fsnode_t *n=fs_node(d); if(!n->dir){ out("%s  %lu bytes\n",n->name,(uint64_t)n->size); return 0; }
    int ch[64]; int c=fs_children(d,ch,64); if(!c) outc(C_DIM,"(empty)\n");
    for(int i=0;i<c;i++){ fsnode_t *e=fs_node(ch[i]); if(e->dir) outc(C_ACC,"%-6s %-10s %s/\n","dir","-",e->name); else out("%-6s %-10lu %s\n","file",(uint64_t)e->size,e->name); }
    return 0; }
static int fcreate(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: file create <path>\n"); return 1; } int r=fs_create(av[2],cwd,false);
    if(r<0){ outc(C_ERR,"cannot create '%s' (%s)\n",av[2], r==-3?"exists":r==-2?"no such directory":"invalid/full"); return 1; } return 0; }
static int fmkdir(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: file mkdir <path>\n"); return 1; } int r=fs_create(av[2],cwd,true);
    if(r<0){ outc(C_ERR,"cannot create directory '%s'\n",av[2]); return 1; } return 0; }
static int fremove(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: file remove <path>\n"); return 1; } int n=fs_lookup(av[2],cwd);
    if(n<0){ outc(C_ERR,"not found: %s\n",av[2]); return 1; } int r=fs_remove(n);
    if(r==-2){ outc(C_ERR,"directory not empty\n"); return 1; } if(r){ outc(C_ERR,"cannot remove\n"); return 1; } return 0; }
static int fread(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: file read <path>\n"); return 1; } int n=fs_lookup(av[2],cwd); fsnode_t *f=fs_node(n);
    if(!f){ outc(C_ERR,"not found: %s\n",av[2]); return 1; } if(f->dir){ outc(C_ERR,"is a directory\n"); return 1; }
    if(f->size){ out("%s",(char*)f->data); if(f->data[f->size-1]!='\n') out("\n"); } return 0; }
static int fwrite_(int ac,char **av){ if(ac<4){ outc(C_ERR,"usage: file write <path> <text...>\n"); return 1; }
    int n=fs_lookup(av[2],cwd); if(n<0){ n=fs_create(av[2],cwd,false); if(n<0){ outc(C_ERR,"cannot create '%s'\n",av[2]); return 1; } }
    char b[512]; size_t o=0; for(int i=3;i<ac && o<500;i++){ size_t l=strlen(av[i]); if(o+l>500) l=500-o; memcpy(b+o,av[i],l); o+=l; if(i+1<ac) b[o++]=' '; } b[o++]='\n';
    if(fs_write(n,b,o,false)){ outc(C_ERR,"write failed\n"); return 1; } return 0; }
static int fcopy_(int ac,char **av,bool mv){ if(ac<4){ outc(C_ERR,"usage: file %s <src> <dst>\n",mv?"move":"copy"); return 1; }
    int s=fs_lookup(av[2],cwd); fsnode_t *f=fs_node(s); if(!f){ outc(C_ERR,"not found: %s\n",av[2]); return 1; }
    if(f->dir){ outc(C_ERR,"directories are not supported yet\n"); return 1; }
    int d=fs_lookup(av[3],cwd); if(d>=0 && fs_node(d)->dir){ char p[96]; ksnprintf(p,sizeof p,"%s/%s",av[3],f->name); d=fs_create(p,cwd,false); }
    else if(d<0) d=fs_create(av[3],cwd,false);
    if(d<0){ outc(C_ERR,"cannot create destination\n"); return 1; }
    if(d==s){ outc(C_ERR,"source and destination are the same\n"); return 1; }
    if(fs_write(d,f->data?f->data:(uint8_t*)"",f->size,false)){ outc(C_ERR,"copy failed\n"); return 1; }
    if(mv) fs_remove(s); return 0; }
static int fcopy(int ac,char **av){ return fcopy_(ac,av,false); }
static int fmove(int ac,char **av){ return fcopy_(ac,av,true); }
static int fcd(int ac,char **av){ if(ac<3){ cwd=0; return 0; } int n=fs_lookup(av[2],cwd); if(n<0||!fs_node(n)->dir){ outc(C_ERR,"not a directory: %s\n",av[2]); return 1; } cwd=n; return 0; }
static int fpwd(int ac,char **av){ (void)ac;(void)av; char p[160]; fs_path(cwd,p,sizeof p); out("%s\n",p); return 0; }

/* ---------- uygulanmamis alt sistemler (durust cevap) ---------- */
static int c_hwpci(int ac,char **av){ (void)ac;(void)av; out("%-8s %-10s %-28s %s\n","BDF","ID","DEVICE","DRIVER");
    for(int i=0;i<pci_count();i++){ const pci_dev_t *d=pci_get(i); const char *dn=pci_device_name(d->vendor,d->device); char nm[64];
        ksnprintf(nm,sizeof nm,"%s %s",pci_vendor_name(d->vendor),dn[0]?dn:pci_class_name(d->cls,d->sub));
        out("%02x:%02x.%x  %04x:%04x  %-28s ",d->bus,d->dev,d->fn,d->vendor,d->device,nm); const char *dr=pci_driver(d); outc(dr[0]=='n'?C_WARN:C_OK,"%s\n",dr); }
    outc(C_DIM,"%d devices. Only the framebuffer/PS2/PIT/serial are driven; everything else is detected only.\n",pci_count()); return 0; }
static int c_hwcpu(int ac,char **av){ (void)ac;(void)av; char v[16],b[64],f[200]; cpu_vendor(v); cpu_brand(b); cpu_features(f,sizeof f);
    out("Model    : %s\nVendor   : %s\nFeatures : %s\nCores    : 1 in use (SMP/APIC not implemented)\n",b,v,f); return 0; }
static void ipstr(uint32_t ip,char *o){ ksnprintf(o,20,"%u.%u.%u.%u",ip>>24,(ip>>16)&255,(ip>>8)&255,ip&255); }
static int c_netstatus(int ac,char **av){ (void)ac;(void)av; if(!net_present()){ not_impl("network","No supported NIC (only Intel e1000/e1000e is implemented)."); return 1; }
    uint8_t m[6]; char a[20],g[20]; net_mac(m); ipstr(net_getip(),a); ipstr(net_getgw(),g);
    out("Interface : e1000   link %s\nMAC       : %02x:%02x:%02x:%02x:%02x:%02x\nIPv4      : %s/24  gateway %s\nPackets   : rx %lu  tx %lu\n",
        net_link()?"UP":"DOWN",m[0],m[1],m[2],m[3],m[4],m[5],a,g,net_rxcount(),net_txcount());
    outc(C_DIM,"Implemented: Ethernet, ARP, IPv4, ICMP, UDP, DHCP, DNS. Not implemented: IPv6, Wi-Fi.\n"); return 0; }
static int c_netping(int ac,char **av){ uint32_t ip; if(ac<3||!net_parse_ip(av[2],&ip)){ outc(C_ERR,"usage: network ping <a.b.c.d>\n"); return 1; }
    int ok=0; for(int i=0;i<4;i++){ int t=0; int r=net_ping(ip,&t);
        if(r==0){ ok++; out("reply from %s: seq=%d time=%s%d ms\n",av[2],i+1,t<=1?"<":"",t<=1?10:t*10); }
        else if(r==-1){ outc(C_ERR,"no ARP reply for next hop (is the cable/gateway up?)\n"); break; } else if(r==-3){ outc(C_ERR,"no network driver\n"); return 1; }
        else outc(C_WARN,"request timed out (seq=%d)\n",i+1); }
    out("%d/4 replies\n",ok); return ok?0:1; }
static int c_netdhcp(int ac,char **av){ (void)ac;(void)av; int r=net_dhcp(); if(r){ outc(C_ERR,"DHCP failed (%d): no server answered\n",r); return 1; } uint32_t ip=net_getip(),gw=net_getgw(),dn=net_getdns();
    out("lease: %u.%u.%u.%u  gateway %u.%u.%u.%u  dns %u.%u.%u.%u\n",ip>>24,ip>>16&255,ip>>8&255,ip&255,gw>>24,gw>>16&255,gw>>8&255,gw&255,dn>>24,dn>>16&255,dn>>8&255,dn&255); return 0; }
static int c_netresolve(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: network resolve <name>\n"); return 1; } uint32_t ip; int r=net_resolve(av[2],&ip);
    if(r){ outc(C_ERR,"resolve failed (%d): %s\n",r,r==-2?"DNS server did not answer":(r==-5||r==-6)?"DNS server answered with an error / no A record":"see code"); return 1; } out("%s -> %u.%u.%u.%u\n",av[2],ip>>24,ip>>16&255,ip>>8&255,ip&255); kprintf("[net] resolved %s\n",av[2]); return 0; }
static int c_netcfg(int ac,char **av){ uint32_t ip,gw; if(ac<4||!net_parse_ip(av[2],&ip)||!net_parse_ip(av[3],&gw)){ outc(C_ERR,"usage: network configure <ip> <gateway>   e.g. 10.0.2.15 10.0.2.2\n"); return 1; }
    net_setip(ip,gw); out("IPv4 set (static, /24). Use 'network dhcp' for DHCP.\n"); return 0; }
static fsnode_t *need_file(const char *p){ int n=fs_lookup(p,cwd); fsnode_t *f=fs_node(n); if(!f||f->dir){ outc(C_ERR,"no such file: %s\n",p); return 0; } return f; }
extern const uint8_t up_hello[],up_hello_end[],up_sysinfo[],up_sysinfo_end[],up_crash[],up_crash_end[],up_fileio[],up_fileio_end[],up_wget[],up_wget_end[],up_libctest[],up_libctest_end[],up_guidemo[],up_guidemo_end[],up_isotest[],up_isotest_end[];
static void user_write(const char *b,size_t n){ char t[257]; while(n){ size_t c=n>256?256:n; memcpy(t,b,c); t[c]=0; out("%s",t); b+=c; n-=c; } if(T){ const char *rp=term_reply(T); if(rp) user_tty_input(rp,strlen(rp)); } }
static void install_progs(int a,int b){ struct { const char *n; const uint8_t *s,*e; } p[]={{"hello",up_hello,up_hello_end},{"sysinfo",up_sysinfo,up_sysinfo_end},{"crash",up_crash,up_crash_end},{"fileio",up_fileio,up_fileio_end},{"wget",up_wget,up_wget_end},{"libctest",up_libctest,up_libctest_end},{"guidemo",up_guidemo,up_guidemo_end},{"isotest",up_isotest,up_isotest_end}};
    if(fs_lookup("/bin",0)<0) fs_create("/bin",0,true); if(fs_lookup("/home",0)<0) fs_create("/home",0,true); if(fs_lookup("/tmp",0)<0) fs_create("/tmp",0,true);
    for(int i=a;i<b;i++){ char path[32]; ksnprintf(path,sizeof path,"/bin/%s",p[i].n); int n=fs_create(path,0,false); if(n>=0) fs_write(n,p[i].s,p[i].e-p[i].s,false); } }
/* order: 0 hello 1 sysinfo 2 crash 3 fileio 4 wget 5 libctest 6 guidemo. Only wget is a normal tool; the rest are developer self-test programs (command: testprogs). */
extern const uint8_t up_ldmusl[], up_ldmusl_end[];
void shell_install_bin(void){ install_progs(4,5); if(fs_lookup("/lib",0)<0) fs_create("/lib",0,true); int n=fs_create("/lib/ld-musl-x86_64.so.1",0,false); if(n>=0) fs_write(n,up_ldmusl,up_ldmusl_end-up_ldmusl,false); }
static int c_testprogs(int ac,char **av){ install_progs(0,4); install_progs(5,8); out("Installed developer test programs in /bin: hello sysinfo crash fileio libctest guidemo isotest\n"); return 0; }
static const char *resolve_cmd(const char *n,char *buf,int cap){
    if(strchr_(n,'/')) return n; ksnprintf(buf,cap,"/bin/%s",n); if(fs_lookup(buf,0)>0) return buf;
    int pd=fs_lookup("/pkg",0); if(pd>0){ int k[64]; int c=fs_children(pd,k,64); for(int i=0;i<c;i++){ ksnprintf(buf,cap,"/pkg/%s/bin/%s",fs_node(k[i])->name,n); if(fs_lookup(buf,0)>0) return buf; } }
    return n; }
static int c_run(int ac,char **av){ if(ac<2){ outc(C_ERR,"usage: run <program>   e.g. run hello   or   run /bin/hello\n"); return 1; } char rb[160]; av[1]=(char*)resolve_cmd(av[1],rb,sizeof rb); fsnode_t *f=need_file(av[1]); if(!f) return 1; user_set_output(user_write); int code=0;
    { char ab[160]=""; size_t k=0; for(int i=2;i<ac;i++){ for(const char *q=av[i];*q&&k<158;q++) ab[k++]=*q; if(i+1<ac&&k<158) ab[k++]=' '; } ab[k]=0; user_set_args(ab); } user_set_cwd(cwd); user_set_name(av[1]); kprintf("[user] run %s\n",av[1]); int r=user_run(f->data,f->size,&code); if(r){ outc(C_ERR,"cannot run: %s\n",r==-1?"not an ELF64 file":r==-2?"not an x86-64 executable":r==-4?"its dynamic loader is not in /lib (only musl's is included)":"cannot load (too large or bad segments)"); return 1; }
    if(code<=-1000){ outc(C_ERR,"[process crashed: exception #%d - the kernel survived]\n",-1000-code); kprintf("[user] crash contained\n"); return 1; } out("[process exited with code %d]\n",code); kprintf("[user] exit code %d\n",code); return 0; }
static int c_sync(int ac,char **av){ (void)ac;(void)av; int sv=0; int r=orbfs_sync_home(&sv); if(r<0){ outc(C_ERR,"ORBFS not mounted (orbfs format <disk> --yes or orbfs mount <disk>)\n"); return 1; } out("synced /home: %d files, %d written\n",r,sv); return 0; }
static int ar_print(const char *n,size_t sz,bool dir,const uint8_t *d,void *u){ (void)d;(void)u; out("%s %8lu  %s\n",dir?"d":"-",(unsigned long)sz,n); return 0; }
static int c_archive(int ac,char **av){ const char *sub=ac>1?av[1]:"";
    if(!strcmp(sub,"list")&&ac>=3){ fsnode_t *f=need_file(av[2]); if(!f) return 1; int r=tar_walk(f->data,f->size,ar_print,0); if(r<0){ outc(C_ERR,"not a valid tar archive\n"); return 1; } out("%d entries\n",r); return 0; }
    if(!strcmp(sub,"extract")&&ac>=3){ fsnode_t *f=need_file(av[2]); if(!f) return 1; int r=tar_extract(f->data,f->size,ac>3?av[3]:"",cwd); if(r<0){ outc(C_ERR,"extract failed (%d)\n",r); return 1; } out("extracted %d files\n",r); return 0; }
    if(!strcmp(sub,"create")&&ac>=4){ int nodes[16]; const char *names[16]; int k=0; for(int i=3;i<ac&&k<16;i++){ int n=fs_lookup(av[i],cwd); fsnode_t *f=fs_node(n); if(!f||f->dir){ outc(C_ERR,"not a file: %s\n",av[i]); return 1; } nodes[k]=n; names[k]=av[i]; k++; }
        size_t sz; uint8_t *b=tar_create(k,nodes,names,&sz); if(!b){ outc(C_ERR,"out of memory\n"); return 1; } int d=fs_lookup(av[2],cwd); if(d<0) d=fs_create(av[2],cwd,false);
        int r=(d<0)?-1:fs_write(d,b,sz,false); kfree(b); if(r){ outc(C_ERR,"cannot write archive\n"); return 1; } out("created %s (%lu bytes, %d files; ustar, no compression)\n",av[2],(unsigned long)sz,k); return 0; }
    outc(C_ERR,"usage: archive create <out.tar> <files...> | list <tar> | extract <tar> [dir]\n"); return 1; }
static int c_pkginstall(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: package install <file.tar>   (tar with a PACKAGE manifest: name=.. version=.. description=..)\n"); return 1; } fsnode_t *f=need_file(av[2]); if(!f) return 1;
    char nm[32]; int r=opm_install(f->data,f->size,nm); if(r<0){ outc(C_ERR,"install failed (%d): %s\n",r,r==-2?"no PACKAGE manifest with name=":r==-5?"already installed":r==-3?"bad package name":"invalid archive"); return 1; } out("installed %s (%d files) into /pkg/%s\n",nm,r,nm); return 0; }
static int c_pkglist(int ac,char **av){ (void)ac;(void)av; char n[32],v[16],d[48]; int c=0; out("%-16s %-8s %s\n","PACKAGE","VERSION","DESCRIPTION"); for(int i=0;opm_list(i,n,v,d);i++){ out("%-16s %-8s %s\n",n,v,d); c++; } outc(C_DIM,"%d installed (local packages only; no repositories, no TCP)\n",c); return 0; }
static int c_pkgsearch(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: package search <text>\n"); return 1; } char n[32],v[16],d[48]; int c=0; for(int i=0;opm_list(i,n,v,d);i++) if(strstr(n,av[2])||strstr(d,av[2])){ out("%-16s %s\n",n,d); c++; } outc(C_DIM,"%d match(es) among installed packages\n",c); return 0; }
static int c_pkgremove(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: package remove <name>\n"); return 1; } if(opm_remove(av[2])){ outc(C_ERR,"not installed: %s\n",av[2]); return 1; } out("removed %s\n",av[2]); return 0; }
/* ---------- ag: download / http ---------- */
static uint8_t *dl_buf; 
static int c_download(int ac,char **av){ if(ac<2){ outc(C_ERR,"usage: download <http(s)://host[:port]/path> [file]\n"); return 1; }
    if(!dl_buf) dl_buf=kmalloc(FS_MAXFILE); if(!dl_buf){ outc(C_ERR,"out of memory\n"); return 1; } int st; char e[96]; out("Downloading %s ...\n",av[1]); int n=http_get(av[1],dl_buf,FS_MAXFILE,&st,e,sizeof e);
    if(n<0){ outc(C_ERR,"download failed: %s\n",e); return 1; } if(st!=200){ outc(C_ERR,"server answered HTTP %d (no file saved)\n",st); return 1; }
    const char *nm=ac>2?av[2]:0; if(!nm){ nm=av[1]; for(const char *p=av[1];*p;p++) if(*p=='/') nm=p+1; if(!*nm) nm="index.html"; }
    int nd=fs_lookup(nm,cwd); if(nd<0) nd=fs_create(nm,cwd,false); if(nd<0||fs_write(nd,dl_buf,n,false)<0){ outc(C_ERR,"cannot save %s\n",nm); return 1; } out("Saved %s (%d bytes)\n",nm,n); return 0; }
static int c_httpget(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: http get <http(s)://host[:port]/path>\n"); return 1; }
    if(!dl_buf) dl_buf=kmalloc(FS_MAXFILE); if(!dl_buf){ outc(C_ERR,"out of memory\n"); return 1; } int st; char e[96]; int n=http_get(av[2],dl_buf,FS_MAXFILE,&st,e,sizeof e);
    if(n<0){ outc(C_ERR,"request failed: %s\n",e); return 1; } out("HTTP %d, %d bytes\n",st,n); for(int i=0;i<n&&i<1500;i++) out("%c",dl_buf[i]=='\r'?' ':dl_buf[i]); out("\n"); return 0; }

/* ---------- orb: paket yoneticisi (ISO icindeki yerel depo) ---------- */
typedef struct { const char *name,*ver,*desc; const uint8_t *d,*e; } orb_ent_t; extern const orb_ent_t orb_repo[];
static const orb_ent_t *orb_find(const char *n){ for(int i=0;orb_repo[i].name;i++) if(!strcasecmp(orb_repo[i].name,n)) return &orb_repo[i]; return 0; }
static bool orb_inst(const char *n){ char p[64]; ksnprintf(p,sizeof p,"/pkg/%s",n); return fs_lookup(p,0)>0; }
static char orb_base[96]; static char orb_idx[8192]; static int orb_idx_n;
typedef struct { char name[32],ver[16],file[48],desc[64]; } rent_t;
static bool rent_next(int *pos,rent_t *r){ while(*pos<orb_idx_n){ int e=*pos; while(e<orb_idx_n&&orb_idx[e]!='\n') e++; char ln[200]; int l=e-*pos; if(l>199) l=199; memcpy(ln,orb_idx+*pos,l); ln[l]=0; *pos=e+1;
        if(!ln[0]||ln[0]=='#') continue; char *f[4]; int k=0; f[k++]=ln; for(char *p=ln;*p&&k<4;p++) if(*p=='|'){ *p=0; f[k++]=p+1; } if(k<4) continue;
        strncpy(r->name,f[0],31); r->name[31]=0; strncpy(r->ver,f[1],15); r->ver[15]=0; strncpy(r->file,f[2],47); r->file[47]=0; strncpy(r->desc,f[3],63); r->desc[63]=0; return true; } return false; }
static bool rent_find(const char *n,rent_t *r){ int pos=0; while(rent_next(&pos,r)) if(!strcasecmp(r->name,n)) return true; return false; }
static int c_orbrepo(int ac,char **av){ if(ac>=3){ if(strncmp(av[2],"http://",7)&&strncmp(av[2],"https://",8)){ outc(C_ERR,"repository URL must start with http:// or https://\n"); return 1; } strncpy(orb_base,av[2],95); orb_base[95]=0; int l=strlen(orb_base); while(l>8&&orb_base[l-1]=='/') orb_base[--l]=0; orb_idx_n=0; out("Repository set to %s  (run: orb update)\n",orb_base); return 0; }
    out("Built-in repository: ISO\nRemote repository: %s\n",orb_base[0]?orb_base:"(none - set with: orb repo http://host[:port]/path)"); return 0; }
static int c_orbinstall(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: orb install <name> [name...]\n"); return 1; } int rc=0;
    for(int a=2;a<ac;a++){ const orb_ent_t *p=orb_find(av[a]);
        if(!p){ rent_t r; if(orb_base[0]&&rent_find(av[a],&r)){ if(orb_inst(r.name)){ out("%s is already installed\n",r.name); continue; }
                char url[220]; ksnprintf(url,sizeof url,"%s/%s",orb_base,r.file); if(!dl_buf) dl_buf=kmalloc(FS_MAXFILE); if(!dl_buf){ rc=1; continue; } int st; char e[96]; out("Downloading %s ...\n",r.file); int n=http_get(url,dl_buf,1<<20,&st,e,sizeof e);
                if(n<0||st!=200){ outc(C_ERR,"download failed: %s\n",n<0?e:"HTTP error"); rc=1; continue; } char nm[32]; int fr=opm_install(dl_buf,(size_t)n,nm); if(fr<0){ outc(C_ERR,"install of %s failed (error %d)\n",r.name,fr); rc=1; continue; }
                out("Installed %s %s (%d files) in /pkg/%s  [from %s]\n",r.name,r.ver,fr,nm,orb_base); continue; }
            outc(C_ERR,"package '%s' not found (try: orb update, orb search)\n",av[a]); rc=1; continue; }
        if(orb_inst(p->name)){ out("%s is already installed\n",p->name); continue; }
        char nm[32]; int r=opm_install(p->d,(size_t)(p->e-p->d),nm); if(r<0){ outc(C_ERR,"install of %s failed (error %d)\n",p->name,r); rc=1; continue; }
        out("Installed %s %s (%d files) in /pkg/%s\n",p->name,p->ver,r,p->name);
        char bp[80]; ksnprintf(bp,sizeof bp,"/pkg/%s/bin/%s",p->name,p->name); if(fs_lookup(bp,0)>0) out("  run it with: run %s\n",p->name); }
    return rc; }
static int c_orbremove(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: orb remove <name>\n"); return 1; } if(opm_remove(av[2])){ outc(C_ERR,"%s is not installed\n",av[2]); return 1; } out("Removed %s\n",av[2]); return 0; }
static int c_orbsearch(int ac,char **av){ int c=0; out("%-16s %-8s %-10s %s\n","PACKAGE","VERSION","STATUS","DESCRIPTION");
    for(int i=0;orb_repo[i].name;i++){ if(ac>=3&&!strstr(orb_repo[i].name,av[2])&&!strstr(orb_repo[i].desc,av[2])) continue; out("%-16s %-8s %-10s %s\n",orb_repo[i].name,orb_repo[i].ver,orb_inst(orb_repo[i].name)?"installed":"-",orb_repo[i].desc); c++; }
    { rent_t r; int pos=0; while(rent_next(&pos,&r)){ if(orb_find(r.name)) continue; if(ac>=3&&!strstr(r.name,av[2])&&!strstr(r.desc,av[2])) continue; out("%-16s %-8s %-10s %s\n",r.name,r.ver,orb_inst(r.name)?"installed":"remote",r.desc); c++; } }
    if(!c) out("no matching packages\n"); return 0; }
static int c_orblist(int ac,char **av){ (void)ac;(void)av; char n[32],v[16],d[48]; int c=0; for(int i=0;opm_list(i,n,v,d);i++){ for(char *q=d;*q;q++) if(*q=='_') *q=' '; out("%-16s %-8s %s\n",n,v,d); c++; } if(!c) out("no packages installed (see: orb search)\n"); return 0; }
static int c_orbinfo(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: orb info <name>\n"); return 1; } const orb_ent_t *p=orb_find(av[2]); if(!p){ outc(C_ERR,"package '%s' not found\n",av[2]); return 1; }
    out("Name:        %s\nVersion:     %s\nDescription: %s\nSize:        %lu bytes\nStatus:      %s\n",p->name,p->ver,p->desc,(uint64_t)(p->e-p->d),orb_inst(p->name)?"installed":"not installed"); return 0; }
static int c_orbupdate(int ac,char **av){ (void)ac;(void)av; int n=0; while(orb_repo[n].name) n++; out("Built-in repository: %d packages.\n",n);
    if(!orb_base[0]){ outc(C_DIM,"No remote repository set. Use: orb repo http://host[:port]/path\n"); return 0; }
    static uint8_t ib[8192]; int st; char e[96]; out("Fetching %s/index.txt ...\n",orb_base); char url[200]; ksnprintf(url,sizeof url,"%s/index.txt",orb_base); int len=http_get(url,ib,sizeof ib-1,&st,e,sizeof e);
    if(len<0){ outc(C_ERR,"update failed: %s\n",e); return 1; } if(st!=200){ outc(C_ERR,"update failed: HTTP %d\n",st); return 1; } memcpy(orb_idx,ib,len); orb_idx_n=len;
    int c=0,pos=0; rent_t r; while(rent_next(&pos,&r)) c++; out("Remote repository: %d packages (no signature check - use only trusted servers; https:// is checked by TLS)\n",c); return 0; }
static int n_pkg(int ac,char **av){ (void)ac;(void)av; not_impl("package update/upgrade","Use 'orb' with a repository URL."); return 1; }
static int c_image(int ac,char **av){ char e[64]; const char *sub=ac>1?av[1]:"";
    if(!strcmp(sub,"demo")){ if(image_make_demo(ac>2?av[2]:"demo.bmp",cwd)){ outc(C_ERR,"cannot create demo\n"); return 1; } out("wrote %s (256x256 BMP)\n",ac>2?av[2]:"demo.bmp"); return 0; }
    if(!strcmp(sub,"view")&&ac>=3){ if(!image_load(av[2],cwd,e,sizeof e)){ outc(C_ERR,"%s\n",e); return 1; } wm_open(W_IMG); out("opened in Image Viewer\n"); return 0; }
    outc(C_ERR,"usage: image view <file.bmp> | image demo [name]   (BMP only)\n"); return 1; }
static int n_svc(int ac,char **av){ (void)ac;(void)av; not_impl("service control","orbix-init does not exist yet; kernel services cannot be stopped."); return 1; }
static int c_svclist(int ac,char **av){ (void)ac;(void)av; out("%-12s %-9s %s\n","SERVICE","STATE","TYPE");
    const char *s[][3]={{"timer-pit","running","kernel driver"},{"keyboard","running","kernel driver (PS/2)"},{"mouse","running","kernel driver (PS/2)"},
      {"serial-com1","running","kernel driver"},{"ramfs","running","kernel fs"},{"desktop","running","kernel-mode GUI"}};
    for(int i=0;i<6;i++){ out("%-12s ",s[i][0]); outc(C_OK,"%-9s ",s[i][1]); out("%s\n",s[i][2]); } return 0; }
static int c_svcstatus(int ac,char **av){ if(ac<3){ outc(C_ERR,"usage: service status <name>\n"); return 1; }
    const char *k[]={"timer-pit","keyboard","mouse","serial-com1","ramfs","desktop"}; for(int i=0;i<6;i++) if(!strcmp(k[i],av[2])){ out("%s: running\n",k[i]); return 0; }
    outc(C_ERR,"unknown service: %s\n",av[2]); return 1; }

/* parola sorma: yazilanlar ekrana basilmaz, gecmise girmez */
static void prompt(void);
static int pw_act; static char pw_user[24], pw_buf[64], pw_first[64]; static int pw_len;
static void pw_ask(int act,const char *user,const char *q){ pw_act=act; strncpy(pw_user,user,23); pw_user[23]=0; pw_len=0; term_puts(T,q); }
static void pw_done(void){
    pw_buf[pw_len]=0; int act=pw_act; pw_act=0; term_putc(T,'\n');
    if(act==1){ strcpy(pw_first,pw_buf); pw_ask(2,pw_user,"Repeat new password: "); }
    else if(act==2){ if(strcmp(pw_first,pw_buf)) outc(C_ERR,"passwords do not match\n"); else if(users_set_pw(pw_user,pw_buf)) outc(C_ERR,"cannot save password\n"); else outc(C_OK,pw_buf[0]?"password set for %s\n":"password removed for %s\n",pw_user); memset(pw_first,0,sizeof pw_first); }
    else if(act==3){ if(users_check(pw_user,pw_buf)){ users_switch(pw_user); char h[48]; ksnprintf(h,sizeof h,"/home/%s",pw_user); int d=fs_lookup(h,0); if(d>=0) cwd=d; kprintf("[users] su %s ok\n",pw_user); } else { outc(C_ERR,"su: wrong password\n"); kprintf("[users] su %s denied\n",pw_user); } }
    memset(pw_buf,0,sizeof pw_buf); if(!pw_act) prompt(); }
static int c_whoami(int ac,char **av){ (void)ac; (void)av; out("%s (uid %d)\n",users_name(users_current()),users_current()); return 0; }
static int c_users(int ac,char **av){ (void)ac; (void)av; const char *n; int id; bool pw; for(int i=0;!users_list(i,&n,&id,&pw);i++) out("%-18s uid %-6d %s\n",n,id,pw?"password":"no password"); return 0; }
static int c_useradd(int ac,char **av){ if(users_current()){ outc(C_ERR,"useradd: only root can do this\n"); return 1; } if(ac<2){ outc(C_ERR,"usage: useradd <name>\n"); return 1; }
    int r=users_add(av[1]); if(r){ outc(C_ERR,"useradd: %s\n",r==-1?"use 1-16 chars: a-z, 0-9, _ or -":r==-2?"user exists":r==-3?"too many users":"cannot save"); return 1; }
    out("user %s created, home /home/%s. Set a password with: passwd %s\n",av[1],av[1],av[1]); if(!users_has_pw("root")) outc(C_WARN,"root has no password, so any user can 'su root'. Run: passwd root\n"); return 0; }
static int c_userdel(int ac,char **av){ if(users_current()){ outc(C_ERR,"userdel: only root can do this\n"); return 1; } if(ac<2||users_del(av[1])){ outc(C_ERR,"usage: userdel <name> (not root; files are kept)\n"); return 1; } return 0; }
static int c_passwd(int ac,char **av){ const char *n=ac>1?av[1]:users_name(users_current()); if(!users_exists(n)){ outc(C_ERR,"passwd: no such user\n"); return 1; }
    if(users_current()&&strcmp(n,users_name(users_current()))){ outc(C_ERR,"passwd: only root can change another user's password\n"); return 1; } pw_ask(1,n,"New password (empty = none): "); return 0; }
static int c_su(int ac,char **av){ const char *n=ac>1?av[1]:"root"; if(!users_exists(n)){ outc(C_ERR,"su: no such user\n"); return 1; }
    if(users_current()&&users_has_pw(n)){ pw_ask(3,n,"Password: "); return 0; }
    users_switch(n); char h[48]; ksnprintf(h,sizeof h,"/home/%s",n); int d=fs_lookup(h,0); if(d>=0) cwd=d; kprintf("[users] su %s ok\n",n); return 0; }

/* terminale bagli Linux programi */
static bool tty_on;
static int tty_start(const char *prog,const char *args){
    if(g_boot.mode==MODE_RECOVERY){ outc(C_ERR,"not available in Recovery\n"); return 1; }
    int nd=fs_lookup(prog,cwd); if(nd<0){ char p[96]; ksnprintf(p,sizeof p,"/bin/%s",prog); nd=fs_lookup(p,0); }
    fsnode_t *f=nd>=0?fs_node(nd):0; if(!f||f->dir){ outc(C_ERR,"%s: not found\n",prog); return 1; }
    user_set_output(user_write); user_set_cwd(cwd); user_set_name(prog[0]=='/'?prog:f->name);
    char full[160]; fs_path(nd,full,sizeof full); user_set_name(full);
    int r=user_run_tty(f->data,f->size,f->name,args); if(r<0){ outc(C_ERR,"cannot start %s (%s)\n",prog,r==-4?"its dynamic loader is missing":r==-9?"a program is already attached":"bad or too large program"); return 1; }
    tty_on=true; len=pos=0; line[0]=0; user_tty_size(term_cols(T),term_rows(T)); return 0; }
static int c_linux(int ac,char **av){ if(ac<2){ out("usage: linux <program> [args]   (keyboard goes to the program; Ctrl+D end of input, Ctrl+C stop)\n"); return 1; }
    char ab[160]=""; size_t k=0; for(int i=2;i<ac;i++){ for(const char *q=av[i];*q&&k<158;q++) ab[k++]=*q; if(i+1<ac&&k<158) ab[k++]=' '; } ab[k]=0; return tty_start(av[1],ab); }
static int c_sh(int ac,char **av){ (void)ac; (void)av; const char *w[]={"busybox","/busybox","/home/busybox","/bin/busybox"};
    for(int i=0;i<4;i++){ int n=fs_lookup(w[i],cwd); if(n>=0) return tty_start(w[i],"sh -i"); }
    outc(C_ERR,"sh needs a static busybox binary. Copy one here (e.g. 'fat copy busybox') and run sh again.\n"); return 1; }
void shell_poll(void){ if(tty_on&&!user_tty_active()){ tty_on=false; len=pos=0; line[0]=0; term_reset_modes(T); term_putc(T,'\n'); prompt(); } }

static const cmd_t cmds[] = {
 {"linux",c_linux,"linux <program> [args]","Run a Linux program attached to the keyboard"},
 {"sh",c_sh,"sh","BusyBox shell (needs a busybox binary)"},
 {"whoami",c_whoami,"whoami","Show current user"},
 {"users",c_users,"users","List user accounts"},
 {"useradd",c_useradd,"useradd <name>","Create a user (root)"},
 {"userdel",c_userdel,"userdel <name>","Delete a user (root)"},
 {"passwd",c_passwd,"passwd [name]","Set a password"},
 {"su",c_su,"su [name]","Switch user"},
 {"help",c_help,"help [command]","Show commands"},
 {"clear",c_clear,"clear","Clear the terminal"},
 {"version",c_version,"version","Show ORBIX version"},
 {"about",c_about,"about","About ORBIX"},
 {"exit",c_exit,"exit","Close this terminal window"},
 {"echo",c_echo,"echo <text>","Print text"},
 {"uptime",c_uptime,"uptime","Time since boot"},
 {"fat",c_fat,"fat mount|ls|cat|copy","Read FAT12/16/32 disks (read-only)"},
 {"testprogs",c_testprogs,"testprogs","Install developer self-test programs into /bin"},
 {"gui",c_gui,"gui <program> [args]","Run a ring 3 program in the background (it may open a window)"},
 {"clip",c_clip,"clip [set text]","Show or set the clipboard (Ctrl+C/X/V in editor, Ctrl+Y/V in terminal)"},
 {"keymap",c_keymap,"keymap [tr|us]","Keyboard layout: Turkish Q or US (default US)"},
 {"tls",c_tls,"tls [addca file]","TLS status / add a CA certificate"},
 {"audio",c_audio,"audio","Audio device status (Intel HDA)"},
 {"play",c_play,"play <hz> [ms] | <wav>","Play a tone or WAV file via Intel HDA"},
 {"ext4",c_ext4,"ext4 mount|ls|cat|copy","Read ext2/3/4 disks (read-only)"},
 {"ntfs",c_ntfs,"ntfs mount|ls|cat|copy","Read NTFS disks (read-only)"},
 {"browse",c_browse,"browse [url]","Open the text web browser (http/https)"},
 {"bg",c_bg,"bg <program> [args]","Run a program in the background (own address space)"},
 {"beep",c_beep,"beep [hz] [ms]","PC speaker beep (for sound card output use: play)"},
 {"date",c_date,"date","Show RTC date and time"},
 {"theme",c_theme,"theme dark|light","Switch terminal/desktop theme"},
 {"system info",c_sysinfo,"system info","CPU, memory, display, boot info"},
 {"system status",c_sysstatus,"system status","Subsystem status (honest: shows what is missing)"},
 {"system update",c_sysupdate,"system update","[not implemented]"},
 {"system reboot",c_sysreboot,"system reboot","Restart the machine"},
 {"system shutdown",c_sysshutdown,"system shutdown","Power off (QEMU/VirtualBox ports)"},
 {"system log",c_syslog,"system log","Show kernel log"},
 {"process list",c_proclist,"process list","List processes"},
 {"process spawn",c_procspawn,"process spawn","Start a demo kernel thread"},
 {"process kill",c_prockill,"process kill <pid>","Kill a kernel thread"},
 {"process info",c_procinfo,"process info <pid>","Process details"},
 {"memory info",c_meminfo,"memory info","Physical memory and heap"},
 {"run",c_run,"run <elf>","Run a ring 3 program (ELF64)"},
 {"sync",c_sync,"sync","Write /home to ORBFS"},
 {"install",c_install,"install <disk> --yes","Install ORBIX to a SATA disk (UEFI)"},
 {"orbfs",c_orbfs,"orbfs format|mount|list|save|load|remove","Persistent ORBFS on a SATA disk"},
 {"disk list",c_disklist,"disk list","List disks (SATA AHCI + NVMe)"},
 {"disk read",c_diskread,"disk read <disk> <lba>","Hexdump one sector (read-only)"},
 {"disk usage",c_diskusage,"disk usage","ramfs usage"},
 {"file list",flist,"file list [path]","List a directory"},
 {"file create",fcreate,"file create <path>","Create an empty file"},
 {"file mkdir",fmkdir,"file mkdir <path>","Create a directory"},
 {"file copy",fcopy,"file copy <src> <dst>","Copy a file"},
 {"file move",fmove,"file move <src> <dst>","Move a file"},
 {"file remove",fremove,"file remove <path>","Remove file/empty directory"},
 {"file read",fread,"file read <path>","Print a file"},
 {"file write",fwrite_,"file write <path> <text>","Write text (overwrite). Also: command >> file"},
 {"file cd",fcd,"file cd <path>","Change directory"},
 {"file pwd",fpwd,"file pwd","Print directory"},
 {"hardware pci",c_hwpci,"hardware pci","List PCI devices (real scan)"},
 {"hardware cpu",c_hwcpu,"hardware cpu","CPU model and features"},
 {"network status",c_netstatus,"network status","Interface, IP, counters"},
 {"network ping",c_netping,"network ping <ip>","ICMP echo (IPv4 address)"},
 {"network dhcp",c_netdhcp,"network dhcp","Get an address via DHCP"},
 {"network resolve",c_netresolve,"network resolve <name>","DNS A lookup"},
 {"network configure",c_netcfg,"network configure <ip> <gw>","Set static IPv4"},
 {"package search",c_pkgsearch,"package search <text>","Search installed packages"},
 {"archive",c_archive,"archive create|list|extract","tar archives (no compression)"},
 {"image",c_image,"image view <bmp>|demo","Image Viewer (BMP)"},
 {"orb install",c_orbinstall,"orb install <name>","Install a package from the repository"},
 {"orb remove",c_orbremove,"orb remove <name>","Remove a package"},
 {"orb search",c_orbsearch,"orb search [text]","List / search repository packages"},
 {"orb list",c_orblist,"orb list","Installed packages"},
 {"orb info",c_orbinfo,"orb info <name>","Package details"},
 {"orb update",c_orbupdate,"orb update","Refresh the remote package index"},
 {"orb repo",c_orbrepo,"orb repo [http://url]","Show / set the remote repository"},
 {"download",c_download,"download <http-url> [file]","Download a file over HTTP"},
 {"http get",c_httpget,"http get <http-url>","Print an HTTP response"},
 {"package install",c_pkginstall,"package install <file.tar>","Install a local package"},
 {"package remove",c_pkgremove,"package remove <name>","Remove a package"},
 {"package update",n_pkg,"package update","[not implemented]"},
 {"package upgrade",n_pkg,"package upgrade","[not implemented]"},
 {"package list",c_pkglist,"package list","Installed packages"},
 {"service list",c_svclist,"service list","Running kernel services"},
 {"service start",n_svc,"service start <name>","[not implemented]"},
 {"service stop",n_svc,"service stop <name>","[not implemented]"},
 {"service status",c_svcstatus,"service status <name>","Service state"},
 {0,0,0,0}
};
#define NCMD ((int)(sizeof cmds/sizeof cmds[0])-1)

static int c_help(int ac,char **av){
    if(ac>1){ char k[64]=""; for(int i=1;i<ac;i++){ if(i>1) strcat_(k,sizeof k," "); strcat_(k,sizeof k,av[i]); }
        for(int i=0;i<NCMD;i++) if(!strcmp(cmds[i].name,k)){ outc(C_ACC,"%s\n",cmds[i].usage); out("  %s\n",cmds[i].desc); return 0; }
        outc(C_ERR,"no help for '%s'\n",k); return 1; }
    outc(C_ACC,"ORBIX Shell - commands (type 'help <command>' for details)\n");
    const char *last=""; char lastn[16]="";
    for(int i=0;i<NCMD;i++){ const char *sp=cmds[i].name; int l=0; while(sp[l]&&sp[l]!=' ') l++;
        if(strncmp(lastn,sp,l)||lastn[l]){ out("\n"); ksnprintf(lastn,sizeof lastn,"%.*s",l,sp); if(strchr_(sp,' ')) outc(C_DIM,"%s:",lastn); else outc(C_DIM,"general:"); }
        out(" "); if(strchr_(sp,' ')) out("%s",strchr_(sp,' ')+1); else out("%s",sp); (void)last; }
    out("\n"); return 0; }

/* ===================== ayristirma / calistirma ===================== */
static int tokenize(char *s,char **av,int max){
    int ac=0;
    while(*s && ac<max){
        while(*s==' ') s++; if(!*s) break;
        if(*s=='"'){ s++; av[ac++]=s; while(*s && *s!='"') s++; if(*s) *s++=0; }
        else { av[ac++]=s; while(*s && *s!=' ') s++; if(*s) *s++=0; }
    }
    return ac;
}
static int run_stage(char *s){
    char *av[16]; int ac=tokenize(s,av,16); if(!ac) return 0;
    if(users_current()){ const char *adm[]={"install","orbfs","orbpkg","fat","shutdown","reboot"};
        for(int i=0;i<6;i++) if(!strcmp(av[0],adm[i])&&(i<3||(i==3&&ac>1&&(!strcmp(av[1],"put")||!strcmp(av[1],"mkdir")||!strcmp(av[1],"rm"))))){ outc(C_ERR,"%s: permission denied (root only: su root)\n",av[0]); return 1; } }
    if(ac>=2){ char k[64]; ksnprintf(k,sizeof k,"%s %s",av[0],av[1]);
        for(int i=0;i<NCMD;i++) if(!strcmp(cmds[i].name,k)) return cmds[i].fn(ac,av); }
    for(int i=0;i<NCMD;i++) if(!strcmp(cmds[i].name,av[0]) && !strchr_(cmds[i].name,' ')) return cmds[i].fn(ac,av);
    bool noun=false; for(int i=0;i<NCMD;i++){ int l=strlen(av[0]); if(!strncmp(cmds[i].name,av[0],l) && cmds[i].name[l]==' ') noun=true; }
    if(noun){ outc(C_ERR,"%s: missing or unknown action. Try:",av[0]);
        for(int i=0;i<NCMD;i++){ int l=strlen(av[0]); if(!strncmp(cmds[i].name,av[0],l) && cmds[i].name[l]==' ') out(" %s",cmds[i].name+l+1); } out("\n"); return 2; }
    outc(C_ERR,"unknown command: %s",av[0]); out("  (type 'help')\n"); return 127;
}
static char bufA[16384], bufB[16384];
static void filter(const char *st,const char *in,char *o,size_t omax){
    char tmp[128]; ksnprintf(tmp,sizeof tmp,"%s",st); char *av[4]; int ac=tokenize(tmp,av,4); size_t n=0; o[0]=0;
    if(ac && !strcmp(av[0],"find") && ac>1){
        int tl=strlen(av[1]); const char *p=in;
        while(*p){ const char *e=p; while(*e && *e!='\n') e++; int l=e-p; bool hit=false;
            for(int i=0;i+tl<=l && !hit;i++) if(!memcmp(p+i,av[1],tl)) hit=true;
            if(hit && n+l+2<omax){ memcpy(o+n,p,l); n+=l; o[n++]='\n'; o[n]=0; } p = *e ? e+1 : e; }
    } else if(ac && !strcmp(av[0],"count")){ int c=0; for(const char *p=in;*p;p++) if(*p=='\n') c++; ksnprintf(o,omax,"%d\n",c); }
    else ksnprintf(o,omax,"filter error: only 'find <text>' and 'count' can follow a pipe\n");
}
static void execute(char *s){
    char *stages[6]; int ns=0; bool q=false; stages[ns++]=s;
    for(char *p=s;*p;p++){ if(*p=='"') q=!q; else if(*p=='|' && !q && ns<6){ *p=0; stages[ns++]=p+1; } }
    char *last=stages[ns-1]; char *redir=0; bool app=false; q=false;
    for(char *p=last;*p;p++){ if(*p=='"') q=!q; else if(*p=='>' && !q){ if(p[1]=='>'){ app=true; *p=0; redir=p+2; } else { *p=0; redir=p+1; } break; } }
    if(ns==1 && !redir){ run_stage(stages[0]); return; }
    cap=bufA; cap_max=sizeof bufA; cap_n=0; bufA[0]=0; run_stage(stages[0]); cap=0;
    char *in=bufA,*ot=bufB;
    for(int i=1;i<ns;i++){ filter(stages[i],in,ot,sizeof bufA); char *t=in; in=ot; ot=t; }
    if(redir){ while(*redir==' ') redir++; char *e=redir+strlen(redir); while(e>redir && e[-1]==' ') *--e=0;
        if(!*redir){ outc(C_ERR,"redirect: missing file name\n"); return; }
        int n=fs_lookup(redir,cwd); if(n<0) n=fs_create(redir,cwd,false);
        if(n<0 || fs_write(n,in,strlen(in),app)){ outc(C_ERR,"redirect: cannot write '%s'\n",redir); } }
    else term_puts(T,in);
}

/* ===================== satir duzenleme ===================== */
static int sc_seen, last_len;
static void prompt(void){
    char p[160]; fs_path(cwd,p,sizeof p); bool rec=g_boot.mode==MODE_RECOVERY;
    term_color(T,rec?C_WARN:C_OK); if(users_current()){ term_puts(T,users_name(users_current())); term_puts(T,"@orbix"); } else term_puts(T,rec?"recovery@orbix":"live@orbix"); term_color(T,C_DIM); term_puts(T,":");
    term_color(T,C_ACC); term_puts(T,p); term_color(T,C_DIM); term_puts(T,rec?"# ":"$ "); term_color(T,0);
    int c; term_get_cursor(T,&sx,&sy,&c); sc_seen=c; last_len=0;
}
static bool name_valid(const char *pfx,int l){ for(int i=0;i<NCMD;i++) if(!strncmp(cmds[i].name,pfx,l)) return true; return false; }
static void adjust_sy(void){ int x,y,c; term_get_cursor(T,&x,&y,&c); sy -= (c-sc_seen); sc_seen=c; }
static void redraw(void){
    adjust_sy(); term_set_cursor(T,sx,sy);
    int i=0; char tk0[64]="",both[96]="";
    { int a=0; while(a<len && line[a]!=' ' && a<63){ tk0[a]=line[a]; a++; } tk0[a]=0;
      int b=a; while(b<len && line[b]==' ') b++; int c=b; char t1[32]=""; while(c<len && line[c]!=' ' && c-b<31){ t1[c-b]=line[c]; c++; } t1[c-b]=0;
      ksnprintf(both,sizeof both,"%s %s",tk0,t1); }
    bool v0 = name_valid(tk0,strlen(tk0)); int t0e=strlen(tk0);
    bool has1 = line[t0e]==' ' && len>t0e+1; bool v1 = has1 && name_valid(both,strlen(both));
    bool noun=false; for(int k=0;k<NCMD;k++){ int l=strlen(tk0); if(l && !strncmp(cmds[k].name,tk0,l) && cmds[k].name[l]==' ') noun=true; }
    int t1s=t0e; while(t1s<len && line[t1s]==' ') t1s++; int t1e=t1s; while(t1e<len && line[t1e]!=' ') t1e++;
    for(;i<len;i++){
        uint32_t col=0;
        if(i<t0e) col = v0 ? C_OK : C_ERR; else if(noun && i>=t1s && i<t1e) col = v1 ? C_OK : C_WARN; else if(line[i]=='|'||line[i]=='>') col=C_ACC;
        term_color(T,col); term_putc(T,line[i]);
    }
    term_color(T,0); for(int k=len;k<last_len;k++) term_putc(T,' ');
    last_len=len; adjust_sy();
    int cols=term_cols(T); int idx=sx+pos; term_set_cursor(T,idx%cols,sy+idx/cols);
}
static void set_line(const char *s){ ksnprintf(line,sizeof line,"%s",s); len=strlen(line); pos=len; }

static void complete(void){
    if(pos!=len) return;
    /* dosya adi tamamlama: 'file ...' komutlarinda son kelime */
    if(!strncmp(line,"file ",5) && strchr_(line+5,' ')){
        int ts=len; while(ts>0 && line[ts-1]!=' ') ts--; char dir[96]=""; const char *part=line+ts; const char *sl=0;
        for(const char *p=part;*p;p++) if(*p=='/') sl=p;
        const char *base=part; if(sl){ base=sl+1; int dl=sl-part; if(dl>=95) return; memcpy(dir,part,dl); dir[dl]=0; if(!dl) strcpy(dir,"/"); }
        int d = sl ? fs_lookup(dir,cwd) : cwd; if(d<0) return;
        int ch[64]; int c=fs_children(d,ch,64), bl=strlen(base), hit=-1, nh=0;
        for(int i=0;i<c;i++) if(!strncmp(fs_node(ch[i])->name,base,bl)){ hit=ch[i]; nh++; }
        if(nh==1){ int l=len; line[l-bl]=0; strcat_(line,sizeof line,fs_node(hit)->name); if(fs_node(hit)->dir) strcat_(line,sizeof line,"/"); len=strlen(line); pos=len; }
        else if(nh>1){ term_putc(T,'\n'); for(int i=0;i<c;i++) if(!strncmp(fs_node(ch[i])->name,base,bl)){ term_puts(T,fs_node(ch[i])->name); term_putc(T,' '); }
            term_putc(T,'\n'); prompt(); redraw(); }
        return; }
    int n=0,first=-1; for(int i=0;i<NCMD;i++) if(!strncmp(cmds[i].name,line,len)){ if(first<0) first=i; n++; }
    if(!n) return;
    if(n==1){ ksnprintf(line,sizeof line,"%s ",cmds[first].name); len=strlen(line); pos=len; return; }
    int cp=strlen(cmds[first].name); for(int i=first;i<NCMD;i++) if(!strncmp(cmds[i].name,line,len)){ int k=0; while(k<cp && cmds[i].name[k]==cmds[first].name[k]) k++; cp=k; }
    if(cp>len){ memcpy(line,cmds[first].name,cp); line[cp]=0; len=pos=cp; return; }
    term_putc(T,'\n'); for(int i=0;i<NCMD;i++) if(!strncmp(cmds[i].name,line,len)){ term_puts(T,cmds[i].name); term_puts(T,"   "); }
    term_putc(T,'\n'); prompt(); redraw();
}

void shell_init(term_t *t){
    T=t; cwd=0; pw_act=0; exit_req=false; user_tty_kill(); tty_on=false; len=pos=0; line[0]=0;
    term_color(T,C_ACC); term_puts(T,"ORBIX Terminal"); term_color(T,C_DIM);
    term_printf(T,"  v%s \"%s\"  -  %s\n",ORBIX_VERSION,ORBIX_CODENAME,mode_name()); term_color(T,0);
    term_puts(T,"Type 'help' for commands.\n\n");
    prompt();
}
bool shell_exit_requested(void){ bool r=exit_req; exit_req=false; return r; }

void shell_key(term_t *t,key_event_t *e){
    T=t; int k=e->key;
    if(tty_on&&user_tty_active()){
        int m=user_tty_mode();
        if(m&1){ /* ham mod: tuslar oldugu gibi programa */
            char q[8]; const char *out_=q; q[1]=0;
            if(e->ctrl&&k>='a'&&k<='z'){ if(k=='c'&&!(m&4)){ term_puts(T,"^C\n"); user_tty_kill(); return; } q[0]=(char)(k&31); }
            else if(k=='\n') q[0]=(m&8)?'\n':'\r'; else if(k=='\b') q[0]=127;
            else if(k==KEY_UP) out_="\033[A"; else if(k==KEY_DOWN) out_="\033[B"; else if(k==KEY_RIGHT) out_="\033[C"; else if(k==KEY_LEFT) out_="\033[D";
            else if(k==KEY_HOME) out_="\033[H"; else if(k==KEY_END) out_="\033[F"; else if(k==KEY_DEL) out_="\033[3~"; else if(k==KEY_PGUP) out_="\033[5~"; else if(k==KEY_PGDN) out_="\033[6~";
            else if(k>0&&k<127) q[0]=(char)k; else return;
            user_tty_input(out_,strlen(out_)); return; }
        if(e->ctrl){ if(k=='c'){ term_puts(T,"^C\n"); user_tty_kill(); } else if(k=='d') user_tty_eof(); return; }
        if(k=='\n'){ term_putc(T,'\n'); line[len]='\n'; user_tty_input(line,len+1); len=pos=0; line[0]=0; }
        else if(k=='\b'){ if(len){ len--; pos=len; if(!(m&2)) term_puts(T,"\b \b"); } }
        else if(k>=32&&k<127&&len<250){ line[len++]=(char)k; pos=len; if(!(m&2)) term_putc(T,(char)k); }
        return; }
    if(pw_act){ if(e->ctrl&&k=='c'){ pw_act=0; term_puts(T,"^C\n"); prompt(); } else if(k=='\n') pw_done(); else if(k=='\b'){ if(pw_len) pw_len--; } else if(!e->ctrl&&k>=32&&k<127&&pw_len<63) pw_buf[pw_len++]=(char)k; return; }
    if(e->ctrl){
        if(k=='l'){ term_clear(T); sx=0; sy=0; int x,y; term_get_cursor(T,&x,&y,&sc_seen); prompt(); redraw(); }
        else if(k=='c'){ term_puts(T,"^C\n"); len=pos=0; line[0]=0; prompt(); }
        else if(k=='u'){ len=pos=0; line[0]=0; redraw(); }
        else if(k=='y'){ clip_set(line,len); }
        else if(k=='v'){ for(int i=0;i<g_cliplen&&len<250;i++){ char ch=g_clip[i]; if(ch<32||ch>126) continue; memmove(line+pos+1,line+pos,len-pos+1); line[pos++]=ch; len++; } redraw(); }
        else if(k=='a'){ pos=0; redraw(); } else if(k=='e'){ pos=len; redraw(); }
        return; }
    if(k=='\n'){
        pos=len; redraw(); term_putc(T,'\n'); line[len]=0;
        if(len){ if(!hn || strcmp(hist[(hn-1)%16],line)) { ksnprintf(hist[hn%16],256,"%s",line); hn++; } }
        hi=-1; char buf[256]; ksnprintf(buf,sizeof buf,"%s",line); len=pos=0; line[0]=0;
        execute(buf); if(!pw_act&&!tty_on) prompt(); return; }
    if(k=='\b'){ if(pos>0){ memmove(line+pos-1,line+pos,len-pos+1); pos--; len--; redraw(); } return; }
    if(k==KEY_DEL){ if(pos<len){ memmove(line+pos,line+pos+1,len-pos); len--; redraw(); } return; }
    if(k==KEY_LEFT){ if(pos>0) pos--; redraw(); return; } if(k==KEY_RIGHT){ if(pos<len) pos++; redraw(); return; }
    if(k==KEY_HOME){ pos=0; redraw(); return; } if(k==KEY_END){ pos=len; redraw(); return; }
    if(k==KEY_UP){ if(hn && hi<(hn<16?hn:16)-1){ hi++; set_line(hist[(hn-1-hi)%16]); redraw(); } return; }
    if(k==KEY_DOWN){ if(hi>0){ hi--; set_line(hist[(hn-1-hi)%16]); } else { hi=-1; len=pos=0; line[0]=0; } redraw(); return; }
    if(k=='\t'){ complete(); redraw(); return; }
    if(((k>=32 && k<127)||(k>=128&&k<140)) && len<250){ memmove(line+pos+1,line+pos,len-pos+1); line[pos++]=(char)k; len++; line[len]=0; redraw(); }
}
