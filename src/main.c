#include "server.h"
#include <stdio.h>
#include <stdlib.h>

file_t root_fd = BAD_FILE;
int cache_enabled = 1;
static long number(const char *s,long low,long high){
    char *end;errno=0;long n=strtol(s,&end,10);
    return errno||!*s||*end||n<low||n>high?-1:n;
}
static void usage(const char *prog){
    fprintf(stderr,"Usage: %s [port 1024-65535] [document root] [threads 1-32] [cache entries 0-256]\n",prog);
}
int main(int argc,char **argv){
    long port=argc>1?number(argv[1],1024,65535):8080;
    const char *root=argc>2?argv[2]:"www";
    long threads=argc>3?number(argv[3],1,32):4;
    long capacity=argc>4?number(argv[4],0,256):16;
    if(argc>5||port<0||threads<0||capacity<0){usage(argv[0]);return 1;}
    root_fd=open_root(root);
    if(root_fd==BAD_FILE){fprintf(stderr,"Could not open document root: %s\n",root);return 1;}
    if(net_start()!=0){fprintf(stderr,"Could not initialize networking\n");file_close(root_fd);return 1;}
    socket_t listener=socket(AF_INET,SOCK_STREAM,0);
    if(listener==BAD_SOCKET){print_net_error("socket");file_close(root_fd);net_stop();return 1;}
    int result=1;
    if(set_reuse(listener)!=0){print_net_error("setsockopt");goto cleanup;}
    struct sockaddr_in address={0};
    address.sin_family=AF_INET;address.sin_port=htons((uint16_t)port);
    address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(bind(listener,(struct sockaddr *)&address,sizeof(address))<0 || listen(listener,128)<0){print_net_error("bind/listen");goto cleanup;}
    if(set_stop_handler()<0){fprintf(stderr,"Could not register shutdown handler\n");goto cleanup;}
    cache_enabled=capacity>0;cache_init((size_t)capacity);
    if(pool_start((unsigned)threads,serve_client)<0){fprintf(stderr,"Could not start worker pool\n");goto cleanup;}
    printf("Listening on http://127.0.0.1:%ld | root=%s | workers=%ld | cache=%ld\n",port,root,threads,capacity);
    fflush(stdout);
    result=0;
    while(!should_stop()){
        int ready=wait_listener(listener);
        if(ready<0 && net_interrupted())continue;
        if(ready<0){print_net_error("listener wait");result=1;break;}
        if(!ready)continue;
        socket_t fd=accept(listener,NULL,NULL);
        if(fd==BAD_SOCKET && net_interrupted())continue;
        if(fd==BAD_SOCKET){print_net_error("accept");result=1;break;}
        if(set_socket_timeout(fd)!=0){print_net_error("client timeout");socket_close(fd);continue;}
        if(pool_submit(fd)<0){http_error(fd,503,0);socket_close(fd);}
    }
    socket_close(listener);listener=BAD_SOCKET;
    pool_stop();cache_destroy();
cleanup:
    if(listener!=BAD_SOCKET)socket_close(listener);
    file_close(root_fd);net_stop();
    puts("Server stopped.");return result;
}
