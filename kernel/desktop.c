#include "orbix.h"
/* ORBIX Desktop: pencere yoneticisi, ust cubuk, dock, kisayollar. Uygulamalar apps.c'de. */
#define TITLE_H 30
int g_focus = -1; uint32_t g_fps;
static int zorder[NWIN] = { W_APP, W_WEB, W_IMG, W_TASK, W_HELP, W_DISK, W_NET, W_INST, W_HW, W_MON, W_SETS, W_CALC, W_EDIT, W_FILES, W_TERM };
static int drag = -1, dgx, dgy; static uint32_t frames, fps_tick;

static void raise_win(int id){
    int i=0; while(zorder[i]!=id) i++;
    for(;i<NWIN-1;i++) zorder[i]=zorder[i+1]; zorder[NWIN-1]=id; g_focus=id;
}
void wm_open(int id){ g_win[id].open=true; g_win[id].min=false; raise_win(id); }
static void refocus(void){ g_focus=-1; for(int k=NWIN-1;k>=0;k--) if(g_win[zorder[k]].open&&!g_win[zorder[k]].min){ g_focus=zorder[k]; break; } }

#define BTN_R 8
static void btn_pos(win_t *w,int k,int *cx,int *cy){ *cx=w->x+22+k*26; *cy=w->y+TITLE_H/2; }
static void draw_frame(win_t *w,bool foc){
    pal_t p=ui_pal();
    gfx_fill_alpha(w->x+8,w->y+w->h,w->w-2,8,RGB(0,0,0),foc?110:70);
    gfx_fill_alpha(w->x+w->w,w->y+10,6,w->h-2,RGB(0,0,0),foc?110:70);
    gfx_rrect(w->x,w->y,w->w,w->h,10,p.panel);
    gfx_rrect(w->x,w->y,w->w,TITLE_H,10,p.title); gfx_fill(w->x,w->y+TITLE_H-10,w->w,10,p.title);
    gfx_fill(w->x,w->y+TITLE_H,w->w,1,p.line);
    static const uint32_t col[3]={RGB(255,92,60),RGB(255,180,30),RGB(52,200,90)};
    bool grp=false; for(int k=0;k<3;k++){ int cx,cy; btn_pos(w,k,&cx,&cy); if(ui_hover(cx-BTN_R-2,cy-BTN_R-2,2*BTN_R+4,2*BTN_R+4)) grp=true; }
    for(int k=0;k<3;k++){ int cx,cy; btn_pos(w,k,&cx,&cy); uint32_t c=foc?col[k]:gfx_mix(col[k],p.dim,150);
        gfx_rrect_alpha(cx-BTN_R+3,cy+BTN_R-3,2*BTN_R-6,6,3,c,foc?70:30); gfx_sphere(cx,cy,BTN_R,c);
        if(grp){ uint32_t d=k==0?RGB(120,25,10):k==1?RGB(130,80,0):RGB(10,100,40);
            if(k==0){ for(int t=-3;t<=3;t++){ gfx_fill(cx+t-1,cy+t-1,2,2,d); gfx_fill(cx+t-1,cy-t-1,2,2,d); } }
            else if(k==1) gfx_fill(cx-4,cy-1,9,2,d);
            else { gfx_fill(cx-4,cy-4,5,2,d); gfx_fill(cx-4,cy-4,2,5,d); gfx_fill(cx,cy+3,5,2,d); gfx_fill(cx+3,cy-1,2,5,d); } } }
    gfx_text(w->x+96,w->y+7,w->title,foc?p.text:p.dim,1);
}

/* ---------- dock (yalniz onemli uygulamalar; ustune gelince dalga gibi yukselir) ---------- */
typedef struct { const char *label; int win; uint32_t col; int ic; } dock_t;
static const dock_t dock[] = {
  {"Terminal",W_TERM,RGB(108,92,231),0}, {"Files",W_FILES,RGB(224,150,40),1}, {"Editor",W_EDIT,RGB(60,150,220),2},
  {"Settings",W_SETS,RGB(120,130,160),4}, {"Monitor",W_MON,RGB(40,160,200),5}, {"Install",W_INST,RGB(46,175,120),7} };
