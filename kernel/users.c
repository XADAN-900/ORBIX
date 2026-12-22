#include "orbix.h"
#include "bearssl_hash.h"
/* Kullanici hesaplari. uid 0 = root. Kayit: /home/.users  "ad:uid:tuz:ozet" (tuzlu, 20000 tur SHA-256; parolasiz hesapta ozet "-").
   Yazma izni: root her yere; diger kullanici yalnizca /home/<ad> ve /tmp altina. Okuma kisitlamasi YOK. */
#define NU 16
typedef struct { char name[24]; int uid; char salt[17], hash[65]; } usr_t;
static usr_t U[NU]; static int nu, cur_uid; static bool loaded;
#define DB "/home/.users"

static void hashpw(const char *salt,const char *pw,char out[65]){
    br_sha256_context c; uint8_t d[32]; br_sha256_init(&c); br_sha256_update(&c,salt,strlen(salt)); br_sha256_update(&c,pw,strlen(pw)); br_sha256_out(&c,d);
    for(int i=0;i<20000;i++){ br_sha256_init(&c); br_sha256_update(&c,d,32); br_sha256_update(&c,salt,16); br_sha256_update(&c,pw,strlen(pw)); br_sha256_out(&c,d); }
    for(int i=0;i<32;i++){ out[i*2]="0123456789abcdef"[d[i]>>4]; out[i*2+1]="0123456789abcdef"[d[i]&15]; } out[64]=0; }
static void load_db(void){
    if(loaded) return; loaded=true; nu=0; int n=fs_lookup(DB,0);
    if(n>=0){ fsnode_t *f=fs_node(n); const char *p=(const char*)f->data, *end=p+f->size;
        while(p&&p<end&&nu<NU){ char fld[4][72]; int k=0; size_t j=0; memset(fld,0,sizeof fld);
            for(;p<end&&*p!='\n';p++){ if(*p==':'){ if(k<3){ k++; j=0; } } else if(j<71) fld[k][j++]=*p; } p++;
            if(k!=3||!fld[0][0]) continue; usr_t *u=&U[nu++]; strncpy(u->name,fld[0],23); u->name[23]=0; u->uid=0; for(char *q=fld[1];*q>='0'&&*q<='9';q++) u->uid=u->uid*10+*q-'0'; strncpy(u->salt,fld[2],16); u->salt[16]=0; strncpy(u->hash,fld[3],64); u->hash[64]=0; } }
    if(!nu){ memset(&U[0],0,sizeof U[0]); strcpy(U[0].name,"root"); strcpy(U[0].salt,"-"); strcpy(U[0].hash,"-"); nu=1; }
    for(int i=0;i<nu;i++) if(U[i].uid){ char h[48]; ksnprintf(h,sizeof h,"/home/%s",U[i].name); if(fs_lookup(h,0)<0) fs_create(h,0,true); }   /* yeniden baslatmadan sonra ev dizini */
}
static int save_db(void){
    static char b[NU*128]; size_t o=0; for(int i=0;i<nu;i++){ ksnprintf(b+o,sizeof b-o,"%s:%d:%s:%s\n",U[i].name,U[i].uid,U[i].salt,U[i].hash); o+=strlen(b+o); }
    int n=fs_lookup(DB,0); if(n<0) n=fs_create(DB,0,false); return n<0?-1:fs_write(n,b,o,false); }
static usr_t *find(const char *n){ load_db(); for(int i=0;i<nu;i++) if(!strcmp(U[i].name,n)) return &U[i]; return 0; }
static usr_t *by_uid(int id){ load_db(); for(int i=0;i<nu;i++) if(U[i].uid==id) return &U[i]; return 0; }

int users_current(void){ int p=user_proc_uid(); return p>=0?p:cur_uid; }
const char *users_name(int uid){ usr_t *u=by_uid(uid); return u?u->name:"?"; }
int users_list(int i,const char **name,int *uid,bool *pw){ load_db(); if(i<0||i>=nu) return -1; *name=U[i].name; *uid=U[i].uid; *pw=U[i].hash[0]!='-'; return 0; }
bool users_exists(const char *n){ return find(n)!=0; }
bool users_has_pw(const char *n){ usr_t *u=find(n); return u&&u->hash[0]!='-'; }
bool users_check(const char *n,const char *pw){ usr_t *u=find(n); if(!u) return false; if(u->hash[0]=='-') return true; char h[65]; hashpw(u->salt,pw,h); return !strcmp(h,u->hash); }
int users_add(const char *n){
    load_db(); size_t l=strlen(n); if(!l||l>16) return -1; for(size_t i=0;i<l;i++) if(!((n[i]>='a'&&n[i]<='z')||(i&&((n[i]>='0'&&n[i]<='9')||n[i]=='_'||n[i]=='-')))) return -1;
    if(find(n)) return -2; if(nu>=NU) return -3; int id=1000; while(by_uid(id)) id++;
    char p[48]; ksnprintf(p,sizeof p,"/home/%s",n); if(fs_lookup(p,0)<0&&fs_create(p,0,true)<0) return -4;
    usr_t *u=&U[nu++]; memset(u,0,sizeof *u); strcpy(u->name,n); u->uid=id; strcpy(u->salt,"-"); strcpy(u->hash,"-"); return save_db()?-4:0; }
int users_del(const char *n){ usr_t *u=find(n); if(!u||!u->uid) return -1; if(u->uid==cur_uid) return -2; int i=(int)(u-U); memmove(&U[i],&U[i+1],(size_t)(nu-i-1)*sizeof *U); nu--; return save_db(); }
int users_set_pw(const char *n,const char *pw){ usr_t *u=find(n); if(!u) return -1;
    if(!pw[0]){ strcpy(u->salt,"-"); strcpy(u->hash,"-"); } else { uint64_t r=rdtsc()*0x9E3779B97F4A7C15ull^timer_ticks(); for(int i=0;i<16;i++) u->salt[i]="0123456789abcdef"[(r>>(i*4))&15]; u->salt[16]=0; hashpw(u->salt,pw,u->hash); } return save_db(); }
void users_switch(const char *n){ usr_t *u=find(n); if(u) cur_uid=u->uid; }

/* dugum (dizin ya da dosya) mevcut kullanici icin yazilabilir mi? */
bool users_can_write(int node){
    int id=users_current(); if(!id) return true; usr_t *u=by_uid(id); if(!u) return false;
    char p[160], home[48]; fs_path(node,p,sizeof p); ksnprintf(home,sizeof home,"/home/%s",u->name); size_t l=strlen(home);
    if(!strncmp(p,home,l)&&(p[l]==0||p[l]=='/')) return true;
    return !strncmp(p,"/tmp",4)&&(p[4]==0||p[4]=='/'); }
