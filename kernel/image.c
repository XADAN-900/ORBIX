#include "orbix.h"
/* Image Viewer: yalniz sikistirilmamis BMP (24/32 bit). PNG/JPEG yok. */
static int img_node=-1, iw, ih, ioff, ibpp, irow; static bool itop;
bool image_load(const char *path,int cwd,char *err,int ecap){
    int n=fs_lookup(path,cwd); fsnode_t *f=fs_node(n); if(!f||f->dir){ ksnprintf(err,ecap,"no such file"); return false; }
    const uint8_t *d=f->data; if(f->size<54||d[0]!='B'||d[1]!='M'){ ksnprintf(err,ecap,"not a BMP file (only BMP is supported)"); return false; }
    uint32_t off=*(uint32_t*)(d+10); int32_t w=*(int32_t*)(d+18), h=*(int32_t*)(d+22); uint16_t bpp=*(uint16_t*)(d+28); uint32_t comp=*(uint32_t*)(d+30);
    if((bpp!=24&&bpp!=32)||comp!=0||w<=0||w>4096||h==0){ ksnprintf(err,ecap,"unsupported BMP (need uncompressed 24/32 bit)"); return false; }
    bool top=h<0; int ah=h<0?-h:h; int row=((w*bpp/8)+3)&~3; if(off+(size_t)row*ah>f->size){ ksnprintf(err,ecap,"truncated BMP"); return false; }
    img_node=n; iw=w; ih=ah; ioff=off; ibpp=bpp; irow=row; itop=top; kprintf("[image] %s %dx%d\n",f->name,w,ah); return true; }
void image_draw(int x,int y,int mw,int mh){
    fsnode_t *f=fs_node(img_node); if(!f){ gfx_text(x,y,"No image loaded. In the terminal: image view <file.bmp>  (or: image demo)",0x8890AA,1); return; }
    int s=1; while(iw*(s+1)<=mw&&ih*(s+1)<=mh) s++; int dw=iw, dh=ih; uint32_t *fb=gfx_target(); int W=gfx_w(), H=gfx_h(); int bx=x+(mw-iw*s)/2, by=y+(mh-ih*s)/2; if(iw>mw||ih>mh){ s=1; }
    int stepx = iw>mw ? (iw+mw-1)/mw : 1, stepy = ih>mh ? (ih+mh-1)/mh : 1; (void)dw;(void)dh;
    for(int py=0;py<ih;py+=stepy){ int sy=itop?py:(ih-1-py); const uint8_t *r=f->data+ioff+(size_t)sy*irow;
        for(int px=0;px<iw;px+=stepx){ const uint8_t *p=r+px*(ibpp/8); uint32_t c=(p[2]<<16)|(p[1]<<8)|p[0];
            int ox=bx+(px/stepx)*s, oy=by+(py/stepy)*s; for(int yy=0;yy<s;yy++) for(int xx=0;xx<s;xx++){ int X=ox+xx,Y=oy+yy; if(X>=0&&X<W&&Y>=0&&Y<H) fb[(size_t)Y*W+X]=c; } } } }
/* demo: 64x64 BMP olusturur */
int image_make_demo(const char *path,int cwd){ static uint8_t b[54+64*64*3]; memset(b,0,sizeof b); b[0]='B'; b[1]='M'; *(uint32_t*)(b+2)=sizeof b; *(uint32_t*)(b+10)=54; *(uint32_t*)(b+14)=40; *(int32_t*)(b+18)=64; *(int32_t*)(b+22)=64; *(uint16_t*)(b+26)=1; *(uint16_t*)(b+28)=24;
    for(int y=0;y<64;y++) for(int x=0;x<64;x++){ uint8_t *p=b+54+(y*64+x)*3; int dx=x-32,dy=y-32; int r2=dx*dx+dy*dy; bool ring=r2>300&&r2<700; p[0]=ring?240:60+x*2; p[1]=ring?220:40+y; p[2]=ring?120:180-y; }
    int n=fs_lookup(path,cwd); if(n<0) n=fs_create(path,cwd,false); if(n<0) return -1; return fs_write(n,b,sizeof b,false); }
