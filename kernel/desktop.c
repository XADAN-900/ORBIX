#include "orbix.h"
/* ORBIX Desktop: pencere yoneticisi, ust cubuk, dock, kisayollar. Uygulamalar apps.c'de. */
#define TITLE_H 30
int g_focus = -1; uint32_t g_fps;
static int zorder[NWIN] = { W_IMG, W_TASK, W_HELP, W_DISK, W_NET, W_INST, W_HW, W_MON, W_SETS, W_CALC, W_EDIT, W_FILES, W_TERM };
static int drag = -1, dgx, dgy; static uint32_t frames, fps_tick;

static void raise_win(int id){
    int i=0; while(zorder[i]!=id) i++;
    for(;i<NWIN-1;i++) zorder[i]=zorder[i+1]; zorder[NWIN-1]=id; g_focus=id;
}
void wm_open(int id){ g_win[id].open=true; raise_win(id); }
static void refocus(void){ g_focus=-1; for(int k=NWIN-1;k>=0;k--) if(g_win[zorder[k]].open){ g_focus=zorder[k]; break; } }

static void draw_frame(win_t *w,bool foc){
    pal_t p=ui_pal();
    gfx_fill_alpha(w->x+8,w->y+w->h,w->w-2,8,RGB(0,0,0),foc?110:70);
    gfx_fill_alpha(w->x+w->w,w->y+10,6,w->h-2,RGB(0,0,0),foc?110:70);
    gfx_rrect(w->x,w->y,w->w,w->h,10,p.panel);
    gfx_rrect(w->x,w->y,w->w,TITLE_H,10,p.title); gfx_fill(w->x,w->y+TITLE_H-10,w->w,10,p.title);
    gfx_fill(w->x,w->y+TITLE_H,w->w,1,p.line);
    bool hv = ui_hover(w->x+w->w-30,w->y+4,20,20);
    gfx_circle(w->x+w->w-20,w->y+TITLE_H/2,6,foc||hv?RGB(235,85,100):p.dim);
    gfx_text(w->x+14,w->y+7,w->title,foc?p.text:p.dim,1);
}

/* ---------- dock ---------- */
typedef struct { const char *label; int win; uint32_t col; } dock_t;
static const dock_t dock[] = {
  {"Terminal",W_TERM,RGB(108,92,231)}, {"Files",W_FILES,RGB(224,150,40)}, {"Editor",W_EDIT,RGB(60,150,220)}, {"Calc",W_CALC,RGB(230,90,110)},
  {"Settings",W_SETS,RGB(120,130,160)}, {"Monitor",W_MON,RGB(40,160,200)}, {"Hardware",W_HW,RGB(150,100,220)}, {"Install",W_INST,RGB(46,175,120)} };
