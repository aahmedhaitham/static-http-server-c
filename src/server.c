#include "server.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <inttypes.h>

static atomic_uint_fast64_t requests = 0;

static void dashboard(socket_t fd, int head) {
    size_t entries;
    uintmax_t hits, misses, evictions;
    cache_stats(&entries, &hits, &misses, &evictions);
    char body[1600];
    int n = snprintf(body, sizeof(body),
        "<!doctype html><html lang='en'><meta charset='utf-8'><title>Live status</title>"
        "<link rel='stylesheet' href='/style.css'><body><main><p class='eyebrow'>LIVE SERVER</p>"
        "<h1>Runtime metrics</h1><p>These values come directly from the C process.</p>"
        "<dl><dt>Requests handled</dt><dd>%" PRIuFAST64 "</dd>"
        "<dt>LRU cache</dt><dd>%s</dd><dt>Cached files</dt><dd>%zu</dd>"
        "<dt>Cache hits</dt><dd>%ju</dd><dt>Cache misses</dt><dd>%ju</dd>"
        "<dt>LRU evictions</dt><dd>%ju</dd></dl>"
        "<a class='button' href='/__status'>Refresh metrics</a> "
        "<a class='button' href='/'>Back to demo</a></main></body></html>",
        atomic_load(&requests), cache_enabled ? "Enabled" : "Disabled", entries, hits, misses, evictions);
    if (n > 0 && (size_t)n < sizeof(body) &&
        http_send_header(fd, 200, "text/html; charset=utf-8", (uintmax_t)n) == 0 && !head)
        send_all(fd, body, (size_t)n);
}

static int read_exact(file_t fd, unsigned char *buf, size_t length) {
    while (length) {
        ptrdiff_t n = file_read(fd, buf, length);
        if (n < 0 && file_interrupted()) continue;
        if (n <= 0) return -1;
        buf += n; length -= (size_t)n;
    }
    return 0;
}

static int serve_file(socket_t client, const char *path, int head) {
    FileInfo st;
    int status;
    file_t file = open_static(root_fd, path, &st, &status);
    if (file == BAD_FILE) return status;
    if (st.st_size < 0) { file_close(file); return 500; }
    uintmax_t length = (uintmax_t)st.st_size;
    const char *type = mime_type(path);
    if (head) {
        http_send_header(client, 200, type, length);
    } else if (length <= CACHE_FILE_MAX) {
        // Bounded stack buffer; cache data is copied before releasing its lock.
        unsigned char data[CACHE_FILE_MAX];
        if (!cache_enabled || !cache_get(path, &st, data)) {
            if (read_exact(file, data, (size_t)length) < 0) { file_close(file); return 500; }
            FileInfo after;
            if (cache_enabled && file_info(file, &after) == 0 && same_file(&st, &after))
                cache_put(path, &st, data);
        }
        if (http_send_header(client, 200, type, length) == 0)
            send_all(client, data, (size_t)length);
    } else {
        // Stream large files in chunks instead of allocating the entire file.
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
    atomic_fetch_add(&requests, 1);
    char path[PATH_MAX_LEN];
    if (status == 200) {
        status = normalize_path(req.target, path);
        if (status == 200) {
            if (!strcmp(path, "__status")) dashboard(fd, req.head);
            else status = serve_file(fd, path, req.head);
        }
    }
    if (status != 200) http_error(fd, status, req.head);
    // Log response selected, not proof that the client received all bytes.
    fprintf(stderr, "[request] %d %s\n", status, reason(status));
}