#define NDOCK_MAX 6
static int ndock(void){ return g_boot.mode ? NDOCK_MAX-1 : NDOCK_MAX; }   /* Install yalniz Live modda */
#define DOCK_ICON 56
#define DOCK_GAP 26
static int dock_wave[NDOCK_MAX];      /* 0..256 yumusatilmis yukselme */
static void dock_rect(int *x,int *y,int *w,int *h){ *w=ndock()*DOCK_ICON+(ndock()+1)*DOCK_GAP; *h=DOCK_ICON+26; *x=((int)gfx_w()-*w)/2; *y=(int)gfx_h()-*h-14; }
static int g_tile=56;
static void icon(int i,int cx,int cy){ gfx_icon(i,cx,cy,g_tile>=50?34:22,RGB(255,255,255)); }
/* true dondurur: animasyon suruyor, yeniden cizim gerekli */
static bool dock_animate(void){
    int dx,dy,dw,dh; dock_rect(&dx,&dy,&dw,&dh); bool busy=false; bool over=g_my>=dy-30&&g_my<dy+dh&&g_mx>=dx-20&&g_mx<dx+dw+20;
    for(int i=0;i<ndock();i++){ int cx=dx+DOCK_GAP+i*(DOCK_ICON+DOCK_GAP)+DOCK_ICON/2; int d=g_mx-cx; if(d<0) d=-d;
        int tgt=0; if(over&&d<130){ int t=130-d; tgt=t*t*256/(130*130); }
        int diff=tgt-dock_wave[i]; if(diff){ int st=diff/3; if(!st) st=diff>0?1:-1; dock_wave[i]+=st; busy=true; } }
    return busy;
}
static void draw_dock(void){
    int dx,dy,dw,dh; dock_rect(&dx,&dy,&dw,&dh); gfx_rrect_alpha(dx,dy,dw,dh,18,g_theme?RGB(255,255,255):RGB(16,20,34),g_theme?190:205);
    for(int i=0;i<ndock();i++){ int wv=dock_wave[i]; int sz=DOCK_ICON+wv*14/256; int lift=wv*26/256;
        int cx=dx+DOCK_GAP+i*(DOCK_ICON+DOCK_GAP)+DOCK_ICON/2, x=cx-sz/2, y=dy+8+DOCK_ICON-sz-lift;
        bool hov=wv>120; 
        { uint32_t c0=hov?gfx_mix(dock[i].col,RGB(255,255,255),40):dock[i].col; gfx_rrect(x,y,sz,sz,14,gfx_mix(c0,RGB(0,0,0),50)); gfx_rrect(x,y,sz,sz-2,14,c0); gfx_rrect_alpha(x+2,y+2,sz-4,sz/2-2,12,RGB(255,255,255),38); }
        icon(dock[i].ic,cx,y+sz/2);
        gfx_text_c(cx,dy+8+DOCK_ICON+6,dock[i].label,g_theme?RGB(60,66,90):RGB(190,198,222),1);
        if(g_win[dock[i].win].open) gfx_fill(cx-8,dy+3,16,3,g_win[dock[i].win].min?RGB(255,180,30):RGB(125,249,255)); }
}
static void draw_topbar(void){
    int W=gfx_w(); uint32_t tx=g_theme?RGB(28,32,48):RGB(230,234,245), dm=g_theme?RGB(100,108,135):RGB(134,142,172);
    gfx_fill_alpha(0,0,W,28,g_theme?RGB(240,242,250):RGB(8,10,18),g_theme?200:170);
    gfx_logo(18,14,24); gfx_text(40,6,"ORBIX",tx,1); gfx_text(104,6,g_boot.mode?"Recovery Mode":"Live Mode",dm,1);
    int y,mo,d,h,mi,s; rtc_get(&y,&mo,&d,&h,&mi,&s); char b[40]; ksnprintf(b,sizeof b,"%04d-%02d-%02d  %02d:%02d",y,mo,d,h,mi); gfx_text_c(W/2,6,b,tx,1);
    { /* sistem tepsisi: ag + pil (sagdan sola) */
        uint32_t ip=net_getip(); bool pres=net_present(); int nic=pres?13:14; uint32_t nc=!pres?dm:(net_link()&&ip)?RGB(90,220,140):RGB(240,190,70);
        gfx_icon(nic,W-28,14,18,nc); gfx_icon(15,W-62,14,18,dm); gfx_icon(16,W-96,14,18,dm); }
    }

