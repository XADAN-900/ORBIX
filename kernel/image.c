#include "orbix.h"
/* Image Viewer: BMP (24/32 bit, kendi kodumuz) + PNG/JPEG/TGA/BMP-diger (stb_image, kamu malı, kernel/stb_glue.c). */
uint8_t *orb_decode_image(const uint8_t *d,int n,int *w,int *h); const char *orb_decode_error(void); void kfree(void *p);
static uint8_t *dec;
static int img_node=-1, iw, ih, ioff, ibpp, irow; static bool itop;
bool image_load(const char *path,int cwd,char *err,int ecap){
    int n=fs_lookup(path,cwd); fsnode_t *f=fs_node(n); if(!f||f->dir){ ksnprintf(err,ecap,"no such file"); return false; }
    const uint8_t *d=f->data; bool plain=f->size>=54&&d[0]=='B'&&d[1]=='M'&&(*(uint16_t*)(d+28)==24||*(uint16_t*)(d+28)==32)&&*(uint32_t*)(d+30)==0;
    if(!plain){ int w,h; uint8_t *p=orb_decode_image(d,(int)f->size,&w,&h); if(!p){ ksnprintf(err,ecap,"cannot decode image (%s)",orb_decode_error()); return false; }
        if(w>8192||h>8192){ kfree(p); ksnprintf(err,ecap,"image too large"); return false; } if(dec) kfree(dec); dec=p; img_node=n; iw=w; ih=h; kprintf("[image] %s %dx%d (decoded by stb_image)\n",f->name,w,h); return true; }
    if(dec){ kfree(dec); dec=0; }
    uint32_t off=*(uint32_t*)(d+10); int32_t w=*(int32_t*)(d+18), h=*(int32_t*)(d+22); uint16_t bpp=*(uint16_t*)(d+28); uint32_t comp=*(uint32_t*)(d+30);
    if((bpp!=24&&bpp!=32)||comp!=0||w<=0||w>4096||h==0){ ksnprintf(err,ecap,"unsupported BMP (need uncompressed 24/32 bit)"); return false; }
    bool top=h<0; int ah=h<0?-h:h; int row=((w*bpp/8)+3)&~3; if(off+(size_t)row*ah>f->size){ ksnprintf(err,ecap,"truncated BMP"); return false; }
    img_node=n; iw=w; ih=ah; ioff=off; ibpp=bpp; irow=row; itop=top; kprintf("[image] %s %dx%d\n",f->name,w,ah); return true; }
bool image_loaded(void){ return fs_node(img_node)!=0; }
static inline void ipx(const fsnode_t *f,int x,int y,int *r,int *g,int *b){
    if(x<0)x=0; if(x>=iw)x=iw-1; if(y<0)y=0; if(y>=ih)y=ih-1;
    if(dec){ const uint8_t *q=dec+((size_t)y*iw+x)*3; *r=q[0]; *g=q[1]; *b=q[2]; return; }
    int sy=itop?y:(ih-1-y); const uint8_t *p=f->data+ioff+(size_t)sy*irow+x*(ibpp/8); *r=p[2]; *g=p[1]; *b=p[0]; }
/* Bilinear (yumusak) olcekleme: pencereye sigdirir, piksel bloklari olusmaz. */
void image_draw(int x,int y,int mw,int mh){
    fsnode_t *f=fs_node(img_node); if(!f){ gfx_text(x,y,"No image loaded. Terminal: image view <file.png|jpg|bmp>",0x8890AA,1); return; }
    int dw=iw, dh=ih; int sc=0; /* sc: 16.16 */
    { long sx=((long)mw<<16)/iw, sy=((long)mh<<16)/ih; sc=(int)(sx<sy?sx:sy); if(sc>(8<<16)) sc=8<<16; dw=(int)(((long)iw*sc)>>16); dh=(int)(((long)ih*sc)>>16); if(dw<1)dw=1; if(dh<1)dh=1; }
    uint32_t *fb=gfx_target(); int W=gfx_w(), H=gfx_h(); int bx=x+(mw-dw)/2, by=y+(mh-dh)/2;
    long stx=((long)(iw-1)<<16)/(dw>1?dw-1:1), sty=((long)(ih-1)<<16)/(dh>1?dh-1:1);
    for(int py=0;py<dh;py++){ int Y=by+py; if(Y<0||Y>=H) continue; long fy=sty*py; int y0=(int)(fy>>16), wy=(int)((fy>>8)&255);
        for(int px=0;px<dw;px++){ int X=bx+px; if(X<0||X>=W) continue; long fx=stx*px; int x0=(int)(fx>>16), wx=(int)((fx>>8)&255);
            int r00,g00,b00,r10,g10,b10,r01,g01,b01,r11,g11,b11;
            ipx(f,x0,y0,&r00,&g00,&b00); ipx(f,x0+1,y0,&r10,&g10,&b10); ipx(f,x0,y0+1,&r01,&g01,&b01); ipx(f,x0+1,y0+1,&r11,&g11,&b11);
            int rt=r00*(256-wx)+r10*wx, rb=r01*(256-wx)+r11*wx, gt=g00*(256-wx)+g10*wx, gb=g01*(256-wx)+g11*wx, bt=b00*(256-wx)+b10*wx, bb=b01*(256-wx)+b11*wx;
            int r=(rt*(256-wy)+rb*wy)>>16, g=(gt*(256-wy)+gb*wy)>>16, bl=(bt*(256-wy)+bb*wy)>>16;
            fb[(size_t)Y*W+X]=((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)bl; } } }
/* demo: 256x256 yumusak renkli BMP */
int image_make_demo(const char *path,int cwd){ static uint8_t b[54+256*256*3]; memset(b,0,sizeof b); b[0]='B'; b[1]='M'; *(uint32_t*)(b+2)=sizeof b; *(uint32_t*)(b+10)=54; *(uint32_t*)(b+14)=40; *(int32_t*)(b+18)=256; *(int32_t*)(b+22)=256; *(uint16_t*)(b+26)=1; *(uint16_t*)(b+28)=24;
    for(int y=0;y<256;y++) for(int x=0;x<256;x++){ uint8_t *p=b+54+(y*256+x)*3; int dx=x-128,dy=y-128; int d=dx*dx+dy*dy; int rr=(int)(0); (void)rr;
        int r=40+x/2, g=30+y/3, bl=200-y/2;
        /* yumusak halka: 90..100 yaricap, kenarlar 6 px'de solar */
        int dd=0; { int lo=0,hi=200; while(lo<hi){ int m=(lo+hi+1)/2; if(m*m<=d) lo=m; else hi=m-1; } dd=lo; }
        int e=dd<90?90-dd:(dd>100?dd-100:0); int a=e>=6?0:(6-e)*42; /* 0..252 */
        r=(r*(255-a)+250*a)/255; g=(g*(255-a)+225*a)/255; bl=(bl*(255-a)+130*a)/255;
        p[0]=bl; p[1]=g; p[2]=r; }
    int n=fs_lookup(path,cwd); if(n<0) n=fs_create(path,cwd,false); if(n<0) return -1; return fs_write(n,b,sizeof b,false); }
