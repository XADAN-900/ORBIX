#include "orbix.h"
/* ORBIX Web: metin tabanli tarayici (http/https). HTML -> satirlar + tiklanabilir baglantilar. CSS, JavaScript, resim, form, cerez YOK.
   Indirme ayri bir cekirdek is parcaciginda yapilir; ayristirma masaustu is parcaciginda (yaris yok). */
#define TH 30
#define PCAP (512<<10)
#define MAXL 3000
#define COLS 160
#define MAXLINK 500
#define ULEN 240
typedef struct { uint8_t ch,style; uint16_t link; } cell_t;
static cell_t *doc; static int nlines, scroll, cols=100, curc; static char (*links)[ULEN]; static int nlink;
static char bar[ULEN], page_url[ULEN], title[64]="ORBIX Web", status_[96]="Type an address and press Enter"; static char hist[16][ULEN]; static int nhist;
static uint8_t *raw; static volatile int state; /* 0 bos, 1 indiriliyor, 2 hazir */ static int rawn, http_st; static char ferr[96], furl[ULEN], fbase[ULEN];
/* ---- metin yerlesimi ---- */
static void newline(void){ if(nlines<MAXL-1) nlines++; curc=0; }
static void blank(void){ if(curc) newline(); if(nlines>0&&doc[(nlines-1)*COLS].ch) newline(); }
static void put(uint8_t ch,uint8_t style,uint16_t link){ if(curc>=cols){ /* sozcuk kaydirma */ int k=curc-1; cell_t *l=doc+nlines*COLS; while(k>0&&l[k].ch!=' ') k--; cell_t tmp[COLS]; int n=0; if(k>cols/2){ for(int i=k+1;i<curc;i++){ tmp[n++]=l[i]; l[i].ch=0; } } newline(); for(int i=0;i<n;i++) doc[nlines*COLS+curc++]=tmp[i]; if(ch==' '&&!curc) return; }
    if(nlines>=MAXL-1) return; doc[nlines*COLS+curc++]=(cell_t){ch,style,link}; }
static int lower(int c){ return c>='A'&&c<='Z'?c+32:c; }
static bool ieq(const char *a,const char *b){ for(;*a&&*b;a++,b++) if(lower(*a)!=lower(*b)) return false; return *a==*b; }
static void emit_cp(uint32_t cp,uint8_t st,uint16_t ln){
    static const uint16_t tr[12]={0xE7,0xC7,0x11F,0x11E,0x131,0x130,0xF6,0xD6,0x15F,0x15E,0xFC,0xDC};
    if(cp<127){ if(cp>=32) put((uint8_t)cp,st,ln); return; } for(int i=0;i<12;i++) if(tr[i]==cp){ put(128+i,st,ln); return; }
    const char *s="?"; if(cp==0xA0) s=" "; else if(cp==0x2018||cp==0x2019) s="'"; else if(cp==0x201C||cp==0x201D||cp==0xAB||cp==0xBB) s="\""; else if(cp==0x2013||cp==0x2014) s="-"; else if(cp==0x2026) s="..."; else if(cp==0x2022||cp==0xB7) s="*"; else if(cp==0xA9) s="(c)"; else if(cp==0xE2) s="a"; else if(cp==0xEE) s="i"; else if(cp==0xFB) s="u";
    while(*s) put((uint8_t)*s++,st,ln); }
/* &...; -> kod noktasi; tuketilen bayt sayisi (0: varlik degil) */
static int entity(const char *p,const char *end,uint32_t *cp){
    char n[12]; int k=0; const char *q=p+1; while(q<end&&*q!=';'&&k<11) n[k++]=*q++; if(q>=end||*q!=';') return 0; n[k]=0;
    if(n[0]=='#'){ uint32_t v=0; if(n[1]=='x'||n[1]=='X'){ for(int i=2;n[i];i++){ int c=lower(n[i]); v=v*16+(c>='a'?c-'a'+10:c-'0'); } } else for(int i=1;n[i];i++) v=v*10+n[i]-'0'; *cp=v; }
    else { static const struct { const char *n; uint32_t c; } t[]={{"amp",'&'},{"lt",'<'},{"gt",'>'},{"quot",'"'},{"apos",'\''},{"nbsp",0xA0},{"copy",0xA9},{"mdash",0x2014},{"ndash",0x2013},{"hellip",0x2026},{"rsquo",0x2019},{"lsquo",0x2018},{"ldquo",0x201C},{"rdquo",0x201D},{"raquo",0xBB},{"laquo",0xAB},{"middot",0xB7},{"bull",0x2022},{"ccedil",0xE7},{"Ccedil",0xC7},{"ouml",0xF6},{"Ouml",0xD6},{"uuml",0xFC},{"Uuml",0xDC}};
        *cp=0; for(unsigned i=0;i<sizeof t/sizeof t[0];i++) if(!strcmp(n,t[i].n)) *cp=t[i].c; if(!*cp) return 0; }
    return (int)(q-p)+1; }
