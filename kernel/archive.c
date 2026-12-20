#include "orbix.h"
/* ustar (.tar) okuma/yazma + yerel paket yoneticisi (OPM). Sikistirma yok. Paketler yalniz veri dosyalari tasir (userspace olmadigi icin calistirilamaz). */
static void put_oct(char *p,int w,uint64_t v){ for(int i=w-2;i>=0;i--){ p[i]='0'+(v&7); v>>=3; } p[w-1]=0; }
static uint64_t oct(const char *p,int n){ uint64_t v=0; for(int i=0;i<n&&p[i]>='0'&&p[i]<='7';i++) v=v*8+(p[i]-'0'); return v; }
static bool safe(const char *n){ if(n[0]=='/'||!n[0]) return false; for(const char *p=n;*p;p++) if(p[0]=='.'&&p[1]=='.'&&(p==n||p[-1]=='/')&&(p[2]==0||p[2]=='/')) return false; return true; }
/* cb: name,size,isdir,data */
int tar_walk(const uint8_t *d,size_t n,int (*cb)(const char*,size_t,bool,const uint8_t*,void*),void *u){
    size_t off=0; int cnt=0;
    while(off+512<=n){ const uint8_t *h=d+off; bool z=true; for(int i=0;i<512;i++) if(h[i]){ z=false; break; } if(z) break;
        char name[101]; memcpy(name,h,100); name[100]=0; size_t sz=oct((const char*)h+124,12); char type=h[156];
        char pre[156]; memcpy(pre,h+345,155); pre[155]=0; char full[260]; if(pre[0]) ksnprintf(full,sizeof full,"%s/%s",pre,name); else strcpy(full,name);
        size_t L=strlen(full); bool dir=(type=='5')||(L&&full[L-1]=='/'); if(L&&full[L-1]=='/') full[L-1]=0;
        if(off+512+sz>n) return -1;
        if(type=='0'||type==0||type=='5'){ if(cb(full,sz,dir,d+off+512,u)) return -2; cnt++; }
        off+=512+((sz+511)&~511ull); }
    return cnt; }
static int mk_parents(const char *path,int cwd){ char t[200]; strncpy(t,path,199); t[199]=0;
    for(char *p=t;*p;p++) if(*p=='/'){ *p=0; if(fs_lookup(t,cwd)<0&&fs_create(t,cwd,true)<0) return -1; *p='/'; } return 0; }
typedef struct { char dest[96]; int cwd; int files; } xctx_t;
static int x_cb(const char *name,size_t sz,bool dir,const uint8_t *data,void *u){ xctx_t *x=u; if(!safe(name)) return 1;
    char p[200]; if(x->dest[0]) ksnprintf(p,sizeof p,"%s/%s",x->dest,name); else strcpy(p,name);
    if(mk_parents(p,x->cwd)) return 1; if(dir){ if(fs_lookup(p,x->cwd)<0&&fs_create(p,x->cwd,true)<0) return 1; return 0; }
    int nd=fs_lookup(p,x->cwd); if(nd<0) nd=fs_create(p,x->cwd,false); if(nd<0||fs_write(nd,data,sz,false)<0) return 1; x->files++; return 0; }
int tar_extract(const uint8_t *d,size_t n,const char *dest,int cwd){ xctx_t x; memset(&x,0,sizeof x); strncpy(x.dest,dest?dest:"",95); x.cwd=cwd;
    if(x.dest[0]&&fs_lookup(x.dest,cwd)<0&&fs_create(x.dest,cwd,true)<0) return -3; int r=tar_walk(d,n,x_cb,&x); return r<0?r:x.files; }