/* ---------- ORBIX menusu (XFCE benzeri) ---------- */
typedef struct { const char *label; int win; uint32_t col; int ic; } mitem_t;
static const mitem_t mitems[] = {
  {"System",-1,0,0},
  {"Terminal",W_TERM,RGB(108,92,231),0}, {"Settings",W_SETS,RGB(120,130,160),4}, {"System Monitor",W_MON,RGB(40,160,200),5}, {"Task Manager",W_TASK,RGB(60,170,140),12},
  {"Hardware Info",W_HW,RGB(150,100,220),6}, {"Disk Utility",W_DISK,RGB(200,120,60),8}, {"Install ORBIX",W_INST,RGB(46,175,120),7},
  {"Accessories",-1,0,0},
  {"Files",W_FILES,RGB(224,150,40),1}, {"Text Editor",W_EDIT,RGB(60,150,220),2}, {"Calculator",W_CALC,RGB(230,90,110),3},
  {"Graphics",-1,0,0}, {"Image Viewer",W_IMG,RGB(220,110,160),10},
  {"Network",-1,0,0}, {"Network",W_NET,RGB(60,140,200),9}, {"Web Browser",W_WEB,RGB(46,140,220),9},
  {"Help",-1,0,0}, {"What is ORBIX? / How to use",W_HELP,RGB(70,140,200),11} };
#define NMI ((int)(sizeof mitems/sizeof mitems[0]))
#define MI_H 38
#define MH_H 26
static bool g_menu;
static void menu_rect(int *x,int *y,int *w,int *h){ int hh=10+52; for(int i=0;i<NMI;i++) hh+=mitems[i].win<0?MH_H:MI_H; *x=6; *y=30; *w=320; *h=hh; }
static int menu_pick(int mx,int my){ int x,y,w,h; menu_rect(&x,&y,&w,&h); int iy=y+8; for(int i=0;i<NMI;i++){ int hh=mitems[i].win<0?MH_H:MI_H; if(mitems[i].win>=0 && mx>=x+6&&mx<x+w-6&&my>=iy&&my<iy+hh) return i; iy+=hh; } return -1; }
static void draw_menu(void){
    if(!g_menu) return; int x,y,w,h; menu_rect(&x,&y,&w,&h); pal_t p=ui_pal();
    gfx_rrect_alpha(x,y,w,h,12,g_theme?RGB(250,251,255):RGB(18,22,38),255);
    int iy=y+8;
    for(int i=0;i<NMI;i++){ const mitem_t *m=&mitems[i];
        if(m->win<0){ gfx_text(x+16,iy+7,m->label,p.accent,1); gfx_fill(x+16+(int)strlen(m->label)*8+8,iy+13,w-48-(int)strlen(m->label)*8,1,p.line); iy+=MH_H; continue; }
        bool hov=ui_hover(x+6,iy,w-12,MI_H);
        if(hov) gfx_rrect(x+6,iy,w-12,MI_H-2,8,gfx_mix(m->col,p.panel,150));
        { gfx_rrect(x+14,iy+3,32,32,8,gfx_mix(m->col,RGB(0,0,0),50)); gfx_rrect(x+14,iy+3,32,31,8,m->col); gfx_rrect_alpha(x+15,iy+4,30,14,7,RGB(255,255,255),36); } g_tile=32; icon(m->ic,x+30,iy+19); g_tile=56;
        gfx_text(x+58,iy+11,m->label,p.text,1); iy+=MI_H; }
    int by=y+h-50; gfx_fill(x+12,by-4,w-24,1,p.line);
    ui_button(x+14,by+4,140,34,"Restart",false); ui_button(x+w-154,by+4,140,34,"Shut down",true);
}
static bool menu_click(int mx,int my){
    int x,y,w,h; menu_rect(&x,&y,&w,&h);
    if(g_menu && mx>=x&&mx<x+w&&my>=y&&my<y+h){
        int by=y+h-50; if(my>=by+4&&my<by+38){ if(mx>=x+14&&mx<x+154) system_reboot(); else if(mx>=x+w-154&&mx<x+w-14) system_shutdown(); return true; }
        int i=menu_pick(mx,my); if(i>=0){ g_menu=false; wm_open(mitems[i].win); } return true; }
    if(my<28&&mx<100){ g_menu=!g_menu; return true; }
    if(g_menu){ g_menu=false; return true; }
    return false;
}

