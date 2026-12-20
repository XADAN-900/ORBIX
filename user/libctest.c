/* Ring 3 program using the real libc subset (musl string/stdlib/ctype + mpaland printf). */
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "../third_party/printf/printf.h"
extern long orb_sc(long,long,long,long);
static int cmp(const void *a,const void *b){ return *(const int*)a-*(const int*)b; }
int main(void){
    int v[8]={42,7,19,3,88,1,56,23}; qsort(v,8,sizeof v[0],cmp);
    printf("libc test (musl + printf)\nqsort: "); for(int i=0;i<8;i++) printf("%d ",v[i]); printf("\n");
    char buf[64]; snprintf(buf,sizeof buf,"%s-%05d-%x-%c",strstr("find the needle here","needle"),atoi("  1234"),0xBEEF,toupper('q')); printf("fmt: %s\n",buf); orb_sc(6,(long)"/home/libc.txt",(long)buf,strlen(buf));
    char *p=malloc(100); strcpy(p,"heap ok"); char *q=realloc(p,5000); printf("malloc/realloc: %s (len %u)\n",q,(unsigned)strlen(q)); free(q);
    printf("strcmp(a,b)=%d memcmp ok=%d\n",strcmp("a","b")<0,!memcmp("xyz","xyz",3)); return 0; }
__attribute__((naked)) void _start(void){ __asm__ volatile("and $-16,%rsp\n call main\n mov %eax,%edi\n mov $2,%eax\n int $0x80\n 1: jmp 1b"); }
