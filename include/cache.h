#ifndef CACHE_H
#define CACHE_H
#include "platform.h"

#define CACHE_CAPACITY 4
#define CACHE_MAX_FILE (64u * 1024u)

/* File identity, size and timestamps from the already validated open handle. */
typedef struct { uint64_t value[7]; } CacheStamp;
int cache_file_stamp(file_t file, CacheStamp *stamp);
int cache_same_stamp(const CacheStamp *a, const CacheStamp *b);
const unsigned char *cache_get(const char *path, const CacheStamp *stamp);
void cache_put(const char *path, const CacheStamp *stamp,
               const unsigned char *data, size_t length);
void cache_forget(const char *path);
void cache_clear(void);
#endif
