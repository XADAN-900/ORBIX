#include "orbix.h"
#include "icons_data.h"

static uint32_t W, H, P;                 /* P: piksel cinsinden pitch */
static uint32_t *fbmem, *bb, *wall, *tgt;

static uint64_t isqrt64(uint64_t n){
    uint64_t r=0, bit=1ull<<62; while(bit>n) bit>>=2;
    while(bit){ if(n>=r+bit){ n-=r+bit; r=(r>>1)+bit; } else r>>=1; bit>>=2; } return r;
}
uint32_t gfx_w(void){ return W; } uint32_t gfx_h(void){ return H; }
uint32_t *gfx_target(void){ return tgt; }

void gfx_init(void){
    fbmem = g_boot.fb; W = g_boot.fb_w; H = g_boot.fb_h; P = g_boot.fb_pitch/4;
    bb = kmalloc((size_t)W*H*4); wall = kmalloc((size_t)W*H*4);
    if(!bb || !wall) panic("gfx: arka tampon ayrilamadi (%ux%u)", W, H);
    tgt = bb;
}
static bool cur_vis;
void gfx_flip(void){
    cur_vis=false;
    for(uint32_t y=0;y<H;y++) memcpy(fbmem + (size_t)y*P, bb + (size_t)y*W, (size_t)W*4);
}
uint32_t gfx_mix(uint32_t a, uint32_t b, int t){      /* t: 0..256, a->b (paketlenmis kanal aritmetigi) */
    uint32_t it = 256 - t;
    uint32_t rb = (((a & 0xFF00FF) * it + (b & 0xFF00FF) * t) >> 8) & 0xFF00FF;
    uint32_t g  = (((a & 0x00FF00) * it + (b & 0x00FF00) * t) >> 8) & 0x00FF00;
    return rb | g;
}
static inline void px(int x,int y,uint32_t c){ if((unsigned)x<W && (unsigned)y<H) tgt[(size_t)y*W+x]=c; }
static inline void pxa(int x,int y,uint32_t c,int a){
    if((unsigned)x<W && (unsigned)y<H && a>0){ uint32_t *p=&tgt[(size_t)y*W+x]; *p = a>=256 ? c : gfx_mix(*p,c,a); } }

void gfx_fill(int x,int y,int w,int h,uint32_t c){
    if(x<0){w+=x;x=0;} if(y<0){h+=y;y=0;}
    if(x+w>(int)W) w=W-x; if(y+h>(int)H) h=H-y; if(w<=0||h<=0) return;
    for(int j=0;j<h;j++){ uint32_t *p=tgt+(size_t)(y+j)*W+x;
        uint64_t n=w; __asm__ volatile("rep stosl":"+D"(p),"+c"(n):"a"(c):"memory"); }
}
void gfx_fill_alpha(int x,int y,int w,int h,uint32_t c,int a){
    if(x<0){w+=x;x=0;} if(y<0){h+=y;y=0;}
    if(x+w>(int)W) w=W-x; if(y+h>(int)H) h=H-y; if(w<=0||h<=0) return;
    for(int j=0;j<h;j++){ uint32_t *p=tgt+(size_t)(y+j)*W+x; for(int i=0;i<w;i++) p[i]=gfx_mix(p[i],c,a); }
}
void gfx_rect(int x,int y,int w,int h,uint32_t c){
    gfx_fill(x,y,w,1,c); gfx_fill(x,y+h-1,w,1,c); gfx_fill(x,y,1,h,c); gfx_fill(x+w-1,y,1,h,c);
}
static void rrect_impl(int x,int y,int w,int h,int r,uint32_t c,int a){
    for(int j=0;j<h;j++){
        int inset=0;
        if(j<r){ int dy=r-j; inset = r - (int)isqrt64((uint64_t)(r*r - (dy-1)*(dy-1)) ); if(inset<0) inset=0; }
        else if(j>=h-r){ int dy=j-(h-r-1); inset = r - (int)isqrt64((uint64_t)(r*r - (dy-1)*(dy-1))); if(inset<0) inset=0; }
        if(a>=256) gfx_fill(x+inset,y+j,w-2*inset,1,c); else gfx_fill_alpha(x+inset,y+j,w-2*inset,1,c,a);
    }
}
void gfx_rrect(int x,int y,int w,int h,int r,uint32_t c){ rrect_impl(x,y,w,h,r,c,256); }
void gfx_rrect_alpha(int x,int y,int w,int h,int r,uint32_t c,int a){ rrect_impl(x,y,w,h,r,c,a); }

