#ifndef SERVER_H
#define SERVER_H
#include <stddef.h>
#include <sys/stat.h>
#include <stdint.h>
#define HEADER_MAX 8192
#define PATH_MAX_LEN 1024
#define CACHE_FILE_MAX 65536
#define QUEUE_CAP 64

typedef struct {
    int head;
    char target[PATH_MAX_LEN];
} Request;

int http_read(int fd, Request *req);
int http_send_header(int fd, int status, const char *type, uintmax_t length);
int send_all(int fd, const void *data, size_t length);
void http_error(int fd, int status, int head);
const char *mime_type(const char *path);
const char *reason(int status);

int normalize_path(const char *target, char *path);
int open_static(int root, const char *path, struct stat *st, int *status);

void cache_init(size_t capacity);
int cache_get(const char *key, const struct stat *st, unsigned char *out);
void cache_put(const char *key, const struct stat *st, const unsigned char *data);
void cache_destroy(void);
void cache_stats(size_t *entries, uintmax_t *hits, uintmax_t *misses, uintmax_t *evictions);
int same_file(const struct stat *a, const struct stat *b);

int pool_start(unsigned threads, void (*handler)(int));
int pool_submit(int fd);
void pool_stop(void);

void serve_client(int fd);
extern int root_fd;
extern int cache_enabled;
#endif
