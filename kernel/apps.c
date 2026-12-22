#include "orbix.h"
/* ORBIX yerel uygulamalari (su an kernel icinde, pencere sistemine kayitli). Userspace gelince tasinacak. */
win_t g_win[NWIN];
int g_mx, g_my;
static term_t *term;

pal_t ui_pal(void){
    return g_theme ? (pal_t){ RGB(244,246,251), RGB(236,239,247), RGB(224,229,242), RGB(28,32,48), RGB(104,112,140), RGB(204,210,226), RGB(88,72,222) }
                   : (pal_t){ RGB(20,24,40),    RGB(27,32,53),    RGB(33,39,64),    RGB(224,230,246), RGB(134,142,172), RGB(52,60,92),   RGB(125,200,255) };
}
bool ui_hover(int x,int y,int w,int h){ return g_mx>=x&&g_mx<x+w&&g_my>=y&&g_my<y+h; }
void ui_button(int x,int y,int w,int h,const char *label,bool primary){
    pal_t p=ui_pal(); bool hv=ui_hover(x,y,w,h);
    uint32_t bg = primary ? (g_theme?RGB(88,72,222):RGB(108,92,231)) : p.title;
    if(hv) bg=gfx_mix(bg,RGB(255,255,255),g_theme&&!primary?0:40);
    gfx_rrect(x,y,w,h,6,bg);
    gfx_text(x+(w-(int)strlen(label)*8)/2,y+(h-16)/2,label,primary?RGB(255,255,255):p.text,1);
}
#define TH 30   /* baslik yuksekligi (desktop.c ile ayni) */

/* ===================== Terminal ===================== */
static void term_win_draw(win_t *w){ term_draw(term,w->x+8,w->y+TH+6,g_focus==W_TERM); }
void term_wheel(int d){ term_scroll_view(term,d); }
static void term_win_key(win_t *w,key_event_t *e){
    if(e->key==KEY_PGUP){ term_scroll_view(term,term_rows(term)-2); return; } if(e->key==KEY_PGDN){ term_scroll_view(term,-(term_rows(term)-2)); return; }
    term_view_reset(term); shell_key(term,e); if(shell_exit_requested()) w->open=false; }

/* ===================== Files ===================== */
static int f_cur, f_sel=-1, f_top; static uint64_t f_lastclick; static int f_lastrow=-2;
#define FROW 24
static int f_list(int *out,int max){
    int tmp[128], n=fs_children(f_cur,tmp,128), c=0;
    for(int i=0;i<n && c<max;i++) if(fs_node(tmp[i])->dir) out[c++]=tmp[i];
    for(int i=0;i<n && c<max;i++) if(!fs_node(tmp[i])->dir) out[c++]=tmp[i];
    return c;
}
static void f_open_sel(void){
    int l[128]; int n=f_list(l,128); if(f_sel<0||f_sel>=n) return; int id=l[f_sel];
    if(fs_node(id)->dir){ f_cur=id; f_sel=-1; f_top=0; } else { editor_open(id); wm_open(W_EDIT); }
}
static void f_new(bool dir){
    char nm[40]; for(int i=1;i<100;i++){ if(dir) ksnprintf(nm,sizeof nm,"folder-%d",i); else ksnprintf(nm,sizeof nm,"untitled-%d.txt",i);
        if(fs_lookup(nm,f_cur)<0){ int r=fs_create(nm,f_cur,dir); if(r>0){ int l[128],n=f_list(l,128); for(int k=0;k<n;k++) if(l[k]==r) f_sel=k; } return; } }
}
static char f_msg[80]; static uint64_t f_msg_t;
static int rm_rec(int n){ fsnode_t *f=fs_node(n); if(!f) return -1; if(f->dir){ int tmp[128]; int c=fs_children(n,tmp,128); for(int i=0;i<c;i++) rm_rec(tmp[i]); } return fs_remove(n); }
static void f_del(void){ int l[128]; int n=f_list(l,128);
    if(f_sel<0||f_sel>=n){ ksnprintf(f_msg,sizeof f_msg,"Select a file or folder first"); f_msg_t=timer_ticks(); return; }
    char nm[40]; ksnprintf(nm,sizeof nm,"%s",fs_node(l[f_sel])->name);
    if(f_cur==0&&(!strcmp(nm,"bin")||!strcmp(nm,"home"))){ ksnprintf(f_msg,sizeof f_msg,"'%s' is a system folder and cannot be deleted",nm); f_msg_t=timer_ticks(); return; }
    if(rm_rec(l[f_sel])==0){ f_sel=-1; ksnprintf(f_msg,sizeof f_msg,"Deleted '%s'",nm); } else ksnprintf(f_msg,sizeof f_msg,"Could not delete '%s'",nm); f_msg_t=timer_ticks(); }