static void ring_ex(int cx,int cy,int r16,int th16,uint32_t c1,uint32_t c2,int alpha,bool filled){
    int outer = r16 + th16/2, inner = filled ? -64 : r16 - th16/2;
    int ext = outer/16 + 2;
    for(int y=cy-ext;y<=cy+ext;y++) for(int x=cx-ext;x<=cx+ext;x++){
        int dx=x-cx, dy=y-cy;
        int d = (int)isqrt64(((uint64_t)(dx*dx+dy*dy))<<8);
        int a1 = d - inner + 8; if(a1<0) a1=0; if(a1>16) a1=16;
        int a2 = outer - d + 8; if(a2<0) a2=0; if(a2>16) a2=16;
        int cov = (a1<a2?a1:a2)*16; if(filled) cov = (a2)*16;
        if(cov<=0) continue; if(cov>255) cov=255;
        int t = ((dx+dy)*256)/(4*(ext)) + 128; if(t<0)t=0; if(t>256)t=256;
        uint32_t c = c1==c2 ? c1 : gfx_mix(c1,c2,t);
        pxa(x,y,c,(cov*alpha)>>8);
    }
}
void gfx_circle(int cx,int cy,int r,uint32_t c){ ring_ex(cx,cy,r*16,r*32,c,c,256,true); }
void gfx_ring(int cx,int cy,int r,int thick,uint32_t c1,uint32_t c2){ ring_ex(cx,cy,r*16,thick*16,c1,c2,256,false); }

void gfx_char(int x,int y,char ch,uint32_t fg,int sc){
    int c = (uint8_t)ch & 127;
    if(sc>=2){
        for(int r=0;r<32;r++) for(int b=0;b<16;b++){ int a=orbix_font_big[c][r][b]; if(a) pxa(x+b,y+r,fg,a+(a>>7)); }
    } else {
        for(int r=0;r<16;r++) for(int b=0;b<8;b++){ int a=orbix_font_a[c][r][b]; if(a) pxa(x+b,y+r,fg,a+(a>>7)); }
    }
}
void gfx_text(int x,int y,const char *str,uint32_t fg,int s){
    for(;*str;str++,x+=8*(s>=2?2:1)) gfx_char(x,y,*str,fg,s);
}
void gfx_text_c(int cx,int y,const char *str,uint32_t fg,int s){
    gfx_text(cx - (int)strlen(str)*4*(s>=2?2:1), y, str, fg, s);
}

/* ORBIX logosu: acik gradyan halka + cekirdek + boslukta uydu. size = kare kenar uzunlugu. */
#define LOGO_A RGB(125,249,255)
#define LOGO_B RGB(108,92,231)
void gfx_logo(int cx,int cy,int size){
    int R=size*30/100; if(R<3) R=3;
    int r16=R*16, T16=size*115*16/1000, outer=r16+T16/2, inner=r16-T16/2, ext=outer/16+2;
    ring_ex(cx,cy,size*426*16/1000,16,RGB(230,234,245),RGB(230,234,245),70,false);          /* dis yorunge */
    for(int y=cy-ext;y<=cy+ext;y++) for(int x=cx-ext;x<=cx+ext;x++){
        int dx=x-cx, dy=y-cy;
        int dot=788*dx-616*dy, cr=788*dy+616*dx; if(cr<0) cr=-cr;
        if(dot>0 && cr*1000 < dot*445) continue;                                              /* acik kisim (yay boslugu) */
        int d=(int)isqrt64(((uint64_t)(dx*dx+dy*dy))<<8);
        int a1=d-inner+8; if(a1<0)a1=0; if(a1>16)a1=16; int a2=outer-d+8; if(a2<0)a2=0; if(a2>16)a2=16;
        int cov=(a1<a2?a1:a2)*16; if(cov<=0) continue; if(cov>255) cov=255;
        int t=128+((dx-dy)*707/1000)*256/(2*R); if(t<0)t=0; if(t>256)t=256;
        pxa(x,y,gfx_mix(LOGO_B,LOGO_A,t),cov);
    }
    int capr16=size*92/100;                                                                    /* yuvarlak yay uclari */
    ring_ex(cx+R*970/1000,cy-R*242/1000,capr16,0,gfx_mix(LOGO_B,LOGO_A,230),gfx_mix(LOGO_B,LOGO_A,230),256,true);
    ring_ex(cx+R*469/1000,cy-R*883/1000,capr16,0,LOGO_A,LOGO_A,256,true);
    ring_ex(cx,cy,size*168/100,0,gfx_mix(LOGO_B,LOGO_A,140),gfx_mix(LOGO_B,LOGO_A,140),256,true);   /* cekirdek */
    int sx=cx+R*1119/1000, sy=cy-R*875/1000;
    ring_ex(sx,sy,size*150/100,0,LOGO_A,LOGO_A,60,true);                                        /* parilti */
    ring_ex(sx,sy,size*72/100,0,RGB(240,244,252),RGB(240,244,252),256,true);                   /* uydu */
}