/* ---------- sistem tepsisi acilir pencereleri (XFCE benzeri) ---------- */
enum { POP_NONE, POP_NET, POP_BAT, POP_SND, POP_CAL };
static int g_pop;
static const char *MONTHS[]={"January","February","March","April","May","June","July","August","September","October","November","December"};
static int weekday(int y,int m,int d){ static const int t[]={0,3,2,5,0,3,5,1,4,6,2,4}; if(m<3) y--; return (y+y/4-y/100+y/400+t[m-1]+d)%7; }   /* 0=Pazar */
static int mdays(int y,int m){ static const int d[]={31,28,31,30,31,30,31,31,30,31,30,31}; return (m==2&&((y%4==0&&y%100)||y%400==0))?29:d[m-1]; }
static void pop_rect(int *x,int *y,int *w,int *h){ int W=gfx_w(); *y=32; switch(g_pop){
    case POP_CAL: *w=300; *h=290; *x=W/2-150; break; case POP_NET: *w=340; *h=250; *x=W-352; break; default: *w=300; *h=96; *x=W-312; } }
static void draw_tray_pop(void){
    if(!g_pop) return; pal_t p=ui_pal(); int x,y,w,h; pop_rect(&x,&y,&w,&h); char b[96];
    gfx_rrect_alpha(x,y,w,h,12,g_theme?RGB(250,251,255):RGB(18,22,38),255);
    if(g_pop==POP_BAT){ gfx_text(x+16,y+14,"Battery: not detected",p.text,1); gfx_text(x+16,y+40,"ORBIX has no ACPI / battery driver yet,",p.dim,1); gfx_text(x+16,y+58,"so the charge level cannot be shown.",p.dim,1); }
    else if(g_pop==POP_SND){ if(hda_ready()){ gfx_text(x+16,y+14,"Sound: Intel HDA ready",p.text,1); gfx_text(x+16,y+40,"Terminal: play 440 500  |  play file.wav",p.dim,1); } else { gfx_text(x+16,y+14,"Sound: PC speaker only",p.text,1); gfx_text(x+16,y+40,"No HDA audio device found; try: beep",p.dim,1); } }
    else if(g_pop==POP_NET){ uint32_t ip=net_getip(), gw=net_getgw(), dn=net_getdns(); uint8_t mc[6]; net_mac(mc); int ly=y+14;
        gfx_text(x+16,ly,"Wired network",p.text,1); ly+=26;
        if(!net_present()) gfx_text(x+16,ly,"No supported network card (Intel e1000 only)",RGB(235,85,100),1);
        else { gfx_text(x+16,ly,net_link()?"Cable connected":"Cable unplugged",net_link()?RGB(90,220,140):RGB(240,190,70),1); ly+=24;
            ksnprintf(b,sizeof b,"IP       %u.%u.%u.%u",ip>>24,(ip>>16)&255,(ip>>8)&255,ip&255); gfx_text(x+16,ly,b,p.text,1); ly+=20;
            ksnprintf(b,sizeof b,"Gateway  %u.%u.%u.%u",gw>>24,(gw>>16)&255,(gw>>8)&255,gw&255); gfx_text(x+16,ly,b,p.text,1); ly+=20;
            ksnprintf(b,sizeof b,"DNS      %u.%u.%u.%u",dn>>24,(dn>>16)&255,(dn>>8)&255,dn&255); gfx_text(x+16,ly,b,p.text,1); ly+=20;
            ksnprintf(b,sizeof b,"MAC      %02x:%02x:%02x:%02x:%02x:%02x",mc[0],mc[1],mc[2],mc[3],mc[4],mc[5]); gfx_text(x+16,ly,b,p.dim,1); ly+=20;
            ksnprintf(b,sizeof b,"RX %lu  TX %lu packets",net_rxcount(),net_txcount()); gfx_text(x+16,ly,b,p.dim,1); }
        ui_button(x+16,y+h-46,w-32,32,"Network settings",true); }
    else { int Y,Mo,D,H,Mi,S; rtc_get(&Y,&Mo,&D,&H,&Mi,&S); ksnprintf(b,sizeof b,"%s %d",MONTHS[Mo-1],Y); gfx_text_c(x+w/2,y+14,b,p.text,1);
        static const char *dn[]={"Mo","Tu","We","Th","Fr","Sa","Su"}; for(int i=0;i<7;i++) gfx_text_c(x+30+i*40,y+46,dn[i],p.dim,1);
        int first=(weekday(Y,Mo,1)+6)%7, nd=mdays(Y,Mo);
        for(int d=1;d<=nd;d++){ int idx=first+d-1, cx=x+30+(idx%7)*40, cy=y+82+(idx/7)*34; if(d==D){ gfx_circle(cx,cy+8,15,p.accent); ksnprintf(b,sizeof b,"%d",d); gfx_text_c(cx,cy,b,RGB(255,255,255),1); }
            else { ksnprintf(b,sizeof b,"%d",d); gfx_text_c(cx,cy,b,p.text,1); } } }
}
static bool tray_click(int mx,int my){
    int W=gfx_w(); int x,y,w,h;
    if(g_pop){ pop_rect(&x,&y,&w,&h);
        if(g_pop==POP_NET && mx>=x+16&&mx<x+w-16&&my>=y+h-46&&my<y+h-14){ g_pop=POP_NONE; wm_open(W_NET); return true; }
        if(mx>=x&&mx<x+w&&my>=y&&my<y+h) return true; }
    int np=POP_NONE; if(my<28){ if(mx>=W-44) np=POP_NET; else if(mx>=W-78) np=POP_BAT; else if(mx>=W-112) np=POP_SND; else if(mx>=W/2-90&&mx<W/2+90) np=POP_CAL; }
    if(np){ g_pop=(g_pop==np)?POP_NONE:np; return true; }
    if(g_pop){ g_pop=POP_NONE; return true; }
    return false; }