static void f_up(void){ if(f_cur){ f_cur=fs_node(f_cur)->parent; f_sel=-1; f_top=0; } }
static void files_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x,y=w->y+TH;
    int bx=x+12, by=y+8;
    ui_button(bx,by,56,28,"Up",false); ui_button(bx+64,by,92,28,"New File",true); ui_button(bx+164,by,108,28,"New Folder",false); ui_button(bx+280,by,72,28,"Delete",false);
    char path[160]; fs_path(f_cur,path,sizeof path);
    gfx_rrect(x+12,y+44,w->w-24,26,6,p.bg); gfx_text(x+22,y+49,path,p.accent,1);
    int top=y+76, rows=(w->h-TH-76-30)/FROW; int l[128]; int n=f_list(l,128);
    gfx_fill(x+12,top-2,w->w-24,1,p.line);
    gfx_text(x+40,top+4,"Name",p.dim,1); gfx_text(x+w->w-120,top+4,"Size",p.dim,1);
    if(f_sel>=0 && f_sel<f_top) f_top=f_sel; if(f_sel>=f_top+rows) f_top=f_sel-rows+1;
    for(int i=0;i<rows && f_top+i<n;i++){
        fsnode_t *f=fs_node(l[f_top+i]); int ry=top+22+i*FROW; bool sel=(f_top+i==f_sel);
        if(sel) gfx_rrect(x+12,ry,w->w-24,FROW-2,6,g_theme?RGB(206,212,250):RGB(48,56,104));
        else if(ui_hover(x+12,ry,w->w-24,FROW-2)) gfx_rrect(x+12,ry,w->w-24,FROW-2,6,p.title);
        if(f->dir){ gfx_rrect(x+22,ry+6,16,11,2,RGB(240,180,60)); gfx_fill(x+22,ry+4,7,3,RGB(240,180,60)); }
        else { gfx_rrect(x+24,ry+4,12,15,2,p.dim); gfx_fill(x+27,ry+9,6,1,p.panel); gfx_fill(x+27,ry+12,6,1,p.panel); }
        gfx_text(x+46,ry+3,f->name,p.text,1);
        if(!f->dir){ char b[24]; ksnprintf(b,sizeof b,"%lu B",(uint64_t)f->size); gfx_text(x+w->w-120,ry+3,b,p.dim,1); }
    }
    if(!n) gfx_text(x+46,top+30,"(empty folder)",p.dim,1);
    char st[80]; if(f_msg[0]&&timer_ticks()-f_msg_t<timer_hz()*4) ksnprintf(st,sizeof st,"%s",f_msg); else ksnprintf(st,sizeof st,"%d item(s)  -  /home is saved with 'sync'",n); gfx_text(x+14,w->y+w->h-24,st,p.dim,1);
}
static void files_click(win_t *w,int rx,int ry){
    if(ry>=TH+8 && ry<TH+36){
        if(rx>=12&&rx<68) f_up(); else if(rx>=76&&rx<168) f_new(false); else if(rx>=176&&rx<284) f_new(true); else if(rx>=292&&rx<364) f_del();
        return; }
    int top=TH+76+22; if(ry<top) return; int row=(ry-top)/FROW+f_top; int l[128]; int n=f_list(l,128); if(row>=n) { f_sel=-1; return; }
    uint64_t t=timer_ticks(); if(row==f_lastrow && t-f_lastclick<50){ f_sel=row; f_open_sel(); f_lastrow=-2; } else { f_sel=row; f_lastrow=row; f_lastclick=t; }
}
static void files_key(win_t *w,key_event_t *e){
    int l[128]; int n=f_list(l,128);
    if(e->key==KEY_DOWN && f_sel<n-1) f_sel++; else if(e->key==KEY_UP && f_sel>0) f_sel--;
    else if(e->key=='\n') f_open_sel(); else if(e->key==KEY_DEL) f_del(); else if(e->key=='\b') f_up();
}

/* ===================== Text Editor ===================== */
#define EMAX 65000
static char ebuf[EMAX+1]; static int elen, epos, enode=-1, etop; static bool emod;
void editor_open(int node){
    fsnode_t *f=fs_node(node); if(!f||f->dir) return; elen=f->size>EMAX?EMAX:(int)f->size; if(elen) memcpy(ebuf,f->data,elen); ebuf[elen]=0; epos=0; etop=0; enode=node; emod=false;
}
static void e_save(void){
    if(enode<0){ char nm[32]; for(int i=1;i<100;i++){ ksnprintf(nm,sizeof nm,"document-%d.txt",i); if(fs_lookup(nm,0)<0){ enode=fs_create(nm,0,false); break; } } }
    if(enode>0 && fs_write(enode,ebuf,elen,false)==0) emod=false;
}
static void e_pos(int *line,int *col){ int l=0,c=0; for(int i=0;i<epos;i++){ if(ebuf[i]=='\n'){ l++; c=0; } else c++; } *line=l; *col=c; }
static int e_linestart(int line){ int l=0,i=0; while(l<line && i<elen){ if(ebuf[i]=='\n') l++; i++; } return i; }
static void editor_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x+12,y=w->y+TH+10; int cols=(w->w-24)/8, rows=(w->h-TH-52)/16;
    gfx_rrect(w->x+8,w->y+TH+6,w->w-16,w->h-TH-40,6,g_theme?RGB(252,253,255):RGB(13,16,27));
    int cl,cc; e_pos(&cl,&cc); if(cl<etop) etop=cl; if(cl>=etop+rows) etop=cl-rows+1;
    int i=e_linestart(etop); int line=etop;
    for(int r=0;r<rows && i<=elen;r++,line++){
        int c=0; while(i<elen && ebuf[i]!='\n'){ if(c<cols) gfx_char(x+c*8,y+r*16,ebuf[i],p.text,1); c++; i++; } i++;
        if(line==cl && (timer_ticks()/50)%2==0 && g_focus==W_EDIT) gfx_fill(x+(cc<cols?cc:cols-1)*8,y+r*16+1,2,14,p.accent);
        if(i>elen) break; }
    char path[96]="(unsaved)"; if(enode>0) fs_path(enode,path,sizeof path);
    char st[160]; ksnprintf(st,sizeof st,"%s%s   Ln %d, Col %d   Ctrl+S save",path,emod?" *":"",cl+1,cc+1);
    gfx_text(w->x+14,w->y+w->h-24,st,p.dim,1);
}
static void editor_key(win_t *w,key_event_t *e){
    int k=e->key;
    if(e->ctrl){ if(k=='s') e_save();
        else if(k=='c'||k=='x'){ int l,c; e_pos(&l,&c); int s=e_linestart(l),t=s; while(t<elen&&ebuf[t]!='\n') t++; int n=t-s; if(t<elen) n++; clip_set(ebuf+s,n);
            if(k=='x'){ memmove(ebuf+s,ebuf+s+n,elen-s-n+1); elen-=n; epos=s; emod=true; } }
        else if(k=='v'){ for(int i=0;i<g_cliplen&&elen<EMAX-1;i++){ char ch=g_clip[i]; memmove(ebuf+epos+1,ebuf+epos,elen-epos+1); ebuf[epos++]=ch; elen++; emod=true; } }
        return; }
    if(k==KEY_LEFT){ if(epos>0) epos--; } else if(k==KEY_RIGHT){ if(epos<elen) epos++; }
    else if(k==KEY_HOME){ while(epos>0&&ebuf[epos-1]!='\n') epos--; } else if(k==KEY_END){ while(epos<elen&&ebuf[epos]!='\n') epos++; }
    else if(k==KEY_UP||k==KEY_DOWN){ int l,c; e_pos(&l,&c); int tl=k==KEY_UP?l-1:l+1; if(tl<0) return; int s=e_linestart(tl); if(tl>0&&s>=elen&&(elen==0||ebuf[elen-1]!='\n')&&k==KEY_DOWN) return;
        int ll=0; while(s+ll<elen&&ebuf[s+ll]!='\n') ll++; if(k==KEY_DOWN && s>elen) return; epos=s+(c<ll?c:ll); }
    else if(k=='\b'){ if(epos>0){ memmove(ebuf+epos-1,ebuf+epos,elen-epos+1); epos--; elen--; emod=true; } }
    else if(k==KEY_DEL){ if(epos<elen){ memmove(ebuf+epos,ebuf+epos+1,elen-epos); elen--; emod=true; } }
    else if((k=='\n'||(k>=32&&k<127)||(k>=128&&k<140)||k=='\t') && elen<EMAX-1){ char ch=k=='\t'?' ':(char)k; memmove(ebuf+epos+1,ebuf+epos,elen-epos+1); ebuf[epos++]=ch; elen++; emod=true; }
}