#define NDOCK 8
#define DOCK_ICON 56
#define DOCK_GAP 22
static void dock_rect(int *x,int *y,int *w,int *h){ *w=NDOCK*DOCK_ICON+(NDOCK+1)*DOCK_GAP; *h=DOCK_ICON+26; *x=((int)gfx_w()-*w)/2; *y=(int)gfx_h()-*h-14; }
static void icon(int i,int cx,int cy){
    uint32_t wh=RGB(255,255,255);
    switch(i){
    case 0: gfx_text(cx-8,cy-8,">_",wh,1); gfx_text(cx-8,cy-8,">_",wh,1); break;
    case 1: gfx_rrect(cx-16,cy-9,32,22,3,wh); gfx_fill(cx-16,cy-13,13,5,wh); break;
    case 2: for(int k=0;k<4;k++) gfx_fill(cx-14,cy-12+k*7,k==3?14:28,3,wh); break;
    case 3: for(int a=0;a<2;a++) for(int b=0;b<2;b++) gfx_rrect(cx-14+a*16,cy-14+b*16,12,12,3,wh); break;
    case 4: gfx_ring(cx,cy,10,6,wh,wh); gfx_fill(cx-2,cy-17,4,6,wh); gfx_fill(cx-2,cy+11,4,6,wh); gfx_fill(cx-17,cy-2,6,4,wh); gfx_fill(cx+11,cy-2,6,4,wh); break;
    case 5: gfx_fill(cx-14,cy+4,7,10,wh); gfx_fill(cx-3,cy-6,7,20,wh); gfx_fill(cx+8,cy-14,7,28,wh); break;
    case 6: gfx_rrect(cx-11,cy-11,22,22,4,wh); for(int k=0;k<3;k++){ gfx_fill(cx-8+k*7,cy-16,3,5,wh); gfx_fill(cx-8+k*7,cy+11,3,5,wh); gfx_fill(cx-16,cy-8+k*7,5,3,wh); gfx_fill(cx+11,cy-8+k*7,5,3,wh); } break;
    default: gfx_logo(cx,cy,46); }
}
static void draw_dock(void){
    int dx,dy,dw,dh; dock_rect(&dx,&dy,&dw,&dh); gfx_rrect_alpha(dx,dy,dw,dh,18,g_theme?RGB(255,255,255):RGB(16,20,34),g_theme?190:205);
    for(int i=0;i<NDOCK;i++){ int x=dx+DOCK_GAP+i*(DOCK_ICON+DOCK_GAP), y=dy+8; bool hov=ui_hover(x,y,DOCK_ICON,DOCK_ICON); int yy=y-(hov?4:0);
        gfx_rrect(x,yy,DOCK_ICON,DOCK_ICON,14,hov?gfx_mix(dock[i].col,RGB(255,255,255),50):dock[i].col);
        icon(i,x+DOCK_ICON/2,yy+DOCK_ICON/2);
        gfx_text_c(x+DOCK_ICON/2,y+DOCK_ICON+6,dock[i].label,g_theme?RGB(60,66,90):RGB(190,198,222),1);
        if(g_win[dock[i].win].open) gfx_fill(x+DOCK_ICON/2-8,dy+3,16,3,RGB(125,249,255)); }
}
static void draw_topbar(void){
    int W=gfx_w(); uint32_t tx=g_theme?RGB(28,32,48):RGB(230,234,245), dm=g_theme?RGB(100,108,135):RGB(134,142,172);
    gfx_fill_alpha(0,0,W,28,g_theme?RGB(240,242,250):RGB(8,10,18),g_theme?200:170);
    gfx_logo(15,14,22); gfx_text(36,6,"ORBIX",tx,1); gfx_text(96,6,g_boot.mode?"Recovery Mode":"Live Mode",dm,1);
    int y,mo,d,h,mi,s; rtc_get(&y,&mo,&d,&h,&mi,&s); char b[40]; ksnprintf(b,sizeof b,"%04d-%02d-%02d  %02d:%02d",y,mo,d,h,mi); gfx_text_c(W/2,6,b,tx,1);
    ksnprintf(b,sizeof b,"v%s",ORBIX_VERSION); gfx_text(W-16-(int)strlen(b)*8,6,b,dm,1);
    gfx_text(W-16-(int)strlen(b)*8-24-31*8,6,"Ctrl+Alt+T/F/E/C/S/M/H/D/N/K/U/V",dm,1);
}

static bool inside(win_t *w,int x,int y){ return w->open && x>=w->x&&x<w->x+w->w&&y>=w->y&&y<w->y+w->h; }
static void on_mouse(mouse_state_t *m,bool *prev_l){
    bool press = m->l && !*prev_l; *prev_l = m->l;
    if(drag>=0){ if(!m->l) drag=-1; else { win_t *w=&g_win[drag]; w->x=m->x-dgx; w->y=m->y-dgy; if(w->y<28) w->y=28; } return; }
    if(!press) return;
    int dx,dy,dw,dh; dock_rect(&dx,&dy,&dw,&dh);
    if(m->x>=dx&&m->x<dx+dw&&m->y>=dy&&m->y<dy+dh){
        for(int i=0;i<NDOCK;i++){ int x=dx+DOCK_GAP+i*(DOCK_ICON+DOCK_GAP); if(m->x>=x&&m->x<x+DOCK_ICON){ int id=dock[i].win;
            if(g_win[id].open && g_focus!=id) raise_win(id); else if(g_win[id].open){ g_win[id].open=false; refocus(); } else wm_open(id); } }
        return; }
    for(int i=NWIN-1;i>=0;i--){ int id=zorder[i]; win_t *w=&g_win[id]; if(!inside(w,m->x,m->y)) continue;
        raise_win(id); int cx=w->x+w->w-20, cy=w->y+TITLE_H/2, ddx=m->x-cx, ddy=m->y-cy;
        if(ddx*ddx+ddy*ddy<=100){ w->open=false; refocus(); }
        else if(m->y<w->y+TITLE_H){ drag=id; dgx=m->x-w->x; dgy=m->y-w->y; }
        else if(w->click) w->click(w,m->x-w->x,m->y-w->y);
        return; }
    g_focus=-1;
}