static bool inside(win_t *w,int x,int y){ return w->open && !w->min && x>=w->x&&x<w->x+w->w&&y>=w->y&&y<w->y+w->h; }
static int dr_x0,dr_y0,dr_x1,dr_y1; static bool dr_have;
static void dr_add(win_t *w){ int x0=w->x-12,y0=w->y-12,x1=w->x+w->w+20,y1=w->y+w->h+20; if(!dr_have){ dr_x0=x0;dr_y0=y0;dr_x1=x1;dr_y1=y1; dr_have=true; return; }
    if(x0<dr_x0)dr_x0=x0; if(y0<dr_y0)dr_y0=y0; if(x1>dr_x1)dr_x1=x1; if(y1>dr_y1)dr_y1=y1; }
static void win_toggle_max(int id){
    win_t *w=&g_win[id]; if(id==W_TERM) return;
    if(!w->max){ w->sx=w->x; w->sy=w->y; w->sw=w->w; w->sh=w->h; w->x=0; w->y=28; w->w=(int)gfx_w()-8; w->h=(int)gfx_h()-28-8; w->max=true; }
    else { w->x=w->sx; w->y=w->sy; w->w=w->sw; w->h=w->sh; w->max=false; }
}
static void on_mouse(mouse_state_t *m,bool *prev_l){
    bool press = m->l && !*prev_l; *prev_l = m->l;
    if(drag>=0){ if(!m->l) drag=-1; else { win_t *w=&g_win[drag]; dr_add(w); w->x=m->x-dgx; w->y=m->y-dgy; if(w->y<28) w->y=28; dr_add(w); } return; }
    if(!press) return;
    if(menu_click(m->x,m->y)) return;
    if(tray_click(m->x,m->y)) return;
    int dx,dy,dw,dh; dock_rect(&dx,&dy,&dw,&dh);
    if(m->x>=dx&&m->x<dx+dw&&m->y>=dy-30&&m->y<dy+dh){
        for(int i=0;i<ndock();i++){ int x=dx+DOCK_GAP+i*(DOCK_ICON+DOCK_GAP); if(m->x>=x-DOCK_GAP/2&&m->x<x+DOCK_ICON+DOCK_GAP/2){ int id=dock[i].win;
            if(g_win[id].open && g_win[id].min) wm_open(id);
            else if(g_win[id].open && g_focus!=id) raise_win(id); else if(g_win[id].open){ g_win[id].open=false; refocus(); } else wm_open(id); } }
        return; }
    for(int i=NWIN-1;i>=0;i--){ int id=zorder[i]; win_t *w=&g_win[id]; if(!inside(w,m->x,m->y)) continue;
        raise_win(id); int hit=-1;
        for(int k=0;k<3;k++){ int cx,cy; btn_pos(w,k,&cx,&cy); int ddx=m->x-cx, ddy=m->y-cy; if(ddx*ddx+ddy*ddy<=(BTN_R+3)*(BTN_R+3)) hit=k; }
        if(hit==0){ w->open=false; w->min=false; if(w->max) win_toggle_max(id); refocus(); }
        else if(hit==1){ w->min=true; refocus(); }
        else if(hit==2){ win_toggle_max(id); }
        else if(m->y<w->y+TITLE_H){ if(!w->max){ drag=id; dgx=m->x-w->x; dgy=m->y-w->y; } }
        else if(w->click) w->click(w,m->x-w->x,m->y-w->y);
        return; }
    g_focus=-1;
}

