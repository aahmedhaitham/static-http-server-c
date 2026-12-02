#include "server.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void path_case(const char *input, int result, const char *expected) {
    char path[PATH_MAX_LEN];
    assert(normalize_path(input, path) == result);
    if (expected) assert(strcmp(path, expected) == 0);
}
static void request_case(const char *input, int result, int head) {
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    assert(send_all(sockets[0], input, strlen(input)) == 0);
    shutdown(sockets[0], SHUT_WR);
    Request req;
    assert(http_read(sockets[1], &req) == result);
    assert(req.head == head);
    close(sockets[0]); close(sockets[1]);
}
int main(void) {
    path_case("/", 200, "index.html");
    path_case("/nested//a%20b.txt?q=1", 200, "nested/a b.txt");
    path_case("/../secret", 403, NULL);
    path_case("/%2e%2e%2fsecret", 403, NULL);
    path_case("/%252e%252e/secret", 403, NULL);
    path_case("/%00file", 403, NULL);
    path_case("/bad%2", 400, NULL);
    path_case("/a%5cb", 403, NULL);
    puts("PASS: 8 path normalization cases");

    request_case("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n", 200, 0);
    request_case("HEAD / HTTP/1.0\r\n\r\n", 200, 1);
    request_case("POST / HTTP/1.1\r\nHost: localhost\r\n\r\n", 405, 0);
    request_case("GET / HTTP/1.1\r\n\r\n", 400, 0);
    request_case("GET / HTTP/1.1\r\nHost: x\r\nHost: y\r\n\r\n", 400, 0);
    request_case("GET / HTTP/1.1\r\nHost: x\r\nContent-Length: 2\r\n\r\n", 400, 0);
    request_case("GET / HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n", 400, 0);
    request_case("GET / HTTP/2\r\n\r\n", 400, 0);
    request_case("GET / HTTP/1.0\r\n", 400, 0);
    puts("PASS: 9 request parser cases");

    struct stat st = {0}; st.st_size = 1;
    unsigned char a[] = "a", b[] = "b", c[] = "c", out[1];
    cache_init(2);
    cache_put("a", &st, a); cache_put("b", &st, b);
    assert(cache_get("a", &st, out) && out[0] == 'a'); // a becomes most recent.
    cache_put("c", &st, c); // b must be evicted.
    assert(!cache_get("b", &st, out));
    assert(cache_get("a", &st, out) && out[0] == 'a');
    assert(cache_get("c", &st, out) && out[0] == 'c');
    st.st_mtim.tv_nsec = 1;
    assert(!cache_get("a", &st, out)); // File changed: invalidate.
    size_t entries; uintmax_t hits, misses, evictions;
    cache_stats(&entries, &hits, &misses, &evictions);
    assert(entries == 1 && hits == 3 && misses == 2 && evictions == 1);
    cache_destroy();
    puts("PASS: LRU ordering, eviction, invalidation and counters");
    return 0;
}