/* ===================== Calculator ===================== */
#define S 10000
static int64_t c_acc, c_cur; static char c_op; static bool c_fresh=true, c_dot, c_err, c_negz; static int c_fd, c_digits;
static void c_clear(void){ c_acc=c_cur=0; c_op=0; c_fresh=true; c_dot=false; c_err=false; c_negz=false; c_fd=0; c_digits=0; }
static int64_t c_mul(int64_t a,int64_t b){ int64_t ai=a/S, af=a%S; return ai*b + (af*b)/S; }
static void c_apply(void){
    if(!c_op) { c_acc=c_cur; return; }
    int64_t a=c_acc,b=c_cur,r=0;
    if(c_op=='+') r=a+b; else if(c_op=='-') r=a-b;
    else if(c_op=='*'){ if((a>=0?a:-a)>100000000000LL || (b>=0?b:-b)>100000000000LL){ c_err=true; return; } r=c_mul(a,b); }
    else if(c_op=='/'){ if(!b){ c_err=true; return; } if((a>=0?a:-a)>900000000000000LL){ c_err=true; return; } r=(a*S)/b; }
    if(r>100000000000000LL||r<-100000000000000LL){ c_err=true; return; } c_acc=r; c_cur=r;
}
static void calc_press(int k){
    if(c_err && k!='c') return;
    if(k>='0'&&k<='9'){
        if(c_fresh){ c_cur=0; c_dot=false; c_fd=0; c_digits=0; c_negz=false; c_fresh=false; }
        if(c_digits>=7 && !c_dot) return; if(c_dot && c_fd>=4) return;
        int64_t add; if(c_dot){ c_fd++; int64_t u=S; for(int i=0;i<c_fd;i++) u/=10; add=(k-'0')*u; } else { add=0; c_cur=c_cur*10; c_digits++; add=(k-'0')*(int64_t)S; }
        bool neg=c_cur<0||c_negz; c_cur += neg?-add:add; }
    else if(k=='.'){ if(c_fresh){ c_cur=0; c_fresh=false; c_digits=0; c_negz=false; } c_dot=true; }
    else if(k=='+'||k=='-'||k=='*'||k=='/'){ if(!c_fresh||!c_op){ c_apply(); } c_op=(char)k; c_fresh=true; c_dot=false; c_fd=0; }
    else if(k=='='||k=='\n'){ c_apply(); c_op=0; c_fresh=true; c_dot=false; }
    else if(k=='c'||k==27){ c_clear(); }
    else if(k=='n'){ if(c_cur==0) c_negz=!c_negz; else c_cur=-c_cur; }
    else if(k=='%'){ c_cur=c_cur/100; c_fresh=false; }
}
static void c_fmt(char *o,size_t n){
    if(c_err){ ksnprintf(o,n,"Error"); return; }
    int64_t v=c_cur; bool neg=v<0||(c_negz&&c_cur==0); if(v<0) v=-v; int64_t ip=v/S, fp=v%S; char fr[8]; ksnprintf(fr,sizeof fr,"%04d",(int)fp);
    int fl=4; if(!c_dot) while(fl>0&&fr[fl-1]=='0') fl--; else fl=c_fd?c_fd:0; fr[fl]=0;
    ksnprintf(o,n,"%s%lu%s%s",neg?"-":"",(uint64_t)ip,(c_dot||fl)?".":"",fr);
}
typedef struct { const char *l; int k; int col,row,span; bool prim; } cb_t;
static const cb_t cbs[]={ {"C",'c',0,0,1,0},{"+/-",'n',1,0,1,0},{"%",'%',2,0,1,0},{"/",'/',3,0,1,1},
 {"7",'7',0,1,1,0},{"8",'8',1,1,1,0},{"9",'9',2,1,1,0},{"x",'*',3,1,1,1},{"4",'4',0,2,1,0},{"5",'5',1,2,1,0},{"6",'6',2,2,1,0},{"-",'-',3,2,1,1},
 {"1",'1',0,3,1,0},{"2",'2',1,3,1,0},{"3",'3',2,3,1,0},{"+",'+',3,3,1,1},{"0",'0',0,4,2,0},{".",'.',2,4,1,0},{"=",'=',3,4,1,1} };