static void shortcut(int k){
    int id=-1; switch(k){ case 't':id=W_TERM;break; case 'f':id=W_FILES;break; case 'e':id=W_EDIT;break; case 'c':id=W_CALC;break;
        case 's':id=W_SETS;break; case 'm':id=W_MON;break; case 'h':id=W_HW;break; case 'i':id=W_INST;break; case 'd':id=W_DISK;break; case 'n':id=W_NET;break; case 'k':id=W_TASK;break; case 'u':id=W_HELP;break; case 'v':id=W_IMG;break; }
    if(id>=0) wm_open(id);
}

/* Fare hangi "etkilesim bolgesinde"? Bolge degismedikce yeniden cizim gerekmez (cogu zaman fare duvar kagidi uzerindedir). */
static int hover_key(int mx,int my){ int W=gfx_w(),H=gfx_h();
    if(my<28) return 1000+(mx<100?1:mx>W-130?2+(mx-(W-130))/34:0);
    if(g_menu) return 3000+(mx/8)*64+my/8;
    if(my>H-120) return 2000+mx/6;
    for(int k=NWIN-1;k>=0;k--){ int id=zorder[k]; win_t *w=&g_win[id]; if(!w->open||w->min) continue; if(mx<w->x||mx>=w->x+w->w||my<w->y||my>=w->y+w->h) continue;
        if(my<w->y+30) return 4000+id*100+(mx-w->x)/20; if(id==W_TERM||id==W_APP) return 4000+id*100+99; return 10000+id*100000+(mx/12)*200+my/12; }
    return 0; }