static void shortcut(int k){
    int id=-1; switch(k){ case 't':id=W_TERM;break; case 'f':id=W_FILES;break; case 'e':id=W_EDIT;break; case 'c':id=W_CALC;break;
        case 's':id=W_SETS;break; case 'm':id=W_MON;break; case 'h':id=W_HW;break; case 'i':id=W_INST;break; case 'd':id=W_DISK;break; case 'n':id=W_NET;break; case 'k':id=W_TASK;break; case 'u':id=W_HELP;break; case 'v':id=W_IMG;break; }
    if(id>=0) wm_open(id);
}

void desktop_run(void){
    gfx_wallpaper_build(); apps_init(); apps_place(gfx_w(),gfx_h()); raise_win(W_TERM);
    mouse_state_t ms={0}; g_mx=ms.x=gfx_w()/2; g_my=ms.y=gfx_h()/2; bool prev_l=false; uint64_t last=~0ull; key_event_t ke; bool dirty=true;
    for(;;){
        net_poll();
        mouse_state_t n; while(mouse_poll(&n)){ ms=n; g_mx=ms.x; g_my=ms.y; on_mouse(&ms,&prev_l); dirty=true; }
        while(kbd_poll(&ke)){ dirty=true;
            if(ke.ctrl&&ke.alt){ shortcut(ke.key); continue; }
            if(ke.key=='\t'&&ke.alt){ for(int i=0;i<NWIN;i++){ int id=zorder[i]; if(g_win[id].open&&id!=g_focus){ raise_win(id); break; } } continue; }
            if(g_focus>=0 && g_win[g_focus].key) g_win[g_focus].key(&g_win[g_focus],&ke);
            if(g_focus>=0 && !g_win[g_focus].open) refocus();
        }
        uint64_t t=timer_ticks(), fid=t/20;
        if(dirty||fid!=last){
            last=fid; dirty=false; gfx_wallpaper_blit(); draw_topbar();
            for(int i=0;i<NWIN;i++){ int id=zorder[i]; win_t *w=&g_win[id]; if(!w->open) continue; draw_frame(w,g_focus==id); if(w->draw) w->draw(w); }
            draw_dock(); gfx_cursor(ms.x,ms.y); gfx_flip();
            frames++; if(t-fps_tick>=timer_hz()){ g_fps=frames; frames=0; fps_tick=t; }
        } else hlt();
    }
}

/* Recovery Mode: ayni ORBIX Terminal + Shell, tam ekran, tanilama ile baslar. */
void desktop_recovery(void){
    int W=gfx_w(),H=gfx_h(); gfx_wallpaper_build();
    int cols=(W-32)/8, rows=(H-28-48)/16; term_t *term=term_create(cols,rows);
    term_color(term,RGB(224,160,40)); term_puts(term,"ORBIX RECOVERY MODE\n"); term_color(term,0);
    term_puts(term,"Running self-checks...\n");
    void *p=kmalloc(4096); bool heap_ok=p!=0; kfree(p);
    term_printf(term,"  [%s] heap allocator\n", heap_ok?" ok ":"FAIL");
    term_printf(term,"  [%s] physical memory manager (%lu MiB free)\n", pmm_free_pages()?" ok ":"FAIL", (pmm_free_pages()*4096)>>20);
    term_printf(term,"  [%s] timer interrupt (%lu ticks)\n", timer_ticks()?" ok ":"FAIL", timer_ticks());
    term_printf(term,"  [%s] ramfs\n", fs_node(0)?" ok ":"FAIL");
    term_printf(term,"  [%s] PCI scan (%d devices)\n", pci_count()?" ok ":"WARN", pci_count());
    term_puts(term,"  [skip] disk check: no storage driver yet\n\n");
    shell_init(term);
    uint64_t last=~0ull; key_event_t ke; bool dirty=true;
    for(;;){
        net_poll(); while(kbd_poll(&ke)){ dirty=true; shell_key(term,&ke); shell_exit_requested(); }
        uint64_t t=timer_ticks(), id=t/20;
        if(dirty||id!=last){ last=id; dirty=false;
            gfx_wallpaper_blit(); gfx_fill(0,0,W,28,RGB(40,30,10)); gfx_logo(15,14,22);
            gfx_text(36,6,"ORBIX Recovery Mode",RGB(240,200,110),1);
            gfx_fill(0,28,W,H-28,g_theme?RGB(248,249,252):RGB(13,16,27)); term_draw(term,16,36,true); gfx_flip();
        } else hlt();
    }
}