static void calc_geom(win_t *w,const cb_t *b,int *x,int *y,int *bw,int *bh){
    int gw=(w->w-32-24)/4; *bh=52; *bw=gw*b->span+(b->span-1)*8; *x=w->x+16+b->col*(gw+8); *y=w->y+TH+14+70+14+b->row*(52+8);
}
static void calc_draw(win_t *w){
    pal_t p=ui_pal(); gfx_rrect(w->x+16,w->y+TH+14,w->w-32,70,10,p.bg);
    char b[40]; c_fmt(b,sizeof b); int l=strlen(b); gfx_text(w->x+w->w-28-l*16,w->y+TH+14+20,b,p.text,2);
    if(c_op){ char o[2]={c_op=='*'?'x':c_op,0}; gfx_text(w->x+26,w->y+TH+20,o,p.accent,1); }
    for(unsigned i=0;i<sizeof cbs/sizeof cbs[0];i++){ int x,y,bw,bh; calc_geom(w,&cbs[i],&x,&y,&bw,&bh); ui_button(x,y,bw,bh,cbs[i].l,cbs[i].prim); }
}
static void calc_click(win_t *w,int rx,int ry){
    for(unsigned i=0;i<sizeof cbs/sizeof cbs[0];i++){ int x,y,bw,bh; calc_geom(w,&cbs[i],&x,&y,&bw,&bh); x-=w->x; y-=w->y;
        if(rx>=x&&rx<x+bw&&ry>=y&&ry<y+bh){ calc_press(cbs[i].k); return; } }
}
static void calc_key(win_t *w,key_event_t *e){ int k=e->key; if(k=='\b'){ c_cur=0; c_fresh=false; c_dot=false; c_fd=0; c_digits=0; return; } if(k=='x') k='*'; calc_press(k); }

/* ===================== Settings ===================== */
static void sets_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x+22,y=w->y+TH+16;
    gfx_text(x,y,"Appearance",p.accent,2); y+=44;
    gfx_text(x,y+6,"Theme",p.text,1); ui_button(x+130,y,90,28,"Dark",g_theme==0); ui_button(x+228,y,90,28,"Light",g_theme==1); y+=44;
    gfx_text(x,y+6,"Wallpaper",p.text,1); const char *wn[3]={"Orbit","Aurora","Graphite"};
    for(int i=0;i<3;i++) ui_button(x+130+i*98,y,90,28,wn[i],g_wall==i); y+=56;
    gfx_text(x,y,"System",p.accent,2); y+=44;
    char b[96]; ksnprintf(b,sizeof b,"ORBIX %s \"%s\"  (%s)",ORBIX_VERSION,ORBIX_CODENAME,g_boot.mode?"Recovery":"Live"); gfx_text(x,y,b,p.text,1); y+=24;
    ksnprintf(b,sizeof b,"Display %ux%u   Language: English   Keyboard: US",gfx_w(),gfx_h()); gfx_text(x,y,b,p.text,1); y+=24;
    ksnprintf(b,sizeof b,"%d PCI devices detected   Persistent settings: not implemented",pci_count()); gfx_text(x,y,b,p.dim,1);
}
static void sets_click(win_t *w,int rx,int ry){
    int y0=TH+16+44;
    if(ry>=y0&&ry<y0+28){ if(rx>=152&&rx<242) g_theme=0; else if(rx>=250&&rx<340) g_theme=1; }
    int y1=y0+44; if(ry>=y1&&ry<y1+28) for(int i=0;i<3;i++) if(rx>=152+i*98&&rx<242+i*98) gfx_wallpaper_style(i);
}

