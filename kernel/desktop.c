#include "orbis.h"
/* ORBIS Desktop: framebuffer tabanli pencere yoneticisi + dock + ust cubuk. */

enum { W_TERM, W_MON, W_INST, NWIN };
typedef struct { int x,y,w,h; const char *title; bool open; } win_t;
static win_t win[NWIN];
static int zorder[NWIN] = { W_INST, W_MON, W_TERM };   /* son eleman en onde */
static int focus = -1;
static term_t *term;
static int drag = -1, dgx, dgy;
static uint32_t frames, fps, fps_tick;

#define TITLE_H 30
typedef struct { uint32_t bg, panel, title, text, dim, line; } pal_t;
static pal_t pal(void){
    return g_theme ? (pal_t){ RGB(244,246,251), RGB(232,235,244), RGB(222,227,240), RGB(28,32,48), RGB(100,108,135), RGB(200,206,222) }
                   : (pal_t){ RGB(20,24,40),    RGB(28,33,54),    RGB(33,39,64),    RGB(222,228,244), RGB(134,142,172), RGB(52,60,92) };
}
static void raise_win(int id){
    int i=0; while(zorder[i]!=id) i++;
    for(;i<NWIN-1;i++) zorder[i]=zorder[i+1]; zorder[NWIN-1]=id; focus=id;
}
static void open_win(int id){ win[id].open=true; raise_win(id); }

static void bar(int x,int y,int w,int h,uint64_t v,uint64_t max,uint32_t c){
    pal_t p=pal(); gfx_rrect(x,y,w,h,h/2,p.line);
    if(max && v){ int fw=(int)((uint64_t)w*v/max); if(fw<h) fw=h; if(fw>w) fw=w; gfx_rrect(x,y,fw,h,h/2,c); }
}
static void draw_frame(int id,bool foc){
    win_t *w=&win[id]; pal_t p=pal();
    gfx_fill_alpha(w->x+8,w->y+w->h,w->w-2,8,RGB(0,0,0),foc?110:70);            /* golge */
    gfx_fill_alpha(w->x+w->w,w->y+10,6,w->h-2,RGB(0,0,0),foc?110:70);
    gfx_rrect(w->x,w->y,w->w,w->h,10,p.panel);
    gfx_rrect(w->x,w->y,w->w,TITLE_H,10,p.title); gfx_fill(w->x,w->y+TITLE_H-10,w->w,10,p.title);
    gfx_fill(w->x,w->y+TITLE_H,w->w,1,p.line);
    gfx_circle(w->x+w->w-20,w->y+TITLE_H/2,6,foc?RGB(235,85,100):p.dim);
    gfx_text(w->x+14,w->y+7,w->title,foc?p.text:p.dim,1);
}
static void draw_term_win(void){
    win_t *w=&win[W_TERM]; draw_frame(W_TERM,focus==W_TERM);
    term_draw(term,w->x+8,w->y+TITLE_H+6,focus==W_TERM);
}
static void draw_mon(void){
    win_t *w=&win[W_MON]; pal_t p=pal(); draw_frame(W_MON,focus==W_MON);
    int x=w->x+18,y=w->y+TITLE_H+16; char b[96],cpu[64];
    cpu_brand(cpu); gfx_text(x,y,"CPU",p.dim,1); gfx_text(x+72,y,cpu,p.text,1); y+=26;
    uint64_t tot=pmm_total_pages()*4, fr=pmm_free_pages()*4;
    ksnprintf(b,sizeof b,"%lu / %lu MiB",(tot-fr)>>10,tot>>10); gfx_text(x,y,"Memory",p.dim,1); gfx_text(x+72,y,b,p.text,1);
    bar(x,y+20,w->w-36,8,tot-fr,tot,RGB(108,92,231)); y+=46;
    ksnprintf(b,sizeof b,"%lu / %lu KiB",heap_used()>>10,heap_size()>>10); gfx_text(x,y,"Heap",p.dim,1); gfx_text(x+72,y,b,p.text,1);
    bar(x,y+20,w->w-36,8,heap_used(),heap_size(),RGB(125,200,255)); y+=46;
    uint64_t s=timer_ticks()/timer_hz(); ksnprintf(b,sizeof b,"%luh %02lum %02lus",s/3600,(s/60)%60,s%60);
    gfx_text(x,y,"Uptime",p.dim,1); gfx_text(x+72,y,b,p.text,1); y+=24;
    ksnprintf(b,sizeof b,"%ux%u   %u fps",gfx_w(),gfx_h(),fps); gfx_text(x,y,"Display",p.dim,1); gfx_text(x+72,y,b,p.text,1); y+=24;
    gfx_text(x,y,"Tasks",p.dim,1); gfx_text(x+72,y,"1 (kernel). Scheduler: not implemented",p.text,1); y+=24;
    gfx_text(x,y,"Disks",p.dim,1); gfx_text(x+72,y,"no storage driver yet",RGB(224,160,40),1);
}
static void draw_inst(void){
    win_t *w=&win[W_INST]; pal_t p=pal(); draw_frame(W_INST,focus==W_INST);
    int x=w->x+24,y=w->y+TITLE_H+20;
    gfx_logo(x+30,y+34,56); gfx_text(x+90,y+6,"Install ORBIS",p.text,2); gfx_text(x+90,y+40,"Status: not available yet",RGB(224,160,40),1);
    y+=92;
    const char *l[]={"The graphical installer needs these parts first:","","  [ ] storage driver (AHCI / NVMe)","  [ ] ORBFS on-disk filesystem + partitioning",
        "  [ ] bootloader installer (Limine, UEFI)","  [x] kernel, framebuffer, input, ramfs","","Your disks are never touched in Live Mode.","Planned for v0.6.0 (see ROADMAP.md)."};
    for(int i=0;i<9;i++){ gfx_text(x,y,l[i],i==7||i==8?p.dim:p.text,1); y+=20; }
}
static void draw_all_windows(void){
    for(int i=0;i<NWIN;i++){ int id=zorder[i]; if(!win[id].open) continue;
        if(id==W_TERM) draw_term_win(); else if(id==W_MON) draw_mon(); else draw_inst(); }
}