int g_wall = 0;
void gfx_wallpaper_build(void){
    static const uint32_t pal_top[3]={RGB(10,13,24),RGB(8,22,30),RGB(20,22,28)}, pal_bot[3]={RGB(24,18,52),RGB(10,52,60),RGB(42,44,56)};
    static const uint32_t acc_a[3]={RGB(125,249,255),RGB(120,255,190),RGB(200,205,220)}, acc_b[3]={RGB(108,92,231),RGB(40,150,220),RGB(120,125,145)};
    int st=g_wall%3; uint32_t *save = tgt; tgt = wall;
    for(uint32_t y=0;y<H;y++){ uint32_t c = gfx_mix(pal_top[st],pal_bot[st],(int)(y*256/H));
        uint32_t *row = wall + (size_t)y*W; for(uint32_t x=0;x<W;x++) row[x]=c; }
    int cx = W*70/100, cy = H*45/100, s = H*70/100;
    ring_ex(cx,cy,s*8,s*16*10/100,acc_a[st],acc_b[st],22,false);
    ring_ex(cx,cy,(s*78*16)/100,24,RGB(230,234,245),RGB(230,234,245),20,false);
    ring_ex(cx,cy,s*8*14/10,16,acc_b[st],acc_b[st],18,false);
    tgt = save;
}
void gfx_wallpaper_style(int style){ g_wall=style; gfx_wallpaper_build(); }
/* Sahne onbellegi: pencere surukleme sirasinda yalnizca degisen bolgeyi geri yukleyip surukledigimiz pencereyi yeniden cizmek icin. */
static uint32_t *scene;
void gfx_scene_save(void){ if(!scene) scene=kmalloc((size_t)W*H*4); if(scene) memcpy(scene,bb,(size_t)W*H*4); }
void gfx_scene_restore(int x,int y,int w,int h){ if(!scene) return; if(x<0){ w+=x; x=0; } if(y<0){ h+=y; y=0; } if(x+w>(int)W) w=(int)W-x; if(y+h>(int)H) h=(int)H-y; if(w<=0||h<=0) return;
    for(int j=y;j<y+h;j++) memcpy(bb+(size_t)j*W+x,scene+(size_t)j*W+x,(size_t)w*4); }
void gfx_wallpaper_blit(void){ memcpy(bb,wall,(size_t)W*H*4); }

static const char *cur[19] = {
 "X           ","XX          ","X.X         ","X..X        ","X...X       ","X....X      ","X.....X     ",
 "X......X    ","X.......X   ","X........X  ","X.....XXXXX ","X..X..X     ","X.X X..X    ","XX  X..X    ",
 "X    X..X   ","     X..X   ","      X..X  ","      X..X  ","       XX   " };
void gfx_cursor(int x,int y){
    for(int j=0;j<19;j++) for(int i=0;i<12;i++){
        char c=cur[j][i]; if(c=='X') px(x+i,y+j,RGB(10,10,16)); else if(c=='.') px(x+i,y+j,RGB(245,247,252)); }
}
static int cur_x, cur_y; static uint32_t cur_save[19*12];
static void cur_hide(void){ if(!cur_vis) return; cur_vis=false;
    for(int j=0;j<19;j++) for(int i=0;i<12;i++){ int X=cur_x+i,Y=cur_y+j; if((unsigned)X<W&&(unsigned)Y<H) fbmem[(size_t)Y*P+X]=cur_save[j*12+i]; } }