/* ===================== System Monitor ===================== */
static void bar(int x,int y,int w,int h,uint64_t v,uint64_t max,uint32_t c){
    pal_t p=ui_pal(); gfx_rrect(x,y,w,h,h/2,p.line);
    if(max&&v){ int fw=(int)((uint64_t)w*v/max); if(fw<h) fw=h; if(fw>w) fw=w; gfx_rrect(x,y,fw,h,h/2,c); }
}
static void mon_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x+18,y=w->y+TH+16; char b[96],cpu[64]; cpu_brand(cpu);
    gfx_text(x,y,"CPU",p.dim,1); gfx_text(x+72,y,cpu,p.text,1); y+=26;
    uint64_t tot=pmm_total_pages()*4, fr=pmm_free_pages()*4;
    ksnprintf(b,sizeof b,"%lu / %lu MiB",(tot-fr)>>10,tot>>10); gfx_text(x,y,"Memory",p.dim,1); gfx_text(x+72,y,b,p.text,1); bar(x,y+22,w->w-36,8,tot-fr,tot,RGB(108,92,231)); y+=48;
    ksnprintf(b,sizeof b,"%lu / %lu KiB",heap_used()>>10,heap_size()>>10); gfx_text(x,y,"Heap",p.dim,1); gfx_text(x+72,y,b,p.text,1); bar(x,y+22,w->w-36,8,heap_used(),heap_size(),RGB(125,200,255)); y+=48;
    uint64_t s=timer_ticks()/timer_hz(); ksnprintf(b,sizeof b,"%luh %02lum %02lus",s/3600,(s/60)%60,s%60); gfx_text(x,y,"Uptime",p.dim,1); gfx_text(x+72,y,b,p.text,1); y+=24;
    ksnprintf(b,sizeof b,"%ux%u  %u fps",gfx_w(),gfx_h(),g_fps); gfx_text(x,y,"Display",p.dim,1); gfx_text(x+72,y,b,p.text,1); y+=24;
    gfx_text(x,y,"Tasks",p.dim,1); { char tb[48]; ksnprintf(tb,sizeof tb,"%d kernel thread(s), preemptive (no userspace)",sched_count()); gfx_text(x+72,y,tb,p.text,1); } if(0) gfx_text(x+72,y,"kernel threads, round-robin (no userspace)",p.text,1); y+=24;
    ksnprintf(b,sizeof b,"%d SATA disk(s), read-only",disk_count()); gfx_text(x,y,"Disks",p.dim,1); gfx_text(x+72,y,b,RGB(224,160,40),1);
}

/* ===================== Hardware Info ===================== */
static void hw_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x+18,y=w->y+TH+14; char b[200],cpu[64],v[16],fl[200];
    cpu_brand(cpu); cpu_vendor(v); cpu_features(fl,sizeof fl);
    gfx_text(x,y,"Processor",p.accent,1); gfx_text(x+110,y,cpu,p.text,1); y+=20;
    gfx_text(x,y,"Vendor",p.dim,1); gfx_text(x+110,y,v,p.text,1); y+=20;
    gfx_text(x,y,"Features",p.dim,1); gfx_text(x+110,y,fl,p.text,1); y+=20;
    gfx_text(x,y,"Cores",p.dim,1); gfx_text(x+110,y,"1 in use (SMP not implemented)",RGB(224,160,40),1); y+=20;
    ksnprintf(b,sizeof b,"%lu MiB usable of %lu MiB",g_boot.mem_usable>>20,g_boot.mem_total>>20); gfx_text(x,y,"Memory",p.dim,1); gfx_text(x+110,y,b,p.text,1); y+=20;
    ksnprintf(b,sizeof b,"%ux%u 32bpp (UEFI GOP / VBE via bootloader)",g_boot.fb_w,g_boot.fb_h); gfx_text(x,y,"Display",p.dim,1); gfx_text(x+110,y,b,p.text,1); y+=30;
    gfx_fill(x,y,w->w-36,1,p.line); y+=8;
    gfx_text(x,y,"PCI",p.dim,1); gfx_text(x+80,y,"ID",p.dim,1); gfx_text(x+170,y,"Device",p.dim,1); gfx_text(x+w->w-250,y,"Driver",p.dim,1); y+=22;
    int rows=(w->h-(y-w->y)-28)/20, n=pci_count();
    for(int i=0;i<n&&i<rows;i++){ const pci_dev_t *d=pci_get(i);
        ksnprintf(b,sizeof b,"%02x:%02x.%x",d->bus,d->dev,d->fn); gfx_text(x,y,b,p.text,1);
        ksnprintf(b,sizeof b,"%04x:%04x",d->vendor,d->device); gfx_text(x+80,y,b,p.dim,1);
        const char *dn=pci_device_name(d->vendor,d->device); ksnprintf(b,sizeof b,"%s%s%s",pci_vendor_name(d->vendor),dn[0]?" ":"",dn[0]?dn:pci_class_name(d->cls,d->sub));
        gfx_text(x+170,y,b,p.text,1); const char *dr=pci_driver(d); gfx_text(x+w->w-250,y,dr,dr[0]=='n'?RGB(224,160,40):RGB(46,185,115),1); y+=20; }
    if(n>rows){ ksnprintf(b,sizeof b,"... %d more",n-rows); gfx_text(x,y,b,p.dim,1); }
}

/* ===================== Disk Utility / Network (real data) ===================== */
static void disk_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x+20,y=w->y+TH+16; char b[96];
    gfx_text(x,y,"Disks (SATA/AHCI, read-only)",p.accent,2); y+=44;
    if(!disk_count()){ gfx_text(x,y,"No disk detected.",p.dim,1); return; }
    for(int i=0;i<disk_count();i++){ const disk_t *d=disk_get(i);
        gfx_rrect(x,y,w->w-40,64,10,p.bg);
        ksnprintf(b,sizeof b,"disk %d  %.40s",i,d->model); gfx_text(x+14,y+10,b,p.text,1);
        ksnprintf(b,sizeof b,"%lu MiB  (%lu sectors)  port %d",d->sectors>>11,d->sectors,d->port); gfx_text(x+14,y+34,b,p.dim,1); y+=74; }
    gfx_text(x,y+10,"Partitioning, formatting and writing: not implemented.",RGB(224,160,40),1);
}
static void net_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x+20,y=w->y+TH+16; char b[96]; uint8_t m[6];
    gfx_text(x,y,"Network",p.accent,2); y+=44;
    if(!net_present()){ gfx_text(x,y,"No supported network card (only Intel e1000).",RGB(224,160,40),1); return; }
    net_mac(m); uint32_t ip=net_getip(), gw=net_getgw();
    ksnprintf(b,sizeof b,"e1000   link %s",net_link()?"UP":"DOWN"); gfx_text(x,y,b,p.text,1); y+=24;
    ksnprintf(b,sizeof b,"MAC %02x:%02x:%02x:%02x:%02x:%02x",m[0],m[1],m[2],m[3],m[4],m[5]); gfx_text(x,y,b,p.text,1); y+=24;
    ksnprintf(b,sizeof b,"IPv4 %u.%u.%u.%u  gateway %u.%u.%u.%u (static)",ip>>24&255,ip>>16&255,ip>>8&255,ip&255,gw>>24&255,gw>>16&255,gw>>8&255,gw&255); gfx_text(x,y,b,p.text,1); y+=24;
    ksnprintf(b,sizeof b,"rx %lu  tx %lu packets",net_rxcount(),net_txcount()); gfx_text(x,y,b,p.text,1); y+=34;
    gfx_text(x,y,"Use 'network ping <ip>' in the terminal.",p.dim,1); y+=22;
    gfx_text(x,y,"Not implemented: IPv6, Wi-Fi.",RGB(224,160,40),1);
}

