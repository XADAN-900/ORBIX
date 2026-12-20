/* ORBIX libc glue: syscalls, printf/puts, malloc (free-list over a static arena), exit. musl provides string/ctype/qsort/atoi, mpaland provides (v)snprintf. */
#include <stddef.h>
#include <stdarg.h>
#include <string.h>
#include "../../third_party/printf/printf.h"
long orb_sc(long n,long a,long b,long c){ long r; __asm__ volatile("int $0x80":"=a"(r):"a"(n),"D"(a),"S"(b),"d"(c):"memory"); return r; }
void _putchar(char c){ orb_sc(1,1,(long)&c,1); }
int puts(const char *s){ orb_sc(1,1,(long)s,strlen(s)); orb_sc(1,1,(long)"\n",1); return 1; }
void exit(int c){ orb_sc(2,c,0,0); for(;;); }
/* malloc: first-fit free list in a 1 MiB static arena (no coalescing of non-adjacent blocks beyond simple merge) */
typedef struct blk { size_t size; int free; struct blk *next; } blk;
static char arena[1<<20] __attribute__((aligned(16))); static blk *head;
void *malloc(size_t n){ n=(n+15)&~15ul; if(!n) n=16; if(!head){ head=(blk*)arena; head->size=sizeof arena-sizeof(blk); head->free=1; head->next=0; }
    for(blk *b=head;b;b=b->next){ if(!b->free||b->size<n) continue; if(b->size>=n+sizeof(blk)+16){ blk *r=(blk*)((char*)(b+1)+n); r->size=b->size-n-sizeof(blk); r->free=1; r->next=b->next; b->size=n; b->next=r; } b->free=0; return b+1; } return 0; }
void free(void *p){ if(!p) return; blk *b=(blk*)p-1; b->free=1; for(blk *c=head;c;c=c->next) while(c->free&&c->next&&c->next->free){ c->size+=sizeof(blk)+c->next->size; c->next=c->next->next; } }
void *calloc(size_t a,size_t b){ void *p=malloc(a*b); if(p) memset(p,0,a*b); return p; }
void *realloc(void *p,size_t n){ if(!p) return malloc(n); blk *b=(blk*)p-1; if(b->size>=n) return p; void *q=malloc(n); if(!q) return 0; memcpy(q,p,b->size); free(p); return q; }
