#include "limine.h"
#include "orbix.h"

__attribute__((used, section(".limine_requests"))) static volatile LIMINE_BASE_REVISION(3)
__attribute__((used, section(".limine_requests_start"))) static volatile LIMINE_REQUESTS_START_MARKER
__attribute__((used, section(".limine_requests"))) static volatile struct limine_framebuffer_request fb_req = { .id = LIMINE_FRAMEBUFFER_REQUEST, .revision = 0 };
__attribute__((used, section(".limine_requests"))) static volatile struct limine_memmap_request mm_req = { .id = LIMINE_MEMMAP_REQUEST, .revision = 0 };
__attribute__((used, section(".limine_requests"))) static volatile struct limine_hhdm_request hhdm_req = { .id = LIMINE_HHDM_REQUEST, .revision = 0 };
__attribute__((used, section(".limine_requests"))) static volatile struct limine_executable_file_request file_req = { .id = LIMINE_EXECUTABLE_FILE_REQUEST, .revision = 0 };
__attribute__((used, section(".limine_requests"))) static volatile struct limine_bootloader_info_request bl_req = { .id = LIMINE_BOOTLOADER_INFO_REQUEST, .revision = 0 };
__attribute__((used, section(".limine_requests"))) static volatile struct limine_module_request mod_req = { .id = LIMINE_MODULE_REQUEST, .revision = 0 };
__attribute__((used, section(".limine_requests"))) static volatile struct limine_rsdp_request rsdp_req = { .id = LIMINE_RSDP_REQUEST, .revision = 0 };
__attribute__((used, section(".limine_requests_end"))) static volatile LIMINE_REQUESTS_END_MARKER

boot_info_t g_boot;
const void *boot_kernel_image(size_t *n){ if(!file_req.response||!file_req.response->executable_file) return 0; *n=file_req.response->executable_file->size; return file_req.response->executable_file->address; }
const void *boot_efi_image(size_t *n){ if(!mod_req.response||!mod_req.response->module_count) return 0; struct limine_file *f=mod_req.response->modules[0]; *n=f->size; return f->address; }
struct limine_memmap_response *g_memmap;

/* ---- acilis ekrani: gercek baslatma adimlarini gosterir ---- */
static int step_n; static const int STEPS = 10;
bool g_safe;
static void splash(const char *msg){
    kprintf("[boot] %s\n", msg);
    int W=gfx_w(),H=gfx_h(); uint32_t *save=gfx_target(); (void)save;
    gfx_fill(0,0,W,H,RGB(10,13,24));
    gfx_logo(W/2,H/2-80,210);
    gfx_text_c(W/2,H/2+30,"O R B I X",RGB(230,234,245),2);
    gfx_text_c(W/2,H/2+76,msg,RGB(134,142,172),1);
    int bw=260,bx=W/2-bw/2,by=H/2+104; gfx_rrect(bx,by,bw,4,2,RGB(34,40,66));
    int fw=bw*(++step_n)/STEPS; if(fw>bw) fw=bw; gfx_rrect(bx,by,fw,4,2,RGB(125,249,255));
    gfx_flip();
}

void kmain(void);
void _start(void){ kmain(); for(;;) hlt(); }