/* ===================== Task Manager / Help ===================== */
static int tm_sel=-1;
static void task_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x+18,y=w->y+TH+14; char b[96]; thread_info_t t;
    gfx_text(x,y,"PID",p.dim,1); gfx_text(x+60,y,"Name",p.dim,1); gfx_text(x+220,y,"State",p.dim,1); gfx_text(x+320,y,"CPU ticks",p.dim,1); y+=22;
    for(int i=0;sched_info(i,&t);i++){ if(t.pid==tm_sel) gfx_rrect(x-6,y-3,w->w-24,20,6,p.line);
        ksnprintf(b,sizeof b,"%d",t.pid); gfx_text(x,y,b,p.text,1); gfx_text(x+60,y,t.name,p.text,1); gfx_text(x+220,y,t.state==2?"running":"ready",p.text,1);
        ksnprintf(b,sizeof b,"%lu",t.ticks); gfx_text(x+320,y,b,p.text,1); y+=24; }
    ui_button(w->x+18,w->y+w->h-48,130,30,"End Task",false); ui_button(w->x+158,w->y+w->h-48,160,30,"Start demo thread",false);
    gfx_text(w->x+18,w->y+w->h-78,"Kernel threads only (ring 0). Click a row, then End Task.",p.dim,1);
}
static void task_worker(void *a){ (void)a; extern uint64_t *sched_my_counter(void); volatile uint64_t *c=sched_my_counter(); for(;;) (*c)++; }
static void task_click(win_t *w,int rx,int ry){
    if(ry>=TH+36&&ry<TH+36+24*14){ thread_info_t t; int idx=(ry-(TH+36))/24; if(sched_info(idx,&t)) tm_sel=t.pid; }
    if(ry>=w->h-48&&ry<w->h-18){ if(rx>=18&&rx<148&&tm_sel>0){ sched_kill(tm_sel); tm_sel=-1; } else if(rx>=158&&rx<318) sched_spawn("demo",task_worker,0); }
}
static void help_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x+22,y=w->y+TH+16;
    gfx_logo(x+16,y+16,36); gfx_text(x+50,y+2,"What is ORBIX?",p.accent,2); y+=52;
    const char *l[]={
     "ORBIX is a small 64-bit x86_64 desktop operating system written",
     "from scratch (kernel in C and assembly, booted by Limine).",
     "It is an early-stage system, not a Linux replacement yet.",
     "",
     "How to use it",
     "  Click ORBIX (top left) to open the menu with every app.",
     "  Click an icon in the dock at the bottom to open or close an app.",
     "  Drag a window by its title bar; click the red dot to close it.",
     "  The Terminal runs one shell: type 'help' to list all commands.",
     "  Terminal scrollback: mouse wheel or PageUp / PageDown.",
     "  Files in /home are kept on an ORBFS disk when you run 'sync'.",
     "  Packages: orb search | orb install <name> | orb list (built-in repo).",
     "",
     "Works today: desktop, files, editor, SATA/NVMe/USB disks, FAT,",
     "e1000 network (DHCP, DNS, https), HDA audio, UEFI install.",
     "Not yet: SMP, Wi-Fi, Bluetooth, GPU drivers, dynamic Linux apps." };
    for(int i=0;i<16;i++){ gfx_text(x,y,l[i],(i==4)?p.text:p.dim,1); y+=20; }
}
static void img_win_draw(win_t *w){ static bool tried; if(!image_loaded()&&!tried){ tried=true; char e[64]; if(image_make_demo("/home/demo.bmp",0)==0 || fs_lookup("/home/demo.bmp",0)>=0) image_load("/home/demo.bmp",0,e,sizeof e); } image_draw(w->x+10,w->y+TH+10,w->w-20,w->h-TH-20); }
/* ===================== Kullanici programi penceresi (ring 3 GUI sistem cagrilari) ===================== */
#define APPW 640
#define APPH 440
static uint32_t app_px[APPW*APPH]; static int app_w=320, app_h=200; static char app_title[48]; static int app_q[32], app_qh, app_qt; static volatile bool app_used;
static void app_draw(win_t *w){ int ox=w->x+(w->w-app_w)/2, oy=w->y+TH+(w->h-TH-app_h)/2; uint32_t *fb=gfx_target(); int W=gfx_w(), H=gfx_h();
    for(int y=0;y<app_h;y++){ int Y=oy+y; if(Y<0||Y>=H) continue; for(int x=0;x<app_w;x++){ int X=ox+x; if(X<0||X>=W) continue; fb[(size_t)Y*W+X]=app_px[y*APPW+x]; } } }