static bool attr(const char *a,const char *end,const char *name,char *out,int cap){
    while(a<end){ while(a<end&&(*a==' '||*a=='\n'||*a=='\t'||*a=='\r'||*a=='/')) a++; char nm[24]; int k=0; while(a<end&&*a!='='&&*a!=' '&&*a!='\n'&&*a!='/'){ if(k<23) nm[k++]=*a; a++; } nm[k]=0; while(a<end&&*a==' ') a++;
        if(a>=end||*a!='='){ if(!k) a++; continue; } a++; while(a<end&&*a==' ') a++; char qc=0; if(a<end&&(*a=='"'||*a=='\'')) qc=*a++; int n=0; bool want=ieq(nm,name);
        while(a<end&&(qc?*a!=qc:(*a!=' '&&*a!='\n'))){ uint32_t cp; int e=*a=='&'?entity(a,end,&cp):0; char c=*a; if(e&&cp<127){ c=(char)cp; a+=e; } else a++; if(want&&n<cap-1) out[n++]=c; }
        if(qc&&a<end) a++; if(want){ out[n]=0; return true; } } return false; }
static void parse(const char *s,int n,bool html){
    memset(doc,0,sizeof(cell_t)*COLS*MAXL); nlines=0; curc=0; nlink=0; title[0]=0; const char *p=s,*end=s+n; uint16_t link=0; int head=0,pre=0,tl=0; bool intitle=false,space=false;
    while(p<end){
        if(html&&*p=='<'&&p+1<end){
            if(p+3<end&&!memcmp(p,"<!--",4)){ p+=4; while(p+2<end&&memcmp(p,"-->",3)) p++; p+=3; continue; }
            const char *q=p+1; bool close=false; if(*q=='/'){ close=true; q++; } if(!(lower(*q)>='a'&&lower(*q)<='z')&&*q!='!'){ goto text; }
            char t[12]; int k=0; while(q<end&&*q!=' '&&*q!='>'&&*q!='/'&&*q!='\n'&&*q!='\t'&&*q!='\r'){ if(k<11) t[k++]=lower(*q); q++; } t[k]=0; const char *as=q; char qc=0;
            while(q<end&&(qc||*q!='>')){ if(qc){ if(*q==qc) qc=0; } else if((*q=='"'||*q=='\'')&&q[-1]=='=') qc=*q; q++; } const char *ae=q; p=q<end?q+1:end;
            if(!close&&(!strcmp(t,"script")||!strcmp(t,"style")||!strcmp(t,"svg")||!strcmp(t,"noscript"))){ int L=(int)strlen(t); while(p+L+2<end){ if(p[0]=='<'&&p[1]=='/'){ int i=0; while(i<L&&lower(p[2+i])==t[i]) i++; if(i==L) break; } p++; } while(p<end&&*p!='>') p++; if(p<end) p++; continue; }
            if(!strcmp(t,"title")){ intitle=!close; continue; }
            if(!strcmp(t,"a")){ if(close) link=0; else { char h[ULEN],abs[ULEN]; link=0; if(nlink<MAXLINK-1&&attr(as,ae,"href",h,sizeof h)&&url_join(fbase,h,abs,sizeof abs)){ ksnprintf(links[nlink],ULEN,"%s",abs); link=++nlink; } } }
            else if(!strcmp(t,"br")){ newline(); space=false; }
            else if(t[0]=='h'&&t[1]>='1'&&t[1]<='6'&&!t[2]){ blank(); head=!close; space=false; }
            else if(!strcmp(t,"li")&&!close){ if(curc) newline(); put(' ',0,0); put('*',0,0); put(' ',0,0); space=false; }
            else if(!strcmp(t,"pre")){ blank(); pre=!close; space=false; }
            else if(!strcmp(t,"p")||!strcmp(t,"ul")||!strcmp(t,"ol")||!strcmp(t,"table")||!strcmp(t,"blockquote")){ blank(); space=false; }
            else if(!strcmp(t,"div")||!strcmp(t,"tr")||!strcmp(t,"section")||!strcmp(t,"article")||!strcmp(t,"header")||!strcmp(t,"footer")||!strcmp(t,"nav")||!strcmp(t,"form")){ if(curc) newline(); space=false; }
            else if(!strcmp(t,"td")||!strcmp(t,"th")) space=true;
            else if(!strcmp(t,"img")){ char al[60]; if(attr(as,ae,"alt",al,sizeof al)&&al[0]){ if(space&&curc) put(' ',0,0); put('[',3,link); for(const char *x=al;*x;x++) if((uint8_t)*x>=32&&(uint8_t)*x<127) put(*x,3,link); put(']',3,link); space=true; } }
            continue;
        }
        text:;
        uint32_t cp=(uint8_t)*p; int e;
        if(html&&cp=='&'&&(e=entity(p,end,&cp))) p+=e;
        else if(cp>=0xC0){ int m=cp>=0xF0?3:cp>=0xE0?2:1; cp&=0x3F>>m; p++; while(m--&&p<end&&((uint8_t)*p&0xC0)==0x80) cp=(cp<<6)|((uint8_t)*p++&0x3F); }
        else p++;
        if(intitle){ if(cp>=32&&cp<127&&tl<62&&!(cp==' '&&!tl)){ title[tl++]=(char)cp; title[tl]=0; } continue; }
        if(cp=='\n'&&(pre||!html)){ newline(); continue; }
        if(cp==' '||cp=='\n'||cp=='\t'||cp=='\r'){ if(pre||!html){ if(cp!='\r') put(' ',0,link); } else space=true; continue; }
        if(space&&curc) put(' ',0,0); space=false;
        emit_cp(cp,head?1:link?2:0,link);
    }
    if(curc) newline(); }