/* ust cubuk + dock */
typedef struct { const char *glyph, *label; int win; uint32_t col; } dock_t;
static const dock_t dock[3] = { {">_","Terminal",W_TERM,RGB(108,92,231)}, {"|||","Monitor",W_MON,RGB(40,160,200)}, {"O","Install",W_INST,RGB(46,175,120)} };
#define DOCK_ICON 56
#define DOCK_GAP 30
static void dock_rect(int *x,int *y,int *w,int *h){ *w=3*DOCK_ICON+4*DOCK_GAP; *h=DOCK_ICON+22; *x=(gfx_w()-*w)/2; *y=gfx_h()-*h-14; }
static void draw_topbar(void){
    int W=gfx_w(); pal_t p=pal(); (void)p;
    gfx_fill_alpha(0,0,W,28,g_theme?RGB(240,242,250):RGB(8,10,18),g_theme?200:170);
    gfx_logo(18,14,14); gfx_text(36,6,"ORBIS",g_theme?RGB(28,32,48):RGB(230,234,245),1);
    gfx_text(96,6,"Live Mode",g_theme?RGB(100,108,135):RGB(134,142,172),1);
    int y,mo,d,h,mi,s; rtc_get(&y,&mo,&d,&h,&mi,&s); char b[40]; ksnprintf(b,sizeof b,"%04d-%02d-%02d  %02d:%02d",y,mo,d,h,mi);
    gfx_text_c(W/2,6,b,g_theme?RGB(28,32,48):RGB(230,234,245),1);
    ksnprintf(b,sizeof b,"v%s",ORBIS_VERSION); gfx_text(W-16-(int)strlen(b)*8,6,b,g_theme?RGB(100,108,135):RGB(134,142,172),1);
}
static void draw_dock(int mx,int my){
    int dx,dy,dw,dh; dock_rect(&dx,&dy,&dw,&dh); gfx_rrect_alpha(dx,dy,dw,dh,16,g_theme?RGB(255,255,255):RGB(16,20,34),g_theme?190:200);
    for(int i=0;i<3;i++){ int x=dx+DOCK_GAP+i*(DOCK_ICON+DOCK_GAP), y=dy+8; bool hov = mx>=x&&mx<x+DOCK_ICON&&my>=y&&my<y+DOCK_ICON;
        gfx_rrect(x,y-(hov?3:0),DOCK_ICON,DOCK_ICON,12,hov?gfx_mix(dock[i].col,RGB(255,255,255),50):dock[i].col);
        if(i==2) gfx_logo(x+DOCK_ICON/2,y-(hov?3:0)+DOCK_ICON/2,26); else gfx_text_c(x+DOCK_ICON/2,y-(hov?3:0)+DOCK_ICON/2-8,dock[i].glyph,RGB(255,255,255),i==0?2:1);
        gfx_text_c(x+DOCK_ICON/2,y+DOCK_ICON+4,dock[i].label,g_theme?RGB(60,66,90):RGB(190,198,222),1);
        if(win[dock[i].win].open) gfx_fill(x+DOCK_ICON/2-3,dy+dh-6,6,3,RGB(125,249,255));
    }
}

static void place_windows(void){
    int W=gfx_w(),H=gfx_h(); int cols=96,rows=30; if(W<1000){ cols=(W-60)/8; } if(H<700){ rows=(H-180)/16; }
    term=term_create(cols,rows); shell_init(term);
    win[W_TERM]=(win_t){ 40, 50, cols*8+16, rows*16+TITLE_H+14, "ORBIS Terminal", true };
    win[W_MON]=(win_t){ W-460, 60, 420, 280, "System Monitor", false };
    win[W_INST]=(win_t){ W/2-230, H/3, 460, 330, "Install ORBIS", false };
    raise_win(W_TERM);
}
static bool inside(win_t *w,int x,int y){ return w->open && x>=w->x&&x<w->x+w->w&&y>=w->y&&y<w->y+w->h; }

