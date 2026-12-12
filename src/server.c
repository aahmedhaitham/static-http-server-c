#include "server.h"
#include "cache.h"
#include <stdio.h>
#include <inttypes.h>

static int serve_file(socket_t client, const char *path, int head) {
    FileInfo st;
    int status;
    file_t file = open_static(root_fd, path, &st, &status);
    if (file == BAD_FILE) { cache_forget(path); return status; }
    if (st.st_size < 0) { file_close(file); return 500; }
    uintmax_t length = (uintmax_t)st.st_size;
    const char *type = mime_type(path);
    if (head) {
        http_send_header(client, 200, type, length);
    } else {
        CacheStamp before, after;
        if (length <= CACHE_MAX_FILE && cache_file_stamp(file, &before) == 0 &&
            before.value[0] == length) {
            const unsigned char *cached = cache_get(path, &before);
            if (cached) {
                fprintf(stderr, "[cache] HIT %s\n", path);
                if (http_send_header(client, 200, type, length) == 0)
                    send_all(client, cached, (size_t)length);
                file_close(file);
                return 200;
            }
            fprintf(stderr, "[cache] MISS %s\n", path);
            unsigned char data[CACHE_MAX_FILE];
            size_t used = 0;
            while (used < (size_t)length) {
                ptrdiff_t n = file_read(file, data + used, (size_t)length - used);
                if (n < 0 && file_interrupted()) continue;
                if (n <= 0) { file_close(file); return 500; }
                used += (size_t)n;
            }
            /* Do not cache a file that changed while we were reading it. */
            if (cache_file_stamp(file, &after) == 0 && cache_same_stamp(&before, &after))
                cache_put(path, &before, data, used);
            if (http_send_header(client, 200, type, length) == 0)
                send_all(client, data, used);
            file_close(file);
            return 200;
        }
        cache_forget(path);
        fprintf(stderr, "[cache] BYPASS %s\n", path);
        // Stream files in chunks instead of allocating the entire file.
        unsigned char buf[16384];
        if (http_send_header(client, 200, type, length) == 0) {
            uintmax_t remaining = length;
            while (remaining) {
                size_t chunk = remaining < sizeof(buf) ? (size_t)remaining : sizeof(buf);
                ptrdiff_t n = file_read(file, buf, chunk);
                if (n < 0 && file_interrupted()) continue;
                if (n <= 0 || send_all(client, buf, (size_t)n) < 0) break;
                remaining -= (uintmax_t)n;
            }
        }
    }
    file_close(file);
    return 200;
}

void serve_client(socket_t fd) {
    Request req;
    int status = http_read(fd, &req);
    if (status < 0) return;
    const int parsed = status == 200;
    char path[PATH_MAX_LEN];
    if (status == 200) {
        status = normalize_path(req.target, path);
        if (status == 200) {
            status = serve_file(fd, path, req.head);
        }
    }
    if (status != 200) http_error(fd, status, req.head);
    // Log response selected, not proof that the client received all bytes.
    fprintf(stderr, "[%s] %d %s\n",
            parsed ? (req.head ? "HEAD" : "GET") : "request", status, reason(status));
}