void desktop_run(void){
    gfx_wallpaper_build(); apps_init(); apps_place(gfx_w(),gfx_h()); g_focus=-1;
    mouse_state_t ms={0}; g_mx=ms.x=gfx_w()/2; g_my=ms.y=gfx_h()/2; bool prev_l=false; uint64_t last=~0ull; key_event_t ke;
    bool full=true, hover=false; uint64_t lastdraw=0; int last_hk=-1; bool scene_ok=false;
    for(;;){
        net_poll(); usb_poll(); if(inst_poll()) full=true; if(browser_poll()) full=true; shell_poll();
        mouse_state_t n; while(mouse_poll(&n)){ bool btn=(n.l!=prev_l); ms=n; g_mx=ms.x; g_my=ms.y; on_mouse(&ms,&prev_l); gfx_cursor_move(ms.x,ms.y);
            if(n.wheel && g_win[W_WEB].open && inside(&g_win[W_WEB],ms.x,ms.y)){ browser_wheel(-n.wheel*3); full=true; }
            else if(n.wheel && g_win[W_TERM].open && inside(&g_win[W_TERM],ms.x,ms.y)){ term_wheel(-n.wheel*3); full=true; }
            if(btn) full=true; else { int hk=hover_key(ms.x,ms.y); if(hk!=last_hk){ last_hk=hk; hover=true; } } }
        while(kbd_poll(&ke)){ full=true;
            if(g_pop&&ke.key==27){ g_pop=POP_NONE; continue; }
            if(g_menu){ g_menu=false; if(ke.key==27) continue; }
            if(ke.ctrl&&ke.alt){ shortcut(ke.key); continue; }
            if(ke.key=='\t'&&ke.alt){ for(int i=0;i<NWIN;i++){ int id=zorder[i]; if(g_win[id].open&&!g_win[id].min&&id!=g_focus){ raise_win(id); break; } } continue; }
            if(g_focus>=0 && g_win[g_focus].key) g_win[g_focus].key(&g_win[g_focus],&ke);
            if(g_focus>=0 && !g_win[g_focus].open) refocus();
        }
        uint64_t t=timer_ticks(), fid=t/((g_win[W_TERM].open||g_win[W_MON].open||g_win[W_APP].open)?25:100); bool dragging=drag>=0;
        bool anim=dock_animate(); if(anim) hover=true;
        bool tick=(fid!=last);
        bool tickonly=tick&&!full&&!hover&&!dragging&&!anim&&!g_win[W_TERM].open&&!g_win[W_MON].open&&!g_win[W_APP].open&&!g_win[W_NET].open&&!g_win[W_TASK].open&&!g_win[W_INST].open;
        if(!dragging&&scene_ok){ scene_ok=false; full=true; }
        if(dragging&&dr_have&&!full){   /* hizli yol: sahne onbellekten geri yukle + yalniz surukledigimiz pencereyi ciz */
            win_t *dw=&g_win[drag];
            if(!scene_ok){ int sx0=dr_x0,sy0=dr_y0,sx1=dr_x1,sy1=dr_y1; (void)sx0;(void)sy0;(void)sx1;(void)sy1;
                gfx_wallpaper_blit(); draw_topbar(); for(int i=0;i<NWIN;i++){ int id=zorder[i]; win_t *w=&g_win[id]; if(!w->open||w->min||id==drag) continue; draw_frame(w,false); if(w->draw) w->draw(w); }
                draw_dock(); draw_menu(); gfx_scene_save(); scene_ok=true; dr_x0=0; dr_y0=0; dr_x1=gfx_w(); dr_y1=gfx_h(); }   /* ilk karede tum ekran */
            int rx=dr_x0,ry=dr_y0,rw=dr_x1-dr_x0,rh=dr_y1-dr_y0; gfx_scene_restore(rx,ry,rw,rh);
            draw_frame(dw,true); if(dw->draw) dw->draw(dw);
            if(ry+rh>gfx_h()-130) draw_dock(); if(ry<28) draw_topbar();
            if(rw>=(int)gfx_w()&&rh>=(int)gfx_h()) gfx_flip(); else gfx_flip_rect(rx,ry,rw,rh);
            dr_have=false; gfx_cursor_move(ms.x,ms.y); frames++; continue; }
        if(full||tick||(hover&&t-lastdraw>=timer_hz()/30+1)||(dragging&&dr_have)){
            if(tick&&!dragging&&!tickonly) full=true;
            last=fid; hover=anim; lastdraw=t;
            gfx_wallpaper_blit(); draw_topbar();
            for(int i=0;i<NWIN;i++){ int id=zorder[i]; win_t *w=&g_win[id]; if(!w->open||w->min) continue; draw_frame(w,g_focus==id); if(w->draw) w->draw(w); }
            draw_dock(); draw_menu(); draw_tray_pop();
            if(!full && dragging && dr_have) gfx_flip_rect(dr_x0,dr_y0,dr_x1-dr_x0,dr_y1-dr_y0); else if(tickonly) gfx_flip_rect(0,0,gfx_w(),28); else gfx_flip();
            dr_have=false; full=false; gfx_cursor_move(ms.x,ms.y);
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
        net_poll(); usb_poll(); { mouse_state_t mn; while(mouse_poll(&mn)) if(mn.wheel){ term_scroll_view(term,-mn.wheel*3); dirty=true; } }
        while(kbd_poll(&ke)){ dirty=true;
            if(ke.key==KEY_PGUP){ term_scroll_view(term,term_rows(term)-2); continue; } if(ke.key==KEY_PGDN){ term_scroll_view(term,-(term_rows(term)-2)); continue; }
            term_view_reset(term); shell_key(term,&ke); shell_exit_requested(); }
        uint64_t t=timer_ticks(), id=t/20;
        if(dirty||id!=last){ last=id; dirty=false;
            gfx_wallpaper_blit(); gfx_fill(0,0,W,28,RGB(40,30,10)); gfx_logo(15,14,22);
            gfx_text(36,6,"ORBIX Recovery Mode",RGB(240,200,110),1);
            gfx_fill(0,28,W,H-28,g_theme?RGB(248,249,252):RGB(13,16,27)); term_draw(term,16,36,true); gfx_flip();
        } else hlt();
    }
}