static void app_key(win_t *w,key_event_t *e){ (void)w; int c=e->key; if(!c) return; int n=(app_qt+1)&31; if(n!=app_qh){ app_q[app_qt]=c; app_qt=n; } }
void app_reset(void){ app_qh=app_qt=0; }
int app_open(const char *title,int w,int h){ if(w<64) w=64; if(h<48) h=48; if(w>APPW) w=APPW; if(h>APPH) h=APPH; app_w=w; app_h=h; strncpy(app_title,title,47); app_title[47]=0;
    for(int i=0;i<APPW*APPH;i++) app_px[i]=0x101828; app_reset(); win_t *g=&g_win[W_APP]; g->title=app_title; g->w=w+20; g->h=h+TH+20; g->x=gfx_w()/2-g->w/2; g->y=gfx_h()/2-g->h/2; app_used=true; wm_open(W_APP); return 0; }
void app_rect(int x,int y,int w,int h,uint32_t c){ for(int j=y;j<y+h;j++){ if(j<0||j>=app_h) continue; for(int i=x;i<x+w;i++) if(i>=0&&i<app_w) app_px[j*APPW+i]=c; } }
void app_text(int x,int y,uint32_t c,const char *s){ for(;*s;s++,x+=8){ unsigned ch=(unsigned char)*s&255; for(int r=0;r<16;r++) for(int k=0;k<8;k++){ int al=orbix_font_a[ch][r][k]; if(!al) continue; int px=x+k,py=y+r; if(px<0||px>=app_w||py<0||py>=app_h) continue;
        uint32_t o=app_px[py*APPW+px]; int a2=al+(al>>7); uint32_t rr=(((c>>16)&255)*a2+((o>>16)&255)*(256-a2))>>8, gg=(((c>>8)&255)*a2+((o>>8)&255)*(256-a2))>>8, bb=((c&255)*a2+(o&255)*(256-a2))>>8; app_px[py*APPW+px]=(rr<<16)|(gg<<8)|bb; } } }
long app_event(void){ if(!g_win[W_APP].open) return -1; if(app_qh==app_qt) return 0; int c=app_q[app_qh]; app_qh=(app_qh+1)&31; return c; }
/* ===================== Install ORBIX (durum penceresi) ===================== */
static int ipage, isel=-1, ires; static bool irun;
static const char *istep[]={"Welcome","Disk","Confirm","Install","Finish"};
static void fmt_size(char *b,int n,uint64_t sec){ uint64_t mb=sec/2048; if(mb>=1024) ksnprintf(b,n,"%lu.%lu GiB",mb/1024,(mb%1024)*10/1024); else ksnprintf(b,n,"%lu MiB",mb); }
bool inst_poll(void){ if(!irun) return false; irun=false; ires=install_to_disk(isel); ipage=4; return true; }
static void inst_draw(win_t *w){
    pal_t p=ui_pal(); int x=w->x,y=w->y+TH, h=w->h-TH, SB=170;
    gfx_fill(x,y,SB,h,p.title); gfx_logo(x+SB/2,y+54,64); gfx_text_c(x+SB/2,y+100,"ORBIX",p.text,2);
    for(int i=0;i<5;i++){ int sy=y+150+i*32; bool cur=(i==ipage), done=(i<ipage);
        gfx_circle(x+26,sy+8,7,cur?p.accent:(done?RGB(52,200,90):p.line)); gfx_text(x+44,sy,istep[i],cur?p.text:p.dim,1); }
    int cx=x+SB+28, cy=y+24, cw=w->w-SB-56; char b[96];
    if(ipage==0){
        gfx_text(cx,cy,"Welcome to ORBIX",p.text,2); cy+=52;
        const char *l[]={"This installs ORBIX onto a SATA disk so that it starts","without the ISO.","","Available today: UEFI boot, a FAT32 system partition,","bootloader and kernel.","Not available yet: BIOS boot, custom partitions,","user accounts, keyboard and language choice."};
        for(int i=0;i<7;i++){ gfx_text(cx,cy,l[i],i>=3?p.dim:p.text,1); cy+=20; } }
    else if(ipage==1){
        gfx_text(cx,cy,"Select the installation disk",p.text,2); cy+=52; int n=disk_count();
        if(!n) gfx_text(cx,cy,"No SATA disk found. Add a disk and restart the installer.",RGB(224,160,40),1);
        for(int i=0;i<n&&i<5;i++){ const disk_t *d=disk_get(i); int ry=cy+i*50; bool sel=(i==isel);
            gfx_rrect(cx,ry,cw,44,8,sel?gfx_mix(p.accent,p.panel,170):p.title); if(ui_hover(cx,ry,cw,44)&&!sel) gfx_rrect_alpha(cx,ry,cw,44,8,RGB(255,255,255),20);
            gfx_circle(cx+22,ry+22,8,sel?p.accent:p.line); if(sel) gfx_circle(cx+22,ry+22,4,RGB(255,255,255));
            fmt_size(b,sizeof b,d->sectors); gfx_text(cx+44,ry+6,d->model,p.text,1); ksnprintf(b+40,40,"Disk %d  -  %s",i,b); gfx_text(cx+44,ry+24,b+40,p.dim,1); } }
    else if(ipage==2){
        gfx_text(cx,cy,"Ready to install",p.text,2); cy+=52; const disk_t *d=disk_get(isel); char sz[24]; if(d) fmt_size(sz,sizeof sz,d->sectors); else sz[0]=0;
        ksnprintf(b,sizeof b,"Disk %d: %s (%s)",isel,d?d->model:"?",sz); gfx_text(cx,cy,b,p.text,1); cy+=36;
        gfx_rrect(cx,cy,cw,64,8,RGB(90,30,40)); gfx_text(cx+14,cy+10,"WARNING: everything on this disk will be erased.",RGB(255,200,200),1); gfx_text(cx+14,cy+34,"This cannot be undone.",RGB(255,200,200),1); }
    else if(ipage==3){
        gfx_text(cx,cy,"Installing ORBIX...",p.text,2); cy+=52; gfx_text(cx,cy,"Writing partition table, filesystem, bootloader and kernel.",p.dim,1); cy+=24;
        gfx_text(cx,cy,"Please do not power off. This takes a few seconds.",p.dim,1); cy+=40;
        gfx_rrect(cx,cy,cw,16,8,p.title); int bw=(int)((timer_ticks()/4)%(uint64_t)(cw-120)); gfx_rrect(cx+bw,cy,120,16,8,p.accent); }
    else {
        if(ires==0){ gfx_text(cx,cy,"Installation complete",RGB(52,200,90),2); cy+=52;
            const char *l[]={"ORBIX was written to the disk (UEFI boot).","Remove the ISO / install medium and restart to boot from the disk.","","Tip: files in /home are kept with the 'sync' command."};
            for(int i=0;i<4;i++){ gfx_text(cx,cy,l[i],i==3?p.dim:p.text,1); cy+=20; } }
        else { gfx_text(cx,cy,"Installation failed",RGB(235,85,100),2); cy+=52; ksnprintf(b,sizeof b,"Error code %d (-2 disk too small, -3/-4 boot files missing, -5.. write error).",ires); gfx_text(cx,cy,b,p.text,1); cy+=20; gfx_text(cx,cy,"Nothing is guaranteed about the disk contents now.",p.dim,1); } }
    int by=w->y+w->h-52;
    if(ipage>0&&ipage<3) ui_button(w->x+w->w-330,by,130,34,"Back",false);
    if(ipage==0) ui_button(w->x+w->w-180,by,150,34,"Next",true);
    else if(ipage==1) ui_button(w->x+w->w-180,by,150,34,"Next",isel>=0);
    else if(ipage==2) ui_button(w->x+w->w-180,by,150,34,"Install",true);
    else if(ipage==4){ if(ires==0) ui_button(w->x+w->w-330,by,130,34,"Restart",true); ui_button(w->x+w->w-180,by,150,34,ires==0?"Close":"Start over",false); }
}
static void inst_click(win_t *w,int rx,int ry){
    int by=w->h-52, SB=170, cx=SB+28, cw=w->w-SB-56; bool back=(rx>=w->w-330&&rx<w->w-200&&ry>=by&&ry<by+34), next=(rx>=w->w-180&&rx<w->w-30&&ry>=by&&ry<by+34);
    if(ipage==0&&next) ipage=1;
    else if(ipage==1){ if(back) ipage=0; else if(next&&isel>=0) ipage=2;
        else { int n=disk_count(); for(int i=0;i<n&&i<5;i++){ int ry0=TH+24+52+i*50; if(rx>=cx&&rx<cx+cw&&ry>=ry0&&ry<ry0+44) isel=i; } } }
    else if(ipage==2){ if(back) ipage=1; else if(next){ ipage=3; irun=true; } }
    else if(ipage==4){ if(ires==0&&back) system_reboot(); else if(next){ ipage=0; isel=-1; w->open=false; if(ires!=0) w->open=true; } }
}