/* ---- gezinme ---- */
static void fetch(void *a){ (void)a; char err[96]=""; int st=0; int n=http_get_follow(furl,raw,PCAP,&st,err,sizeof err,fbase,sizeof fbase); rawn=n; http_st=st; ksnprintf(ferr,sizeof ferr,"%s",err); state=2; }
static void init(void){ if(doc) return; doc=kzalloc(sizeof(cell_t)*COLS*MAXL); links=kzalloc(ULEN*MAXLINK); raw=kmalloc(PCAP); }
static void load(const char *u){
    init(); if(!doc||!links||!raw){ ksnprintf(status_,sizeof status_,"out of memory"); return; } if(state==1) return;
    if(strncmp(u,"http://",7)&&strncmp(u,"https://",8)) ksnprintf(furl,sizeof furl,"https://%s",u); else ksnprintf(furl,sizeof furl,"%s",u);
    ksnprintf(bar,sizeof bar,"%s",furl); ksnprintf(status_,sizeof status_,"Loading..."); state=1; if(sched_spawn("web-fetch",fetch,0)<0){ state=0; ksnprintf(status_,sizeof status_,"cannot start download"); } }
bool browser_poll(void){ if(state!=2) return false; state=0;
    if(rawn<0){ ksnprintf(status_,sizeof status_,"%s",ferr); kprintf("[web] error %s\n",ferr); return true; }
    if(page_url[0]&&strcmp(page_url,fbase)){ if(nhist==16){ memmove(hist[0],hist[1],15*ULEN); nhist--; } ksnprintf(hist[nhist++],ULEN,"%s",page_url); }
    ksnprintf(page_url,sizeof page_url,"%s",fbase); ksnprintf(bar,sizeof bar,"%s",fbase); scroll=0;
    bool html=false; for(int i=0;i<rawn-1&&i<4096;i++) if(raw[i]=='<'&&(raw[i+1]=='!'||lower(raw[i+1])=='h'||lower(raw[i+1])=='b'||lower(raw[i+1])=='p'||lower(raw[i+1])=='d')){ html=true; break; }
    parse((const char*)raw,rawn,html); ksnprintf(status_,sizeof status_,"HTTP %d  -  %d bytes, %d links%s",http_st,rawn,nlink,!strncmp(fbase,"https://",8)?"  -  TLS verified":"");
    g_win[W_WEB].title=title[0]?title:"ORBIX Web"; kprintf("[web] loaded %s status %d lines %d links %d title '%s'\n",fbase,http_st,nlines,nlink,title); return true; }