/* tar olustur: files = ramfs dugum numaralari, names = arsiv ici adlar. Donus: kmalloc'lu tampon (cagiran kfree eder) */
uint8_t *tar_create(int nfiles,const int *nodes,const char **names,size_t *outn){
    size_t tot=1024; for(int i=0;i<nfiles;i++) tot+=512+((fs_node(nodes[i])->size+511)&~511ull); uint8_t *b=kzalloc(tot); if(!b) return 0; size_t off=0;
    for(int i=0;i<nfiles;i++){ fsnode_t *f=fs_node(nodes[i]); uint8_t *h=b+off; strncpy((char*)h,names[i],99); put_oct((char*)h+100,8,0644); put_oct((char*)h+108,8,0); put_oct((char*)h+116,8,0);
        put_oct((char*)h+124,12,f->size); put_oct((char*)h+136,12,0); h[156]='0'; memcpy(h+257,"ustar",6); h[263]='0'; h[264]='0';
        memset(h+148,' ',8); uint32_t s=0; for(int k=0;k<512;k++) s+=h[k]; put_oct((char*)h+148,7,s); h[155]=' ';
        if(f->size) memcpy(b+off+512,f->data,f->size); off+=512+((f->size+511)&~511ull); }
    *outn=off+1024; return b; }
/* ---------- OPM ---------- */
static int pkg_dir(void){ int p=fs_lookup("/pkg",0); if(p<0) p=fs_create("/pkg",0,true); return p; }
static bool manifest_get(int dir,const char *key,char *out,int cap){ int m=-1; int kids[32]; int n=fs_children(dir,kids,32); for(int i=0;i<n;i++){ fsnode_t *f=fs_node(kids[i]); if(f&&!f->dir&&!strcasecmp(f->name,"PACKAGE")){ m=kids[i]; break; } }
    if(m<0) return false; fsnode_t *f=fs_node(m); size_t kl=strlen(key); for(size_t i=0;i<f->size;){ size_t e=i; while(e<f->size&&f->data[e]!='\n'&&f->data[e]!=' ') e++;
        if(e-i>kl&&!memcmp(f->data+i,key,kl)&&f->data[i+kl]=='='){ size_t l=e-i-kl-1; if((int)l>=cap) l=cap-1; memcpy(out,f->data+i+kl+1,l); out[l]=0; return true; } i=e+1; } return false; }
typedef struct { bool ok; char name[32]; } mctx_t;
static int m_cb(const char *name,size_t sz,bool dir,const uint8_t *d,void *u){ mctx_t *c=u; if(!dir&&!strcasecmp(name,"PACKAGE")){ size_t i=0; while(i<sz){ size_t e=i; while(e<sz&&d[e]!='\n'&&d[e]!=' ') e++;
        if(e-i>5&&!memcmp(d+i,"name=",5)){ size_t l=e-i-5; if(l>31) l=31; memcpy(c->name,d+i+5,l); c->name[l]=0; c->ok=true; } i=e+1; } } return 0; }
int opm_install(const uint8_t *d,size_t n,char *name_out){ mctx_t c; memset(&c,0,sizeof c); if(tar_walk(d,n,m_cb,&c)<0) return -1; if(!c.ok||!c.name[0]) return -2;
    for(const char *p=c.name;*p;p++) if(!((*p>='a'&&*p<='z')||(*p>='0'&&*p<='9')||*p=='-'||*p=='_')) return -3;
    int pd=pkg_dir(); if(pd<0) return -4; char dest[64]; ksnprintf(dest,sizeof dest,"/pkg/%s",c.name); if(fs_lookup(dest,0)>=0) return -5;
    int r=tar_extract(d,n,dest,0); if(r<0) return -4; strcpy(name_out,c.name); kprintf("[opm] installed %s (%d files)\n",c.name,r); return r; }
static void rm_rec(int n){ int k[64]; int c=fs_children(n,k,64); for(int i=0;i<c;i++){ fsnode_t *f=fs_node(k[i]); if(f&&f->dir) rm_rec(k[i]); else fs_remove(k[i]); } fs_remove(n); }
int opm_remove(const char *name){ char p[64]; ksnprintf(p,sizeof p,"/pkg/%s",name); int n=fs_lookup(p,0); if(n<=0) return -1; rm_rec(n); kprintf("[opm] removed %s\n",name); return 0; }
int opm_list(int idx,char *name,char *ver,char *desc){ int pd=fs_lookup("/pkg",0); if(pd<0) return 0; int k[64]; int c=fs_children(pd,k,64); if(idx>=c) return 0; fsnode_t *f=fs_node(k[idx]); strncpy(name,f->name,31); name[31]=0;
    ver[0]=0; desc[0]=0; manifest_get(k[idx],"version",ver,16); manifest_get(k[idx],"description",desc,48); return 1; }
