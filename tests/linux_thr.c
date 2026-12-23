/* thread + mutex + isim cozme + TCP soketi testi (musl) */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <netdb.h>
#include <sys/socket.h>
static pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER; static long sum;
static void *w(void *a){ for(int i=0;i<20000;i++){ pthread_mutex_lock(&m); sum++; pthread_mutex_unlock(&m); } return a; }
int main(void){
    for(int round=0;round<3;round++){ pthread_t t[4]; for(long i=0;i<4;i++) if(pthread_create(&t[i],0,w,(void*)i)){ printf("create failed\n"); return 1; }
        for(long i=0;i<4;i++){ void *r; pthread_join(t[i],&r); if((long)r!=i) return 2; } }
    printf("threads sum=%ld\n",sum); if(sum!=240000) return 3;
    struct addrinfo h={0},*ai; h.ai_family=AF_INET; h.ai_socktype=SOCK_STREAM; if(getaddrinfo("10.0.2.2","8765",&h,&ai)) return 4;
    int s=socket(AF_INET,SOCK_STREAM,0); if(s<0||connect(s,ai->ai_addr,ai->ai_addrlen)) return 5;
    const char *q="GET /hello.txt HTTP/1.0\r\n\r\n"; if(send(s,q,strlen(q),0)<0) return 6;
    char b[1024]; int n,tot=0; while(tot<1023&&(n=recv(s,b+tot,1023-tot,0))>0) tot+=n; b[tot]=0; close(s);
    printf("%s\n",strstr(b,"net-ok")?"socket ok":"socket bad"); return strstr(b,"net-ok")?9:7; }
