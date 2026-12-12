#include "server.h"
#include "cache.h"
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
static void test_cache(void) {
    CacheStamp stamp = {{3, 1, 2, 3, 4, 5, 6}};
    const unsigned char bytes[] = {1, 0, 255};
    cache_clear();
    assert(cache_get("a", &stamp) == NULL);
    cache_put("a", &stamp, bytes, sizeof(bytes));
    cache_put("i", &stamp, bytes, sizeof(bytes)); /* Same hash bucket as a */
    cache_put("b", &stamp, bytes, sizeof(bytes));
    cache_put("c", &stamp, bytes, sizeof(bytes));
    const unsigned char *hit = cache_get("a", &stamp);
    assert(hit && memcmp(hit, bytes, sizeof(bytes)) == 0);
    cache_put("d", &stamp, bytes, sizeof(bytes));
    assert(cache_get("i", &stamp) == NULL); /* i is least recently used */
    assert(cache_get("a", &stamp) != NULL);
    assert(cache_get("b", &stamp) != NULL);
    assert(cache_get("c", &stamp) != NULL);
    assert(cache_get("d", &stamp) != NULL);
    CacheStamp changed = stamp;
    changed.value[3]++;
    assert(cache_get("a", &changed) == NULL);
    assert(cache_get("a", &stamp) == NULL); /* Stale entry was removed */
    cache_put("a", &changed, bytes, sizeof(bytes));
    cache_forget("a");
    assert(cache_get("a", &changed) == NULL);
    CacheStamp empty = {{0}};
    cache_put("empty", &empty, bytes, 0);
    assert(cache_get("empty", &empty) != NULL);
    CacheStamp large = {{CACHE_MAX_FILE + 1}};
    cache_put("large", &large, bytes, CACHE_MAX_FILE + 1);
    assert(cache_get("large", &large) == NULL);
    cache_clear();
    assert(cache_get("b", &stamp) == NULL);
    puts("PASS: LRU cache lookup, collision, binary data, eviction, invalidation and limits");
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

    test_cache();
    net_stop();
    return 0;
}
