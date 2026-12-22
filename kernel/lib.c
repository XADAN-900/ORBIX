#include "orbix.h"

void *memcpy(void *d, const void *s, size_t n){
    void *r = d; __asm__ volatile("rep movsb":"+D"(d),"+S"(s),"+c"(n)::"memory"); return r;
}
void *memset(void *d, int c, size_t n){
    void *r = d; __asm__ volatile("rep stosb":"+D"(d),"+c"(n):"a"(c):"memory"); return r;
}
void *memmove(void *d, const void *s, size_t n){
    uint8_t *dd = d; const uint8_t *ss = s;
    if (dd == ss || !n) return d;
    if (dd < ss) { __asm__ volatile("rep movsb":"+D"(dd),"+S"(ss),"+c"(n)::"memory"); }
    else { dd += n-1; ss += n-1;
        __asm__ volatile("std; rep movsb; cld":"+D"(dd),"+S"(ss),"+c"(n)::"memory"); }
    return d;
}
int memcmp(const void *a, const void *b, size_t n){
    const uint8_t *x=a,*y=b; for(size_t i=0;i<n;i++) if(x[i]!=y[i]) return x[i]-y[i]; return 0;
}
size_t strlen(const char *s){ size_t n=0; while(s[n]) n++; return n; }
int strcmp(const char *a,const char *b){ while(*a && *a==*b){a++;b++;} return (uint8_t)*a-(uint8_t)*b; }
static int lc(int c){ return c>='A'&&c<='Z'?c+32:c; }
int strcasecmp(const char *a,const char *b){ while(*a&&lc(*a)==lc(*b)){a++;b++;} return lc((uint8_t)*a)-lc((uint8_t)*b); }
char *strstr(const char *h,const char *n){ if(!*n) return (char*)h; for(;*h;h++){ const char *a=h,*b=n; while(*a&&*b&&*a==*b){a++;b++;} if(!*b) return (char*)h; } return 0; }
char *strchr(const char *s,int c){ for(;;s++){ if(*s==(char)c) return (char*)s; if(!*s) return 0; } }
int strncmp(const char *a,const char *b,size_t n){
    for(size_t i=0;i<n;i++){ if(a[i]!=b[i]) return (uint8_t)a[i]-(uint8_t)b[i]; if(!a[i]) return 0; } return 0;
}
char *strcpy(char *d,const char *s){ char *r=d; while((*d++=*s++)); return r; }
char *strncpy(char *d,const char *s,size_t n){
    size_t i=0; for(;i<n-1 && s[i];i++) d[i]=s[i]; d[i]=0; return d;   /* her zaman NUL ile biter */
}
uint64_t parse_u64(const char *s, bool *ok){
    uint64_t v=0; *ok = (*s!=0);
    for(;*s;s++){ if(*s<'0'||*s>'9'){ *ok=false; return 0; } v=v*10+(*s-'0'); }
    return v;
}

typedef struct { char *b; size_t n, i; } sink_t;
static void put(sink_t *s, char c){ if(s->i+1 < s->n) s->b[s->i] = c; s->i++; }
static void putnum(sink_t *s, uint64_t v, int base, int width, char pad, bool neg, bool upper){
    char t[24]; int n=0; const char *dg = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if(!v) t[n++]='0';
    while(v){ t[n++]=dg[v%base]; v/=base; }
    int len = n + (neg?1:0);
    if(pad==' ') for(int i=len;i<width;i++) put(s,' ');
    if(neg) put(s,'-');
    if(pad=='0') for(int i=len;i<width;i++) put(s,'0');
    while(n) put(s,t[--n]);
}
int kvsnprintf(char *buf, size_t n, const char *fmt, va_list ap){
    sink_t s = { buf, n, 0 };
    for(; *fmt; fmt++){
        if(*fmt != '%'){ put(&s,*fmt); continue; }
        fmt++;
        char pad=' '; int width=0; bool left=false;
        if(*fmt=='-'){ left=true; fmt++; }
        if(*fmt=='0'){ pad='0'; fmt++; }
        if(*fmt=='*'){ width=va_arg(ap,int); if(width<0){ left=true; width=-width; } fmt++; }
        while(*fmt>='0'&&*fmt<='9'){ width=width*10+(*fmt-'0'); fmt++; }
        int prec=-1; if(*fmt=='.'){ fmt++; prec=0; if(*fmt=='*'){ prec=va_arg(ap,int); fmt++; } while(*fmt>='0'&&*fmt<='9'){ prec=prec*10+(*fmt-'0'); fmt++; } }
        int lng=0; while(*fmt=='l'){ lng++; fmt++; }
        switch(*fmt){
        case 'd': { int64_t v = lng ? va_arg(ap,int64_t) : va_arg(ap,int);
                    putnum(&s, v<0?-v:v, 10, width, pad, v<0, false); break; }
        case 'u': { uint64_t v = lng ? va_arg(ap,uint64_t) : va_arg(ap,unsigned);
                    putnum(&s, v, 10, width, pad, false, false); break; }
        case 'x': { uint64_t v = lng ? va_arg(ap,uint64_t) : va_arg(ap,unsigned);
                    putnum(&s, v, 16, width, pad, false, false); break; }
        case 'X': { uint64_t v = lng ? va_arg(ap,uint64_t) : va_arg(ap,unsigned);
                    putnum(&s, v, 16, width, pad, false, true); break; }
        case 'p': { uint64_t v = (uint64_t)va_arg(ap,void*); put(&s,'0'); put(&s,'x');
                    putnum(&s, v, 16, 16, '0', false, false); break; }
        case 'c': put(&s,(char)va_arg(ap,int)); break;
        case 's': { const char *str = va_arg(ap,const char*); if(!str) str="(null)";
                    int l=(int)strlen(str); if(prec>=0&&l>prec) l=prec;
                    if(!left) for(int i=l;i<width;i++) put(&s,' ');
                    for(int q=0;q<l;q++) put(&s,str[q]);
                    if(left) for(int i=l;i<width;i++) put(&s,' ');
                    break; }
        case '%': put(&s,'%'); break;
        default: put(&s,'%'); if(*fmt) put(&s,*fmt); else fmt--; break;
        }
    }
    if(n) s.b[s.i < n ? s.i : n-1] = 0;
    return (int)s.i;
}
int ksnprintf(char *buf,size_t n,const char *fmt,...){
    va_list ap; va_start(ap,fmt); int r=kvsnprintf(buf,n,fmt,ap); va_end(ap); return r;
}
#define KLOG_SZ 16384
static char klog[KLOG_SZ]; static size_t klog_n;           /* son KLOG_SZ bayt, halka */
size_t klog_read(char *out, size_t max){
    size_t n = klog_n < KLOG_SZ ? klog_n : KLOG_SZ, st = klog_n - n, o = 0;
    if(n > max-1) { st += n-(max-1); n = max-1; }
    for(size_t i=0;i<n;i++) out[o++] = klog[(st+i)%KLOG_SZ];
    out[o]=0; return o;
}
void kprintf(const char *fmt,...){
    char b[512]; va_list ap; va_start(ap,fmt); kvsnprintf(b,sizeof b,fmt,ap); va_end(ap);
    for(char *p=b;*p;p++){ klog[klog_n++ % KLOG_SZ] = *p; if(*p=='\n') serial_putc('\r'); serial_putc(*p); }
}
