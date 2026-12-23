/* ORBIX ortak kernel basligi */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

#define ORBIX_VERSION "0.0.1"
#define ORBIX_CODENAME "Genesis"

/* ---- port G/C ---- */
static inline void outb(uint16_t p, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline uint8_t inb(uint16_t p){ uint8_t v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline void outw(uint16_t p, uint16_t v){ __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p)); }
static inline uint16_t inw(uint16_t p){ uint16_t v; __asm__ volatile("inw %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline void io_wait(void){ outb(0x80,0); }
static inline void cli(void){ __asm__ volatile("cli"); }
static inline void sti(void){ __asm__ volatile("sti"); }
static inline void hlt(void){ __asm__ volatile("hlt"); }
static inline uint64_t rdtsc(void){ uint32_t a,d; __asm__ volatile("rdtsc":"=a"(a),"=d"(d)); return ((uint64_t)d<<32)|a; }

/* ---- string / printf ---- */
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
void *memmove(void *d, const void *s, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strcasecmp(const char *a,const char *b);
char *strstr(const char *h, const char *n); char *strchr(const char *s,int c);
int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *d, const char *s);
char *strncpy(char *d, const char *s, size_t n);
int kvsnprintf(char *buf, size_t n, const char *fmt, va_list ap);
int ksnprintf(char *buf, size_t n, const char *fmt, ...);
void kprintf(const char *fmt, ...);          /* seri porta + kernel log */
size_t klog_read(char *out, size_t max);
uint64_t parse_u64(const char *s, bool *ok);

/* ---- boot ---- */
typedef struct {
    uint64_t hhdm;
    uint64_t mem_total, mem_usable;
    char cmdline[128];
    char bootloader[48];
    bool uefi_like;
    int mode;                 /* 0=live 1=recovery */
    uint32_t fb_w, fb_h, fb_pitch, fb_bpp;
    uint32_t *fb;
    uint64_t kernel_phys;
} boot_info_t;
extern boot_info_t g_boot;
enum { MODE_LIVE = 0, MODE_RECOVERY = 1 };

/* ---- mimari ---- */
typedef struct {
    uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rbp,rdi,rsi,rdx,rcx,rbx,rax;
    uint64_t vec, err, rip, cs, rflags, rsp, ss;
} frame_t;
void arch_init(void);
typedef void (*irq_fn)(void);
void irq_register(int irq, irq_fn fn);
void panic(const char *fmt, ...) __attribute__((noreturn));
void cpu_vendor(char *out);
void cpu_brand(char *out);

/* ---- bellek ---- */
void pmm_init(void);
uint64_t pmm_total_pages(void);
uint64_t pmm_alloc_page(void);
bool vmm_map_mmio(uint64_t phys,uint64_t size);
uint64_t pmm_free_pages(void);
void heap_init(void);
void *kmalloc(size_t n);
void *kzalloc(size_t n);
void kfree(void *p);
void *krealloc(void *p, size_t n);
uint64_t heap_used(void);
uint64_t heap_size(void);

/* ---- suruculer ---- */
void serial_init(void);
void serial_putc(char c);
void timer_init(uint32_t hz);
uint64_t timer_ticks(void);
uint32_t timer_hz(void);
void kbd_init(void);
void mouse_init(void);
void rtc_get(int *y,int *mo,int *d,int *h,int *mi,int *s);
void system_reboot(void) __attribute__((noreturn));
void system_shutdown(void) __attribute__((noreturn));

/* girdi olaylari */
enum { KEY_NONE=0, KEY_UP=0x100, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END,
       KEY_DEL, KEY_PGUP, KEY_PGDN, KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_SUPER };
typedef struct { int key; bool ctrl, alt, shift; } key_event_t;
extern bool g_trkb; extern char g_clip[2048]; extern int g_cliplen; void clip_set(const char *s,int n);
bool kbd_poll(key_event_t *e); void kbd_inject(int key,bool ctrl,bool alt,bool shift); void mouse_inject(int dx,int dy,int btn,int wheel); extern bool g_safe; void usb_init(void); void usb_poll(void);
typedef struct { int x, y; bool l, r, m; int wheel; bool moved, changed; } mouse_state_t;
bool mouse_poll(mouse_state_t *m);

/* ---- grafik ---- */
#define RGB(r,g,b) (((uint32_t)(r)<<16)|((uint32_t)(g)<<8)|(uint32_t)(b))
void gfx_init(void);
uint32_t gfx_w(void); uint32_t gfx_h(void);
uint32_t *gfx_target(void);
void gfx_flip(void);
void gfx_fill(int x,int y,int w,int h,uint32_t c);
void gfx_fill_alpha(int x,int y,int w,int h,uint32_t c,int a);
void gfx_rect(int x,int y,int w,int h,uint32_t c);
void gfx_rrect(int x,int y,int w,int h,int r,uint32_t c);
void gfx_rrect_alpha(int x,int y,int w,int h,int r,uint32_t c,int a);
void gfx_circle(int cx,int cy,int r,uint32_t c);
void gfx_ring(int cx,int cy,int r,int thick,uint32_t c1,uint32_t c2);
void gfx_char(int x,int y,char ch,uint32_t fg,int scale);
void gfx_text(int x,int y,const char *s,uint32_t fg,int scale);
void gfx_cursor_move(int x,int y); void gfx_icon(int idx,int cx,int cy,int size,uint32_t col); void gfx_sphere(int cx,int cy,int r,uint32_t base); void gfx_flip_rect(int x,int y,int w,int h); bool inst_poll(void);
void gfx_text_c(int cx,int y,const char *s,uint32_t fg,int scale);
void gfx_logo(int cx,int cy,int size);
uint32_t gfx_mix(uint32_t a,uint32_t b,int t256);
void gfx_cursor(int x,int y);
void gfx_wallpaper_build(void);
void gfx_wallpaper_blit(void); void gfx_scene_save(void); void gfx_scene_restore(int x,int y,int w,int h);
extern const uint8_t orbix_font_a[256][16][8];
extern const uint8_t orbix_font_big[256][32][16];
void gfx_wallpaper_style(int style);
extern int g_wall;

/* ---- ramfs ---- */
#define FS_NAME 32
#define FS_MAXFILE (8u<<20)
typedef struct fsnode {
    char name[FS_NAME]; bool dir, used; int parent;
    uint8_t *data; size_t size, cap; uint64_t mtime;
} fsnode_t;
void fs_init(void);
int  fs_lookup(const char *path, int cwd);
int  fs_create(const char *path, int cwd, bool dir);
int  fs_remove(int node);
int  fs_write(int node, const void *d, size_t n, bool append);
int  fs_root(void);
static inline uint64_t irq_save(void){ uint64_t f; __asm__ volatile("pushfq; pop %0; cli":"=r"(f)::"memory"); return f; }
static inline void irq_restore(uint64_t f){ if(f&0x200) __asm__ volatile("sti"::: "memory"); }
void arch_set_rsp0(uint64_t v); void arch_wrmsr(uint32_t m,uint64_t v); void arch_user_features(void); void sched_set_fsbase(uint64_t v); void sched_set_space(uint64_t cr3,uint64_t rsp0,void *proc); void *sched_proc(void); int sched_self(void);
uint64_t vmm_new_space(void); bool vmm_map_user(uint64_t space,uint64_t va,uint64_t phys,bool w); void vmm_free_space(uint64_t space);
void user_proc_free(void *p); int user_count(void); void user_tty_size(int c,int r); int user_tty_mode(void); void *sched_destroy(int id); void sched_yield(void); void sched_block(uint64_t key,uint64_t addr,uint64_t ticks); int sched_wake(uint64_t key,uint64_t addr,int n);
int net_udp_send(uint32_t ip,uint16_t sport,uint16_t dport,const void *d,int n); int net_udp_recv(uint16_t port,void *buf,int max,uint32_t *ip,uint16_t *sp); void net_udp_drop(uint16_t port); int tcp_ready(void); bool net_claim(void); void net_release(void); int user_run_tty(const uint8_t *elf,size_t n,const char *name,const char *args); bool user_tty_active(void); void user_tty_input(const char *s,size_t n); void user_tty_eof(void); void user_tty_kill(void); int fs_rename(int n,const char *to,int cwd); void shell_poll(void); int users_current(void); const char *users_name(int uid); int users_list(int i,const char **name,int *uid,bool *pw); bool users_exists(const char *n); bool users_has_pw(const char *n); bool users_check(const char *n,const char *pw); int users_add(const char *n); int users_del(const char *n); int users_set_pw(const char *n,const char *pw); void users_switch(const char *n); bool users_can_write(int node); int user_proc_uid(void); void user_set_cwd(int c); void user_set_name(const char *nm); int fs_children(int dir,int *out,int max); void http_unlock(int tid);
void pmm_free_page(uint64_t phys);
void user_set_args(const char *a);
int app_open(const char *title,int w,int h); void app_rect(int x,int y,int w,int h,uint32_t c); void app_text(int x,int y,uint32_t c,const char *s); long app_event(void); void app_reset(void); int user_run_bg(const uint8_t *elf,size_t n,const char *name);
void spk_beep(uint32_t hz,uint32_t ms);
fsnode_t *fs_node(int i);
int  fs_count(void);
void fs_path(int node, char *out, size_t n);
int  fs_children(int dir, int *out, int max);

/* ---- terminal / shell ---- */
typedef struct term term_t;
term_t *term_create(int cols, int rows);
void term_putc(term_t *t, char c);
void term_puts(term_t *t, const char *s);
void term_printf(term_t *t, const char *fmt, ...);
void term_color(term_t *t, uint32_t fg);
void term_clear(term_t *t);
void term_draw(term_t *t, int x, int y, bool focused);
void term_scroll_view(term_t *t, int d); void term_view_reset(term_t *t); int term_rows(term_t *t); void term_wheel(int d);
void term_resize_dims(term_t *t, int *cols, int *rows);
void term_reset_modes(term_t *t); const char *term_reply(term_t *t);
void shell_init(term_t *t);
void shell_key(term_t *t, key_event_t *e);
bool shell_exit_requested(void);
extern int g_theme; /* 0 koyu 1 acik */

/* ---- donanim ---- */
typedef struct { uint8_t bus,dev,fn; uint16_t vendor,device; uint8_t cls,sub,prog; } pci_dev_t;
void pci_init(void); int pci_count(void); const pci_dev_t *pci_get(int i);
const char *pci_class_name(uint8_t c,uint8_t s); const char *pci_vendor_name(uint16_t v);
const char *pci_device_name(uint16_t v,uint16_t d); const char *pci_driver(const pci_dev_t *d);
void cpu_features(char *out,size_t n);

uint32_t pci_read32(int b,int d,int f,int off); void pci_write32(int b,int d,int f,int off,uint32_t v);
const pci_dev_t *pci_find_id(uint16_t v,uint16_t d); const pci_dev_t *pci_find_class(uint8_t c,uint8_t s);

/* ---- ag (e1000 + ARP/IPv4/ICMP, statik IP) ---- */
void net_init(void); bool net_present(void); bool net_link(void); void net_poll(void);
void net_mac(uint8_t *m); uint32_t net_getip(void); uint32_t net_getgw(void); void net_setip(uint32_t ip,uint32_t gw);
uint64_t net_rxcount(void); uint64_t net_txcount(void);
int net_ping(uint32_t ip,int *ticks);               /* 0 tamam, -1 ARP yok, -2 zaman asimi, -3 surucu yok */
int net_dhcp(void); int net_resolve(const char *name,uint32_t *ip); uint32_t net_getdns(void);
int tcp_connect(uint32_t ip,uint16_t port); int tcp_send(const void *d,int n); int tcp_recv(void *buf,int max,int ticks); void tcp_close(void);
int tls_connect(uint32_t ip,const char *host,uint16_t port,char *err,int ecap); int tls_send(const void *d,int n); int tls_recv(void *b,int n); void tls_close(void); int tls_addca(const uint8_t *pem,size_t len); int tls_nanchors(void);
bool url_join(const char *base,const char *href,char *out,int cap); int http_get_follow(const char *url,uint8_t *out,int cap,int *status,char *err,int ecap,char *final,int fcap);
void browser_open(const char *url); bool browser_poll(void); void browser_wheel(int d); struct win; void browser_draw(struct win *w); void browser_key(struct win *w,key_event_t *e); void browser_click(struct win *w,int rx,int ry);
int http_get(const char *url,uint8_t *out,int cap,int *status,char *err,int ecap);
bool net_parse_ip(const char *s,uint32_t *ip);

/* ---- scheduler (kernel threads, preemptive round-robin) ---- */
typedef struct { int pid; char name[16]; int state; uint64_t ticks; uint64_t counter; } thread_info_t;
extern volatile uint64_t g_idle_ticks; void procfs_update(void); void sched_init(void); void sched_tick(void); void sched_exit(void);
int sched_spawn(const char *name,void (*fn)(void*),void *arg);   /* pid veya -1 */
int sched_kill(int pid); int sched_count(void); bool sched_info(int idx,thread_info_t *out);
extern volatile uint64_t g_sched_switches;

/* ---- disk (AHCI/SATA, salt-okunur) ---- */
typedef struct { char model[41]; uint64_t sectors; int port; } disk_t;
int ntfs_mount(int disk); int ntfs_mounted(void); int ntfs_ls(const char *path,void (*emit)(const char *name,bool dir,uint32_t size)); int ntfs_read(const char *path,uint8_t **buf,uint32_t *size);
int ext4_mount(int disk); int ext4_mounted(void); int ext4_ls(const char *path,void (*emit)(const char *name,bool dir,uint32_t size)); int ext4_read(const char *path,uint8_t **buf,uint32_t *size);
int fat_mount(int disk); int fat_ls(const char *path,void (*emit)(const char *name,bool dir,uint32_t size)); int fat_read(const char *path,uint8_t **buf,uint32_t *size); int fat_mounted_disk(void); int fat_write(const char *path,const void *data,uint32_t n); int fat_mkdir(const char *path); int fat_rm(const char *path);
void disk_add_usb(const char *m,uint64_t sec); int usb_disk_rw(uint64_t lba,uint32_t cnt,void *buf,bool wr);
void acpi_init(uint64_t rsdp); bool acpi_poweroff(void); void acpi_reset(void);
int hda_init(void); bool hda_ready(void); const char *hda_status(void); int hda_play(const int16_t *pcm,uint32_t frames,uint32_t rate);
void ahci_init(void); void nvme_init(void); void disk_add_nvme(const char *m,uint64_t sec); int nvme_rw(uint64_t lba,uint32_t cnt,void *buf,bool wr); int disk_count(void); const disk_t *disk_get(int i);
int odisk_read(int disk,uint64_t lba,uint32_t count,void *buf);
int odisk_write(int disk,uint64_t lba,uint32_t count,const void *buf);
int install_to_disk(int disk);   /* UEFI: MBR + FAT32 ESP + Limine + kernel */
/* ---- archive (tar) / OPM / image ---- */
int tar_walk(const uint8_t *d,size_t n,int (*cb)(const char*,size_t,bool,const uint8_t*,void*),void *u);
int tar_extract(const uint8_t *d,size_t n,const char *dest,int cwd);
uint8_t *tar_create(int nfiles,const int *nodes,const char **names,size_t *outn);
int opm_install(const uint8_t *d,size_t n,char *name_out); int opm_remove(const char *name); int opm_list(int idx,char *name,char *ver,char *desc);
bool image_load(const char *path,int cwd,char *err,int ecap); void image_draw(int x,int y,int mw,int mh); bool image_loaded(void);
int image_make_demo(const char *path,int cwd);
int user_run(const uint8_t *elf,size_t n,int *code); bool user_active(void); void user_kill(int vec,uint64_t rip,uint64_t cr2); void user_set_output(void (*f)(const char*,size_t));
void shell_install_bin(void); int orbfs_restore_home(void); int orbfs_sync_home(int *saved);
/* ---- ORBFS (duz, tek dizinli, diske kalici; alt dizin ve bosluk geri kazanimi yok) ---- */
#define ORBFS_MAXF 64
typedef struct { char name[32]; uint32_t start, size; uint8_t pad[24]; } orbfs_ent_t;
int orbfs_format(int disk); int orbfs_mount(int disk); bool orbfs_mounted(void);
int orbfs_save(const char *name,const void *d,size_t n); int orbfs_load(const char *name,void *buf,size_t cap,size_t *n);
int orbfs_remove(const char *name); const orbfs_ent_t *orbfs_entry(int i); uint64_t orbfs_free_sectors(void);

/* ---- pencere sistemi / uygulamalar ---- */
typedef struct win { int x,y,w,h; const char *title; bool open;
    void (*draw)(struct win*); void (*key)(struct win*,key_event_t*); void (*click)(struct win*,int,int);
    bool min, max; int sx,sy,sw,sh; } win_t;
enum { W_TERM, W_FILES, W_EDIT, W_CALC, W_SETS, W_MON, W_HW, W_INST, W_DISK, W_NET, W_TASK, W_HELP, W_IMG, W_WEB, W_APP, NWIN };
typedef struct { uint32_t bg, panel, title, text, dim, line, accent; } pal_t;
extern win_t g_win[NWIN];
extern int g_mx, g_my;
pal_t ui_pal(void);
bool ui_hover(int x,int y,int w,int h);
void ui_button(int x,int y,int w,int h,const char *label,bool primary);
extern int g_focus; extern uint32_t g_fps;
void wm_open(int id);
void apps_init(void);
void apps_place(int W,int H);
void editor_open(int node);

/* ---- masaustu ---- */
void desktop_run(void) __attribute__((noreturn));
void desktop_recovery(void) __attribute__((noreturn));
