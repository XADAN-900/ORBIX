#include "orbis.h"
#include "limine.h"
extern struct limine_memmap_response *g_memmap;

static uint8_t *bitmap; static uint64_t nframes, free_frames, total_usable_frames;
static inline void bset(uint64_t i){ bitmap[i>>3] |= 1<<(i&7); }
static inline void bclr(uint64_t i){ bitmap[i>>3] &= ~(1<<(i&7)); }
static inline bool btst(uint64_t i){ return bitmap[i>>3] & (1<<(i&7)); }

void pmm_init(void){
    uint64_t top = 0;
    for(uint64_t i=0;i<g_memmap->entry_count;i++){
        struct limine_memmap_entry *e = g_memmap->entries[i];
        if(e->type==LIMINE_MEMMAP_USABLE || e->type==LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE){
            if(e->base+e->length > top) top = e->base+e->length; }
        if(e->type==LIMINE_MEMMAP_USABLE) g_boot.mem_usable += e->length;
        if(e->type==LIMINE_MEMMAP_USABLE || e->type==LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE ||
           e->type==LIMINE_MEMMAP_EXECUTABLE_AND_MODULES || e->type==LIMINE_MEMMAP_ACPI_RECLAIMABLE)
            g_boot.mem_total += e->length;
    }
    nframes = top >> 12;
    uint64_t bmsz = (nframes + 7) / 8, bmpages = (bmsz + 4095) >> 12;
    /* bitmap icin yeterince buyuk ilk kullanilabilir bolgeyi bul */
    uint64_t bm_phys = 0;
    for(uint64_t i=0;i<g_memmap->entry_count;i++){
        struct limine_memmap_entry *e = g_memmap->entries[i];
        if(e->type==LIMINE_MEMMAP_USABLE && e->base >= 0x100000 && e->length >= bmpages*4096){ bm_phys = e->base; break; }
    }
    if(!bm_phys) panic("PMM: bitmap icin bellek bulunamadi");
    bitmap = (uint8_t*)(g_boot.hhdm + bm_phys);
    memset(bitmap, 0xFF, bmsz);
    for(uint64_t i=0;i<g_memmap->entry_count;i++){
        struct limine_memmap_entry *e = g_memmap->entries[i];
        if(e->type!=LIMINE_MEMMAP_USABLE) continue;
        for(uint64_t a=e->base; a+4096<=e->base+e->length; a+=4096){ if(a<0x100000) continue; bclr(a>>12); free_frames++; }
    }
    total_usable_frames = free_frames;
    for(uint64_t p=0;p<bmpages;p++){ if(!btst((bm_phys>>12)+p)){ bset((bm_phys>>12)+p); free_frames--; } }
}
uint64_t pmm_total_pages(void){ return total_usable_frames; }
uint64_t pmm_free_pages(void){ return free_frames; }

/* ---------------- heap ---------------- */
typedef struct blk { size_t size; struct blk *next; bool free; } blk_t;
static blk_t *head; static uint64_t hsize, hused;

void heap_init(void){
    uint64_t best=0, bl=0;
    for(uint64_t i=0;i<g_memmap->entry_count;i++){
        struct limine_memmap_entry *e = g_memmap->entries[i];
        if(e->type==LIMINE_MEMMAP_USABLE && e->base>=0x100000 && e->length>bl){ best=e->base; bl=e->length; }
    }
    /* bolgenin basindan sayfalar bitmap'te serbest olmayabilir; serbest ardisik araligi ara */
    uint64_t want = 64ull<<20; if(want > bl*3/4) want = (bl*3/4) & ~4095ull;
    uint64_t start=0, run=0;
    for(uint64_t a=best; a<best+bl; a+=4096){
        if(!btst(a>>12)){ if(!run) start=a; run+=4096; if(run>=want) break; } else run=0;
    }
    if(run < (8ull<<20)) panic("Heap icin yeterli ardisik bellek yok (%lu KiB)", run>>10);
    if(run > want) run = want;
    for(uint64_t a=start;a<start+run;a+=4096){ bset(a>>12); free_frames--; }
    head = (blk_t*)(g_boot.hhdm + start);
    head->size = run - sizeof(blk_t); head->next = 0; head->free = true; hsize = run;
}
void *kmalloc(size_t n){
    n = (n + 15) & ~15ull; if(!n) n = 16;
    for(blk_t *b=head;b;b=b->next){
        if(!b->free || b->size < n) continue;
        if(b->size >= n + sizeof(blk_t) + 32){
            blk_t *r = (blk_t*)((uint8_t*)(b+1) + n);
            r->size = b->size - n - sizeof(blk_t); r->next = b->next; r->free = true;
            b->size = n; b->next = r;
        }
        b->free = false; hused += b->size; return b+1;
    }
    return 0;
}
void *kzalloc(size_t n){ void *p=kmalloc(n); if(p) memset(p,0,n); return p; }
void kfree(void *p){
    if(!p) return; blk_t *b = (blk_t*)p - 1; b->free = true; hused -= b->size;
    for(blk_t *c=head;c;c=c->next)
        while(c->free && c->next && c->next->free){ c->size += sizeof(blk_t)+c->next->size; c->next = c->next->next; }
}
void *krealloc(void *p,size_t n){
    if(!p) return kmalloc(n); blk_t *b=(blk_t*)p-1; if(b->size>=n) return p;
    void *q=kmalloc(n); if(!q) return 0; memcpy(q,p,b->size); kfree(p); return q;
}
uint64_t heap_used(void){ return hused; }
uint64_t heap_size(void){ return hsize; }