void apps_init(void){ f_cur=0; c_clear(); }
void apps_place(int W,int H){
    int cols=W>=1600?112:96, rows=H>=1000?34:30; if(W<1000) cols=(W-60)/8; if(H<700) rows=(H-180)/16;
    term=term_create(cols,rows); shell_init(term);
    g_win[W_TERM]=(win_t){ 50,60,cols*8+16,rows*16+TH+14,"ORBIX Terminal",false,term_win_draw,term_win_key,0 };
    g_win[W_FILES]=(win_t){ W/2-310,100,620,440,"Files",false,files_draw,files_key,files_click };
    g_win[W_EDIT]=(win_t){ W/2-330,120,660,460,"Text Editor",false,editor_draw,editor_key,0 };
    g_win[W_CALC]=(win_t){ W-380,90,300,440,"Calculator",false,calc_draw,calc_key,calc_click };
    g_win[W_SETS]=(win_t){ W/2-270,110,540,380,"Settings",false,sets_draw,0,sets_click };
    g_win[W_MON]=(win_t){ W-500,80,460,290,"System Monitor",false,mon_draw,0,0 };
    g_win[W_HW]=(win_t){ W/2-360,70,720,500,"Hardware Info",false,hw_draw,0,0 };
    g_win[W_DISK]=(win_t){ W/2-250,130,500,330,"Disk Utility",false,disk_draw,0,0 };
    g_win[W_NET]=(win_t){ W/2-260,140,520,320,"Network",false,net_draw,0,0 };
    g_win[W_TASK]=(win_t){ W/2-250,150,500,380,"Task Manager",false,task_draw,0,task_click };
    g_win[W_HELP]=(win_t){ W/2-300,100,600,400,"What is ORBIX?",false,help_draw,0,0 };
    g_win[W_IMG]=(win_t){ W/2-300,110,600,460,"Image Viewer",false,img_win_draw,0,0 };
    g_win[W_WEB]=(win_t){ W/2-(W>940?450:W/2-10),50,W>940?900:W-20,H>760?640:H-120,"ORBIX Web",false,browser_draw,browser_key,browser_click };
    g_win[W_APP]=(win_t){ W/2-170,140,340,260,"App",false,app_draw,app_key,0 };
    g_win[W_INST]=(win_t){ W/2-340,H/2-250,680,440,"Install ORBIX",false,inst_draw,0,inst_click };
}
