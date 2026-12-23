#include "orbix.h"
#define HIST 1000
/* ORBIX Terminal: karakter hucreli terminal widget'i. Tek terminal, her modda ayni kod kullanilir. */
typedef struct { char ch; uint8_t rev; uint32_t fg; } cell_t;
struct term {
    int cols, rows, cx, cy; cell_t *cells; uint32_t fg; int scrolled; cell_t *hist; int hcount, hhead, view;
    int esc, np, par[8], priv, rev, sx_, sy_, top, bot; cell_t *alt; int altx, alty; char reply[24];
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
static void blank(term_t *t,int from,int to){ for(int i=from;i<to;i++){ t->cells[i].ch=' '; t->cells[i].fg=0; t->cells[i].rev=0; } }
/* [top,bot] satir araligini n satir yukari (n>0) ya da asagi kaydir */
static void region(term_t *t,int top,int bot,int n){ int c=t->cols, h=bot-top+1; if(h<=0) return; int m=n<0?-n:n; if(m>h) m=h;
    if(n>0){ memmove(t->cells+top*c,t->cells+(top+m)*c,(size_t)(h-m)*c*sizeof(cell_t)); blank(t,(bot+1-m)*c,(bot+1)*c); }
    else { memmove(t->cells+(top+m)*c,t->cells+top*c,(size_t)(h-m)*c*sizeof(cell_t)); blank(t,top*c,(top+m)*c); } }
static void scroll(term_t *t){
    if(t->hist&&!t->alt){ memcpy(t->hist+(size_t)t->hhead*t->cols,t->cells,(size_t)t->cols*sizeof(cell_t)); t->hhead=(t->hhead+1)%HIST; if(t->hcount<HIST) t->hcount++; }
    region(t,0,t->rows-1,1); t->cy=t->rows-1; t->scrolled++;
}
static void newline(term_t *t){ int bot=t->bot?t->bot:t->rows-1; if(t->cy==bot&&(t->top||bot!=t->rows-1)) region(t,t->top,bot,1); else if(++t->cy>=t->rows) scroll(t); }
static int clampi(int v,int lo,int hi){ return v<lo?lo:v>hi?hi:v; }
static void csi(term_t *t,char c){
    int p0=t->par[0], n=p0?p0:1, C=t->cols, R=t->rows, at=t->cy*C+(t->cx<C?t->cx:C-1), bot=t->bot?t->bot:R-1;
    switch(c){
    case 'A': t->cy=clampi(t->cy-n,0,R-1); break; case 'B': t->cy=clampi(t->cy+n,0,R-1); break;
    case 'C': t->cx=clampi(t->cx+n,0,C-1); break; case 'D': t->cx=clampi(t->cx-n,0,C-1); break;
    case 'G': t->cx=clampi(n-1,0,C-1); break; case 'd': t->cy=clampi(n-1,0,R-1); break;
    case 'H': case 'f': t->cy=clampi(n-1,0,R-1); t->cx=clampi((t->par[1]?t->par[1]:1)-1,0,C-1); break;
    case 'J': if(p0==0) blank(t,at,C*R); else if(p0==1) blank(t,0,at+1); else blank(t,0,C*R); break;
    case 'K': if(p0==0) blank(t,at,(t->cy+1)*C); else if(p0==1) blank(t,t->cy*C,at+1); else blank(t,t->cy*C,(t->cy+1)*C); break;
    case 'L': if(t->cy<=bot) region(t,t->cy,bot,-n); break; case 'M': if(t->cy<=bot) region(t,t->cy,bot,n); break;
    case 'S': region(t,t->top,bot,n); break; case 'T': region(t,t->top,bot,-n); break;
    case 'P': { int end=(t->cy+1)*C; if(n>end-at) n=end-at; memmove(t->cells+at,t->cells+at+n,(size_t)(end-at-n)*sizeof(cell_t)); blank(t,end-n,end); break; }
    case '@': { int end=(t->cy+1)*C; if(n>end-at) n=end-at; memmove(t->cells+at+n,t->cells+at,(size_t)(end-at-n)*sizeof(cell_t)); blank(t,at,at+n); break; }
    case 'r': t->top=clampi((p0?p0:1)-1,0,R-1); t->bot=clampi((t->par[1]?t->par[1]:R)-1,0,R-1); if(t->bot<=t->top){ t->top=0; t->bot=0; } t->cx=t->cy=0; break;
    case 'm': for(int i=0;i<=t->np;i++){ int v=t->par[i]; static const uint32_t col[8]={RGB(90,96,116),RGB(255,110,110),RGB(110,220,140),RGB(240,200,90),RGB(110,160,255),RGB(210,130,240),RGB(100,220,230),RGB(225,230,240)};
            if(v==0){ t->fg=0; t->rev=0; } else if(v==7) t->rev=1; else if(v==27) t->rev=0; else if(v>=30&&v<=37) t->fg=col[v-30]; else if(v>=90&&v<=97) t->fg=col[v-90]; else if(v==39) t->fg=0; else if(v>=40&&v<=47) t->rev=1; else if(v==49) t->rev=0; } break;
    case 's': t->sx_=t->cx; t->sy_=t->cy; break; case 'u': t->cx=t->sx_; t->cy=t->sy_; break;
    case 'n': if(p0==6) ksnprintf(t->reply,sizeof t->reply,"\033[%d;%dR",t->cy+1,(t->cx<C?t->cx:C-1)+1); break;
    case 'h': case 'l': if(t->priv&&(p0==1049||p0==47)){ size_t sz=(size_t)C*R*sizeof(cell_t);
            if(c=='h'&&!t->alt){ t->alt=kmalloc(sz); if(t->alt){ memcpy(t->alt,t->cells,sz); t->altx=t->cx; t->alty=t->cy; blank(t,0,C*R); t->cx=t->cy=0; } }
            else if(c=='l'&&t->alt){ memcpy(t->cells,t->alt,sz); kfree(t->alt); t->alt=0; t->cx=t->altx; t->cy=t->alty; } } break;
    }
}
/* tam ekran programdan sonra gorunumu eski haline getir */
void term_reset_modes(term_t *t){ t->esc=0; t->rev=0; t->fg=0; t->top=t->bot=0; t->reply[0]=0; if(t->alt){ t->priv=1; t->par[0]=1049; csi(t,'l'); } }
const char *term_reply(term_t *t){ static char r[24]; if(!t->reply[0]) return 0; memcpy(r,t->reply,sizeof r); t->reply[0]=0; return r; }
void term_putc(term_t *t,char c){
    t->view=0;
    if(t->esc==1){ if(c=='['){ t->esc=2; t->np=0; t->priv=0; memset(t->par,0,sizeof t->par); return; }
        t->esc=0; if(c=='7'){ t->sx_=t->cx; t->sy_=t->cy; } else if(c=='8'){ t->cx=t->sx_; t->cy=t->sy_; } else if(c=='M'){ if(t->cy==t->top) region(t,t->top,t->bot?t->bot:t->rows-1,-1); else t->cy--; } else if(c=='('||c==')') t->esc=3; return; }
    if(t->esc==3){ t->esc=0; return; }
    if(t->esc==2){ if(c>='0'&&c<='9'){ if(t->par[t->np]<10000) t->par[t->np]=t->par[t->np]*10+c-'0'; return; } if(c==';'){ if(t->np<7) t->np++; return; } if(c=='?'){ t->priv=1; return; } t->esc=0; csi(t,c); return; }
    if(c==27){ t->esc=1; return; }
    if(c=='\a'||c==0||c==14||c==15) return;
    if(c=='\n'){ t->cx=0; newline(t); return; }
    if(c=='\r'){ t->cx=0; return; }
    if(c=='\b'){ if(t->cx>0) t->cx--; return; }
    if(c=='\t'){ int n=4-(t->cx%4); while(n--) term_putc(t,' '); return; }
    if(t->cx>=t->cols){ t->cx=0; newline(t); }
    cell_t *e=&t->cells[t->cy*t->cols+t->cx++]; e->ch=c; e->fg=t->fg; e->rev=t->rev;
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
        if(e->rev){ gfx_fill(x+c*8,y+r*16,8,16,e->fg?e->fg:df); if(e->ch!=' '&&e->ch) gfx_char(x+c*8,y+r*16,e->ch,bg,1); continue; }
        if(e->ch==' '||e->ch==0) continue;
        gfx_char(x+c*8,y+r*16,e->ch,e->fg?e->fg:df,1);
    }
    bool on = ((timer_ticks()*2/timer_hz()) & 1) == 0;
    if(t->view==0 && (focused ? on : true)){
        uint32_t cc = focused ? (g_theme?RGB(70,60,200):RGB(125,249,255)) : RGB(110,116,140);
        if(focused) gfx_fill(x+t->cx*8,y+t->cy*16+13,8,2,cc); else gfx_rect(x+t->cx*8,y+t->cy*16+1,8,14,cc);
    }
}
