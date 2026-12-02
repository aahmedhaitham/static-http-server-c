#ifndef SERVER_H
#define SERVER_H
#include <stddef.h>
#include "platform.h"
#include <stdint.h>
#define HEADER_MAX 8192
#define PATH_MAX_LEN 1024
#define CACHE_FILE_MAX 65536
#define QUEUE_CAP 64

typedef struct {
    int head;
    char target[PATH_MAX_LEN];
} Request;

int http_read(socket_t fd, Request *req);
int http_send_header(socket_t fd, int status, const char *type, uintmax_t length);
int send_all(socket_t fd, const void *data, size_t length);
void http_error(socket_t fd, int status, int head);
const char *mime_type(const char *path);
const char *reason(int status);

int normalize_path(const char *target, char *path);
file_t open_static(file_t root, const char *path, FileInfo *st, int *status);

void cache_init(size_t capacity);
int cache_get(const char *key, const FileInfo *st, unsigned char *out);
void cache_put(const char *key, const FileInfo *st, const unsigned char *data);
void cache_destroy(void);
void cache_stats(size_t *entries, uintmax_t *hits, uintmax_t *misses, uintmax_t *evictions);
int same_file(const FileInfo *a, const FileInfo *b);

int pool_start(unsigned threads, void (*handler)(socket_t));
int pool_submit(socket_t fd);
void pool_stop(void);

void serve_client(socket_t fd);
extern file_t root_fd;
extern int cache_enabled;
#endif
