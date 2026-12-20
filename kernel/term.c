#include "orbix.h"
#define HIST 1000
/* ORBIX Terminal: karakter hucreli terminal widget'i. Tek terminal, her modda ayni kod kullanilir. */
typedef struct { char ch; uint32_t fg; } cell_t;
struct term {
    int cols, rows, cx, cy; cell_t *cells; uint32_t fg; int scrolled; cell_t *hist; int hcount, hhead, view;
};
int g_theme = 0;

term_t *term_create(int cols,int rows){
    term_t *t = kzalloc(sizeof *t); if(!t) return 0;
    t->cols=cols; t->rows=rows; t->cells=kzalloc((size_t)cols*rows*sizeof(cell_t));
    t->hist=kzalloc((size_t)cols*HIST*sizeof(cell_t));
    if(!t->cells||!t->hist){ kfree(t); return 0; }
    for(int i=0;i<cols*rows;i++) t->cells[i].ch=' ';
    return t;
}
void term_resize_dims(term_t *t,int *c,int *r){ *c=t->cols; *r=t->rows; }
void term_color(term_t *t,uint32_t fg){ t->fg=fg; }
void term_clear(term_t *t){
    for(int i=0;i<t->cols*t->rows;i++){ t->cells[i].ch=' '; t->cells[i].fg=0; } t->cx=t->cy=0;
}
static void scroll(term_t *t){
    if(t->hist){ memcpy(t->hist+(size_t)t->hhead*t->cols,t->cells,(size_t)t->cols*sizeof(cell_t)); t->hhead=(t->hhead+1)%HIST; if(t->hcount<HIST) t->hcount++; }
    memmove(t->cells, t->cells+t->cols, (size_t)t->cols*(t->rows-1)*sizeof(cell_t));
    for(int i=0;i<t->cols;i++){ t->cells[(t->rows-1)*t->cols+i].ch=' '; t->cells[(t->rows-1)*t->cols+i].fg=0; }
    t->cy=t->rows-1; t->scrolled++;
}
void term_putc(term_t *t,char c){
    t->view=0;
    if(c=='\n'){ t->cx=0; if(++t->cy>=t->rows) scroll(t); return; }
    if(c=='\r'){ t->cx=0; return; }
    if(c=='\b'){ if(t->cx>0) t->cx--; return; }
    if(c=='\t'){ int n=4-(t->cx%4); while(n--) term_putc(t,' '); return; }
    if(t->cx>=t->cols){ t->cx=0; if(++t->cy>=t->rows) scroll(t); }
    cell_t *e=&t->cells[t->cy*t->cols+t->cx++]; e->ch=c; e->fg=t->fg;
}
void term_puts(term_t *t,const char *s){ while(*s) term_putc(t,*s++); }
void term_printf(term_t *t,const char *fmt,...){
    char b[512]; va_list ap; va_start(ap,fmt); kvsnprintf(b,sizeof b,fmt,ap); va_end(ap); term_puts(t,b);
}
/* shell icin: imlec ve kaydirma sayaci */
void term_get_cursor(term_t *t,int *x,int *y,int *sc){ *x=t->cx; *y=t->cy; *sc=t->scrolled; }
void term_set_cursor(term_t *t,int x,int y){ t->cx=x; t->cy=y; }
int  term_cols(term_t *t){ return t->cols; }

void term_scroll_view(term_t *t,int d){ t->view+=d; if(t->view>t->hcount) t->view=t->hcount; if(t->view<0) t->view=0; }
void term_view_reset(term_t *t){ t->view=0; }
int term_rows(term_t *t){ return t->rows; }
void term_draw(term_t *t,int x,int y,bool focused){
    uint32_t bg = g_theme ? RGB(248,249,252) : RGB(13,16,27);
    uint32_t df = g_theme ? RGB(28,32,46)    : RGB(214,221,238);
    gfx_fill(x,y,t->cols*8,t->rows*16,bg);
    for(int r=0;r<t->rows;r++) for(int c=0;c<t->cols;c++){
        int vr=r-t->view; cell_t *e;
        if(vr>=0) e=&t->cells[vr*t->cols+c]; else { int hi=(t->hhead-(-vr)+HIST*2)%HIST; e=&t->hist[(size_t)hi*t->cols+c]; }
        if(e->ch==' '||e->ch==0) continue;
        gfx_char(x+c*8,y+r*16,e->ch,e->fg?e->fg:df,1);
    }
    bool on = ((timer_ticks()*2/timer_hz()) & 1) == 0;
    if(t->view==0 && (focused ? on : true)){
        uint32_t cc = focused ? (g_theme?RGB(70,60,200):RGB(125,249,255)) : RGB(110,116,140);
        if(focused) gfx_fill(x+t->cx*8,y+t->cy*16+13,8,2,cc); else gfx_rect(x+t->cx*8,y+t->cy*16+1,8,14,cc);
    }
}
