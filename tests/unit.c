#include "server.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void path_case(const char *input, int result, const char *expected) {
    char path[PATH_MAX_LEN];
    assert(normalize_path(input, path) == result);
    if (expected) assert(strcmp(path, expected) == 0);
}
static int make_pair(socket_t pair[2]) {
#ifdef _WIN32
    socket_t listener=socket(AF_INET,SOCK_STREAM,0);
    if(listener==BAD_SOCKET)return -1;
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    int len=sizeof(addr);
    if(bind(listener,(struct sockaddr *)&addr,sizeof(addr))<0 || listen(listener,1)<0 ||
        getsockname(listener,(struct sockaddr *)&addr,&len)<0){socket_close(listener);return -1;}
    pair[0]=socket(AF_INET,SOCK_STREAM,0);
    if(pair[0]==BAD_SOCKET || connect(pair[0],(struct sockaddr *)&addr,sizeof(addr))<0){
        if(pair[0]!=BAD_SOCKET)socket_close(pair[0]);
        socket_close(listener);return -1;
    }
    pair[1]=accept(listener,NULL,NULL);socket_close(listener);
    if(pair[1]==BAD_SOCKET){socket_close(pair[0]);return -1;}
    return 0;
#else
    return socketpair(AF_UNIX,SOCK_STREAM,0,pair);
#endif
}
static void request_case(const char *input, int result, int head) {
    socket_t sockets[2] = {BAD_SOCKET, BAD_SOCKET};
    assert(make_pair(sockets) == 0);
    assert(send_all(sockets[0], input, strlen(input)) == 0);
#ifdef _WIN32
    shutdown(sockets[0],SD_SEND);
#else
    shutdown(sockets[0],SHUT_WR);
#endif
    Request req;
    assert(http_read(sockets[1], &req) == result);
    assert(req.head == head);
    socket_close(sockets[0]); socket_close(sockets[1]);
}
int main(void) {
    assert(net_start()==0);
    path_case("/", 200, "index.html");
    path_case("/nested//a%20b.txt?q=1", 200, "nested/a b.txt");
    path_case("/../secret", 403, NULL);
    path_case("/%2e%2e%2fsecret", 403, NULL);
    path_case("/%252e%252e/secret", 403, NULL);
    path_case("/%00file", 403, NULL);
    path_case("/bad%2", 400, NULL);
    path_case("/a%5cb", 403, NULL);
#ifdef _WIN32
    path_case("/file.txt:stream",403,NULL);
    path_case("/NUL.txt",403,NULL);
    path_case("/name.",403,NULL);
    path_case("/name%20",403,NULL);
    puts("PASS: 12 path normalization cases");
#else
    puts("PASS: 8 path normalization cases");
#endif

    request_case("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n", 200, 0);
    request_case("HEAD / HTTP/1.0\r\n\r\n", 200, 1);
    request_case("POST / HTTP/1.1\r\nHost: localhost\r\n\r\n", 405, 0);
    request_case("GET / HTTP/1.1\r\n\r\n", 400, 0);
    request_case("GET / HTTP/1.1\r\nHost: x\r\nHost: y\r\n\r\n", 400, 0);
    request_case("GET / HTTP/1.1\r\nHost: x\r\nContent-Length: 2\r\n\r\n", 400, 0);
    request_case("GET / HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n", 400, 0);
    request_case("GET / HTTP/2\r\n\r\n", 400, 0);
    request_case("GET / HTTP/1.0\r\n", 400, 0);
    request_case("GET / HTTP/1.1\r\nhost: localhost\r\nContent-Length: 0\r\n\r\n", 200, 0);
    request_case("HEAD / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 1\r\n\r\n", 400, 1);
    puts("PASS: 11 request parser cases");

    net_stop();
    return 0;
}
