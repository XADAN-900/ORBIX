#include "orbix.h"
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
/* Tek 4 KiB fiziksel sayfa ayir (sifirlanmis). 0 = bellek yok. */
static uint64_t pmm_alloc_page_u(void){
    for(uint64_t i=0x100;i<nframes;i++) if(!btst(i)){ bset(i); free_frames--; memset((void*)(g_boot.hhdm+(i<<12)),0,4096); return i<<12; }
    return 0;
}
uint64_t pmm_alloc_page(void){ uint64_t fl=irq_save(); uint64_t r=pmm_alloc_page_u(); irq_restore(fl); return r; }
/* Cihaz belleklerini (MMIO) HHDM adresine, onbellegi kapali olarak esler. Bootloader yalnizca RAM'i eslemis olabilir. */
#define PG_P 1ull
#define PG_RW 2ull
#define PG_PWT 8ull
#define PG_PCD 16ull
#define PG_PS 128ull
#define PG_NX (1ull<<63)
static uint64_t *tbl_next(uint64_t *t,int idx,bool *ps){
    *ps=false; if(t[idx]&PG_P){ if(t[idx]&PG_PS){ *ps=true; return 0; } return (uint64_t*)(g_boot.hhdm+(t[idx]&0x000FFFFFFFFFF000ull)); }
    uint64_t pg=pmm_alloc_page(); if(!pg) return 0; t[idx]=pg|PG_P|PG_RW; return (uint64_t*)(g_boot.hhdm+pg);
}
bool vmm_map_mmio(uint64_t phys,uint64_t size){
    uint64_t cr3; __asm__ volatile("mov %%cr3,%0":"=r"(cr3)); uint64_t *pml4=(uint64_t*)(g_boot.hhdm+(cr3&0x000FFFFFFFFFF000ull));
    for(uint64_t a=phys&~4095ull;a<phys+size;a+=4096){
        uint64_t va=g_boot.hhdm+a; bool ps;
        uint64_t *pdpt=tbl_next(pml4,(va>>39)&511,&ps); if(ps||!pdpt) return false;
        uint64_t *pd=tbl_next(pdpt,(va>>30)&511,&ps);  if(ps) continue; if(!pd) return false;     /* 1 GiB sayfayla zaten esli */
        uint64_t *pt=tbl_next(pd,(va>>21)&511,&ps);    if(ps) continue; if(!pt) return false;     /* 2 MiB sayfayla zaten esli */
        pt[(va>>12)&511]=a|PG_P|PG_RW|PG_PWT|PG_PCD|PG_NX;
        __asm__ volatile("invlpg (%0)"::"r"(va):"memory");
    }
    return true;
}
void pmm_free_page(uint64_t phys){ uint64_t fl=irq_save(); uint64_t i=phys>>12; if(i<nframes&&btst(i)){ bclr(i); free_frames++; } irq_restore(fl); }
#define PG_US 4ull
static uint64_t *tbl_u(uint64_t *t,int idx,bool create){ if(t[idx]&PG_P){ if(t[idx]&PG_PS) return 0; t[idx]|=PG_US; return (uint64_t*)(g_boot.hhdm+(t[idx]&0x000FFFFFFFFFF000ull)); }
    if(!create) return 0; uint64_t pg=pmm_alloc_page(); if(!pg) return 0; t[idx]=pg|PG_P|PG_RW|PG_US; return (uint64_t*)(g_boot.hhdm+pg); }
/* Surec adres alani: ust yari (cekirdek) paylasilir, alt yari surece ozel. */
uint64_t vmm_new_space(void){ uint64_t cr3; __asm__ volatile("mov %%cr3,%0":"=r"(cr3)); uint64_t pg=pmm_alloc_page(); if(!pg) return 0;
    const uint64_t *src=(const uint64_t*)(g_boot.hhdm+(cr3&0x000FFFFFFFFFF000ull)); uint64_t *dst=(uint64_t*)(g_boot.hhdm+pg); for(int i=256;i<512;i++) dst[i]=src[i]; return pg; }
bool vmm_map_user(uint64_t space,uint64_t va,uint64_t phys,bool w){
    uint64_t *pml4=(uint64_t*)(g_boot.hhdm+space);
    uint64_t *pdpt=tbl_u(pml4,(va>>39)&511,true); if(!pdpt) return false; uint64_t *pd=tbl_u(pdpt,(va>>30)&511,true); if(!pd) return false;
    uint64_t *pt=tbl_u(pd,(va>>21)&511,true); if(!pt) return false; pt[(va>>12)&511]=phys|PG_P|PG_US|(w?PG_RW:0); return true; }
static void free_tables(uint64_t phys,int level){ uint64_t *t=(uint64_t*)(g_boot.hhdm+phys); if(level>1) for(int i=0;i<512;i++) if(t[i]&PG_P) free_tables(t[i]&0x000FFFFFFFFFF000ull,level-1); pmm_free_page(phys); }
/* yalniz sayfa TABLOLARINI birakir; veri sayfalarini surec kendisi birakir */
void vmm_free_space(uint64_t space){ uint64_t *pml4=(uint64_t*)(g_boot.hhdm+space); for(int i=0;i<256;i++) if(pml4[i]&PG_P) free_tables(pml4[i]&0x000FFFFFFFFFF000ull,3); pmm_free_page(space); }
uint64_t pmm_total_pages(void){ return total_usable_frames; }
uint64_t pmm_free_pages(void){ return free_frames; }

/* ---------------- heap ---------------- */
typedef struct blk { size_t size; struct blk *next; bool free; uint64_t pad; } blk_t;   /* 32 bayt: yuk 16-hizali */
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
static void *kmalloc_u(size_t n){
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
void *kmalloc(size_t n){ uint64_t fl=irq_save(); void *p=kmalloc_u(n); irq_restore(fl); return p; }
void *kzalloc(size_t n){ void *p=kmalloc(n); if(p) memset(p,0,n); return p; }
static void kfree_u(void *p){
    if(!p) return; blk_t *b = (blk_t*)p - 1; b->free = true; hused -= b->size;
    for(blk_t *c=head;c;c=c->next)
        while(c->free && c->next && c->next->free){ c->size += sizeof(blk_t)+c->next->size; c->next = c->next->next; }
}
void kfree(void *p){ uint64_t fl=irq_save(); kfree_u(p); irq_restore(fl); }
void *krealloc(void *p,size_t n){
    if(!p) return kmalloc(n); blk_t *b=(blk_t*)p-1; if(b->size>=n) return p;
    void *q=kmalloc(n); if(!q) return 0; memcpy(q,p,b->size); kfree(p); return q;
}
uint64_t heap_used(void){ return hused; }
uint64_t heap_size(void){ return hsize; }