static void cur_show(int x,int y){ cur_x=x; cur_y=y;
    for(int j=0;j<19;j++) for(int i=0;i<12;i++){ int X=x+i,Y=y+j; if((unsigned)X>=W||(unsigned)Y>=H) continue; uint32_t *p=&fbmem[(size_t)Y*P+X]; cur_save[j*12+i]=*p;
        char c=cur[j][i]; if(c=='X') *p=RGB(10,10,16); else if(c=='.') *p=RGB(245,247,252); }
    cur_vis=true; }
/* Imlec dogrudan ekran belegine cizilir (sahne yeniden cizilmeden anlik hareket eder). */
void gfx_cursor_move(int x,int y){ cur_hide(); cur_show(x,y); }

/* Parlak kure (pencere dugmeleri): taban renk, ust-sag vurgu, alt golge, kenarlar yumusak. */
void gfx_sphere(int cx,int cy,int r,uint32_t base){
    uint32_t top=gfx_mix(base,RGB(255,255,255),70), bot=gfx_mix(base,RGB(90,20,10),90);
    int hx=r*35/100, hy=-r*40/100, lim=r*55/100; if(lim<1) lim=1;
    for(int dy=-r-1;dy<=r+1;dy++) for(int dx=-r-1;dx<=r+1;dx++){
        int d=(int)isqrt64(((uint64_t)(dx*dx+dy*dy))<<8);            /* 1/16 piksel */
        int cov=r*16-d+8; if(cov<=0) continue; if(cov>16) cov=16; cov*=16; if(cov>255) cov=256;
        int t=(dy+r)*256/(2*r); if(t<0)t=0; if(t>256)t=256;
        uint32_t c=gfx_mix(top,bot,t);
        int ex=dx-hx, ey=dy-hy; int hd=(int)isqrt64((uint64_t)(ex*ex+ey*ey));
        if(hd<lim) c=gfx_mix(c,RGB(255,255,255),(lim-hd)*190/lim);
        pxa(cx+dx,cy+dy,c,cov);
    }
}
/* Yalniz bir dikdortgeni ekrana kopyalar (surukleme sirasinda yirtilmayi azaltir). */
void gfx_flip_rect(int x,int y,int w,int h){
    cur_hide();
    if(x<0){ w+=x; x=0; } if(y<0){ h+=y; y=0; } if(x+w>(int)W) w=(int)W-x; if(y+h>(int)H) h=(int)H-y; if(w<=0||h<=0) return;
    for(int j=y;j<y+h;j++) memcpy(fbmem+(size_t)j*P+x, bb+(size_t)j*W+x, (size_t)w*4);
}

/* Lucide simgesi: 64x64 alfa maskesi, 2x2 ornekleme ile yumusak olceklenir ve renklendirilir. */
void gfx_icon(int idx,int cx,int cy,int size,uint32_t col){
    if(idx<0||idx>=ICON_N||size<4) return; const unsigned char *m=icon_data[idx]; int x0=cx-size/2, y0=cy-size/2;
    for(int y=0;y<size;y++) for(int x=0;x<size;x++){ int acc=0;
        for(int sy=0;sy<2;sy++) for(int sx=0;sx<2;sx++){ int fx=((x*2+sx)*ICON_PX*16)/(size*2), fy=((y*2+sy)*ICON_PX*16)/(size*2); /* 1/16 piksel */
            int ix=fx>>4, iy=fy>>4, wx=fx&15, wy=fy&15; if(ix>ICON_PX-2) ix=ICON_PX-2; if(iy>ICON_PX-2) iy=ICON_PX-2;
            int a=m[iy*ICON_PX+ix]*(16-wx)*(16-wy)+m[iy*ICON_PX+ix+1]*wx*(16-wy)+m[(iy+1)*ICON_PX+ix]*(16-wx)*wy+m[(iy+1)*ICON_PX+ix+1]*wx*wy; acc+=a>>8; }
        int a=acc/4; if(a>0) pxa(x0+x,y0+y,col,a>=255?256:a); }
}