void browser_open(const char *url){ init(); wm_open(W_WEB); if(url&&*url) load(url); }
static void back(void){ if(!nhist||state==1) return; char u[ULEN]; ksnprintf(u,sizeof u,"%s",hist[--nhist]); page_url[0]=0; load(u); }
static int rows(win_t *w){ return (w->h-TH-76)/16; }
static void clamp(win_t *w){ int m=nlines-rows(w); if(scroll>m) scroll=m; if(scroll<0) scroll=0; }
void browser_wheel(int d){ scroll+=d; clamp(&g_win[W_WEB]); }
void browser_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x,y=w->y+TH; init();
    ui_button(x+10,y+8,56,26,"Back",false); gfx_rrect(x+74,y+8,w->w-84,26,6,p.title); int vis=(w->w-100)/8, L=(int)strlen(bar); gfx_text(x+82,y+13,bar+(L>vis?L-vis:0),p.text,1); gfx_fill(x+82+8*(L>vis?vis:L),y+13,2,16,p.accent);
    int c=(w->w-24)/8; if(c>COLS) c=COLS; if(c!=cols&&c>20){ cols=c; if(page_url[0]&&state==0) parse((const char*)raw,rawn,true); }
    clamp(w); int ty=y+44;
    if(!page_url[0]) gfx_text(x+12,ty,"ORBIX Web - text browser. No CSS, JavaScript or images.",p.dim,1);
    for(int r=0;r<rows(w)&&scroll+r<nlines;r++){ const cell_t *l=doc+(scroll+r)*COLS; for(int i=0;i<cols;i++){ if(!l[i].ch) continue; uint32_t col=l[i].link?p.accent:l[i].style==1?RGB(224,160,40):l[i].style==3?p.dim:p.text; gfx_char(x+12+i*8,ty+r*16,(char)l[i].ch,col,1); if(l[i].link) gfx_fill(x+12+i*8,ty+r*16+14,8,1,p.accent); } }
    gfx_text(x+12,w->y+w->h-24,status_,p.dim,1); }
void browser_key(win_t *w,key_event_t *e){ int k=e->key, L=(int)strlen(bar);
    if(e->ctrl){ if(k=='l'){ bar[0]=0; } else if(k=='v'){ for(int i=0;i<g_cliplen&&L<ULEN-1;i++) if(g_clip[i]>32&&g_clip[i]<127) bar[L++]=g_clip[i]; bar[L]=0; } else if(k=='c') clip_set(bar,L); return; }
    if(k=='\n'){ if(bar[0]) load(bar); } else if(k=='\b'){ if(L) bar[L-1]=0; }
    else if(k==KEY_UP) scroll--; else if(k==KEY_DOWN) scroll++; else if(k==KEY_PGUP) scroll-=rows(w)-1; else if(k==KEY_PGDN) scroll+=rows(w)-1; else if(k==KEY_HOME) scroll=0; else if(k==KEY_END) scroll=nlines; else if(k==KEY_LEFT) back();
    else if(k>32&&k<127&&L<ULEN-1){ bar[L]=(char)k; bar[L+1]=0; }
    clamp(w); }
void browser_click(win_t *w,int rx,int ry){
    if(ry>=TH+8&&ry<TH+34){ if(rx>=10&&rx<66) back(); else if(rx>=74) bar[0]=0; return; }
    int r=(ry-TH-44)/16, c=(rx-12)/8; if(ry<TH+44||r<0||r>=rows(w)||c<0||c>=cols||scroll+r>=nlines||state==1) return;
    uint16_t ln=doc[(scroll+r)*COLS+c].link; if(ln){ kprintf("[web] click %s\n",links[ln-1]); load(links[ln-1]); } }