void kmain(void){
    serial_init();
    kprintf("\nORBIX %s \"%s\" - kernel basliyor\n", ORBIX_VERSION, ORBIX_CODENAME);
    if(!LIMINE_BASE_REVISION_SUPPORTED) { kprintf("Limine base revision desteklenmiyor\n"); for(;;) hlt(); }
    if(!fb_req.response || !fb_req.response->framebuffer_count) { kprintf("Framebuffer yok!\n"); for(;;) hlt(); }
    if(!mm_req.response || !hhdm_req.response) { kprintf("Bellek haritasi yok!\n"); for(;;) hlt(); }
    struct limine_framebuffer *fb = fb_req.response->framebuffers[0];
    g_boot.fb=fb->address; g_boot.fb_w=fb->width; g_boot.fb_h=fb->height; g_boot.fb_pitch=fb->pitch; g_boot.fb_bpp=fb->bpp;
    g_boot.hhdm=hhdm_req.response->offset; g_memmap=mm_req.response;
    strcpy(g_boot.bootloader,"unknown");
    if(bl_req.response) ksnprintf(g_boot.bootloader,sizeof g_boot.bootloader,"%s %s",bl_req.response->name,bl_req.response->version);
    if(file_req.response && file_req.response->executable_file && file_req.response->executable_file->cmdline)
        strncpy(g_boot.cmdline,file_req.response->executable_file->cmdline,sizeof g_boot.cmdline);
    g_boot.mode = MODE_LIVE;
    for(const char *p=g_boot.cmdline;*p;p++) if(!strncmp(p,"mode=recovery",13)) g_boot.mode=MODE_RECOVERY;
    for(const char *p=g_boot.cmdline;*p;p++) if(!strncmp(p,"safe",4)) g_safe=true;
    kprintf("[boot] bootloader: %s | cmdline: '%s' | mode: %s\n", g_boot.bootloader, g_boot.cmdline, g_boot.mode?"recovery":"live");
    kprintf("[boot] framebuffer %ux%u bpp=%u pitch=%u\n", g_boot.fb_w,g_boot.fb_h,g_boot.fb_bpp,g_boot.fb_pitch);
    if(g_boot.fb_bpp!=32) panic("Desteklenmeyen framebuffer bpp=%u (32 gerekli)", g_boot.fb_bpp);

    arch_init();                       kprintf("[cpu] GDT/TSS/IDT + PIC hazir\n");
    pmm_init();                        kprintf("[mem] PMM: %lu MiB kullanilabilir, %lu cerceve serbest\n", g_boot.mem_usable>>20, pmm_free_pages());
    heap_init();                       kprintf("[mem] heap: %lu KiB\n", heap_size()>>10);
    gfx_init();
    splash("Memory manager ready");
    timer_init(100); sched_init();                   splash("System timer (PIT 100 Hz)");
    fs_init();                         splash("RAM filesystem");
    /* Ekranda gorunen metin = su an BASLATILAN adim. Gercek bilgisayarda takilirsa son yazan adim sorunlu olandir. */
    splash("Starting keyboard driver...");        kbd_init();
    splash("Starting pointer driver...");         mouse_init();
    splash("Scanning PCI bus...");                pci_init();
    if(!g_safe){
    splash("Starting storage driver (AHCI)...");  ahci_init();
    splash("Starting storage driver (NVMe)...");  nvme_init();
    splash("Starting USB driver (xHCI)...");      usb_init();
    }
    splash("Reading ACPI tables..."); acpi_init(rsdp_req.response?(uint64_t)rsdp_req.response->address:0);
    arch_user_features();
    splash("Preparing system files...");          shell_install_bin(); if(!g_safe) orbfs_restore_home();
    if(!g_safe){ splash("Starting network driver...");      net_init(); splash("Starting audio driver (HDA)..."); hda_init(); }
    sti();                             kprintf("[cpu] kesmeler etkin\n");
    splash("Interrupts enabled");
    char cpu[64]; cpu_brand(cpu); kprintf("[cpu] %s\n", cpu);
    splash(g_boot.mode==MODE_RECOVERY ? "Starting Recovery Mode" : "Starting ORBIX Desktop");
    { uint64_t t0=timer_ticks(); for(long spin=0; timer_ticks()-t0<60 && spin<300000000L; spin++) __asm__ volatile("pause"); }   /* zamanlayici calismasa bile takilma */
    kprintf("[orbix] ORBIX READY (%s)\n", g_boot.mode?"recovery":"live");
    if(g_boot.mode==MODE_RECOVERY) desktop_recovery(); else desktop_run();
}