static void on_mouse(mouse_state_t *m,bool *prev_l){
    bool press = m->l && !*prev_l; *prev_l = m->l;
    if(drag>=0){ if(!m->l){ drag=-1; } else { win[drag].x=m->x-dgx; win[drag].y=m->y-dgy; if(win[drag].y<28) win[drag].y=28; } return; }
    if(!press) return;
    kprintf("[ui] click at %d,%d\n",m->x,m->y);
    int dx,dy,dw,dh; dock_rect(&dx,&dy,&dw,&dh);
    if(m->x>=dx&&m->x<dx+dw&&m->y>=dy&&m->y<dy+dh){
        for(int i=0;i<3;i++){ int x=dx+DOCK_GAP+i*(DOCK_ICON+DOCK_GAP); if(m->x>=x&&m->x<x+DOCK_ICON){ int id=dock[i].win;
            if(win[id].open && focus!=id) raise_win(id); else if(win[id].open) win[id].open=false; else open_win(id); } }
        return; }
    for(int i=NWIN-1;i>=0;i--){ int id=zorder[i]; win_t *w=&win[id]; if(!inside(w,m->x,m->y)) continue;
        raise_win(id);
        int cx=w->x+w->w-20, cy=w->y+TITLE_H/2; int ddx=m->x-cx, ddy=m->y-cy;
        if(ddx*ddx+ddy*ddy<=100){ w->open=false; focus=-1; for(int k=NWIN-1;k>=0;k--) if(win[zorder[k]].open){ focus=zorder[k]; break; } }
        else if(m->y < w->y+TITLE_H){ drag=id; dgx=m->x-w->x; dgy=m->y-w->y; }
        return; }
    focus=-1;
}

void desktop_run(void){
    gfx_wallpaper_build(); place_windows();
    mouse_state_t ms={0}; ms.x=gfx_w()/2; ms.y=gfx_h()/2; bool prev_l=false; uint64_t last=~0ull;
    key_event_t ke; bool dirty=true;
    for(;;){
        mouse_state_t n; while(mouse_poll(&n)){ ms=n; on_mouse(&ms,&prev_l); dirty=true; }
        while(kbd_poll(&ke)){ dirty=true;
            if(ke.ctrl&&ke.alt&&ke.key=='t'){ open_win(W_TERM); continue; }
            if(ke.key=='\t' && ke.alt){ for(int i=0;i<NWIN;i++){ int id=zorder[i]; if(win[id].open && id!=focus){ raise_win(id); break; } } continue; }
            if(focus==W_TERM){ shell_key(term,&ke); if(shell_exit_requested()){ win[W_TERM].open=false; focus=-1; } }
        }
        uint64_t t=timer_ticks(), frame_id=t/20;      /* 50 ms: saat/imlec animasyonu */
        if(dirty || frame_id!=last){
            last=frame_id; dirty=false;
            gfx_wallpaper_blit(); draw_topbar(); draw_all_windows(); draw_dock(ms.x,ms.y); gfx_cursor(ms.x,ms.y); gfx_flip();
            frames++; if(t-fps_tick>=timer_hz()){ fps=frames; frames=0; fps_tick=t; }
        } else hlt();
    }
}

/* Recovery Mode: ayni ORBIS Terminal + Shell, tam ekran, tanilama ile baslar. */
void desktop_recovery(void){
    int W=gfx_w(),H=gfx_h(); gfx_wallpaper_build();
    int cols=(W-32)/8, rows=(H-28-48)/16; term=term_create(cols,rows);
    term_color(term,RGB(224,160,40)); term_puts(term,"ORBIS RECOVERY MODE\n"); term_color(term,0);
    term_puts(term,"Running self-checks...\n");
    void *p=kmalloc(4096); bool heap_ok=p!=0; kfree(p);
    term_printf(term,"  [%s] heap allocator\n", heap_ok?" ok ":"FAIL");
    term_printf(term,"  [%s] physical memory manager (%lu MiB free)\n", pmm_free_pages()?" ok ":"FAIL", (pmm_free_pages()*4096)>>20);
    term_printf(term,"  [%s] timer interrupt (%lu ticks)\n", timer_ticks()?" ok ":"FAIL", timer_ticks());
    term_printf(term,"  [%s] ramfs\n", fs_node(0)?" ok ":"FAIL");
    term_puts(term,"  [skip] disk check: no storage driver yet\n\n");
    shell_init(term);
    uint64_t last=~0ull; key_event_t ke; bool dirty=true;
    for(;;){
        while(kbd_poll(&ke)){ dirty=true; shell_key(term,&ke); shell_exit_requested(); }
        uint64_t t=timer_ticks(), id=t/20;
        if(dirty||id!=last){ last=id; dirty=false;
            gfx_wallpaper_blit(); gfx_fill(0,0,W,28,RGB(40,30,10)); gfx_logo(18,14,14);
            gfx_text(36,6,"ORBIS Recovery Mode",RGB(240,200,110),1);
            gfx_fill(0,28,W,H-28,g_theme?RGB(248,249,252):RGB(13,16,27)); term_draw(term,16,36,true); gfx_flip();
        } else hlt();
    }
}
