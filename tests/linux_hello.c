/* Linux uyumluluk testi: siradan bir statik Linux programi (musl/glibc). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/utsname.h>
int main(int argc,char **argv){
    struct utsname u; uname(&u); printf("linux-hello: argc=%d system=%s uid=%d\n",argc,u.sysname,(int)getuid());
    char *big=malloc(2<<20); memset(big,7,2<<20); double d=0; for(int i=1;i<=1000;i++) d+=1.0/i;
    printf("malloc ok %d, float %.3f\n",big[12345],d);
    FILE *f=fopen("lx.txt","w"); if(!f){ printf("fopen failed\n"); return 1; } fprintf(f,"written by linux\n"); fclose(f);
    char l[64]={0}; f=fopen("lx.txt","r"); if(f&&fgets(l,sizeof l,f)) printf("read back: %s",l);
    DIR *dir=opendir("/"); int n=0; while(dir&&readdir(dir)) n++; printf("root entries: %d\n",n);
    return argc>1?atoi(argv[1]):0; }
