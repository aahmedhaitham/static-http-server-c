#include "server.h"
#include "cache.h"
#include <stdio.h>

#define BUCKETS 8

typedef struct Entry {
    int used;
    char path[PATH_MAX_LEN];
    CacheStamp stamp;
    unsigned char data[CACHE_MAX_FILE];
    struct Entry *prev, *next;     /* LRU list: most recent to least recent */
    struct Entry *hash_next;       /* Collision chain in the hash table */
} Entry;

/* Fixed memory budget: four files, each at most 64 KiB. No heap allocation. */
static Entry entries[CACHE_CAPACITY];
static Entry *buckets[BUCKETS];
static Entry *front, *back;

static size_t bucket(const char *path) {
    uint32_t hash = UINT32_C(2166136261); /* FNV-1a */
    while (*path) {
        hash ^= (unsigned char)*path++;
        hash *= UINT32_C(16777619);
    }
    return hash % BUCKETS;
}

static Entry *find(const char *path) {
    for (Entry *e = buckets[bucket(path)]; e; e = e->hash_next)
        if (strcmp(e->path, path) == 0) return e;
    return NULL;
}

static void unlink_lru(Entry *e) {
    if (e->prev) e->prev->next = e->next;
    else front = e->next;
    if (e->next) e->next->prev = e->prev;
    else back = e->prev;
}

static void push_front(Entry *e) {
    e->prev = NULL;
    e->next = front;
    if (front) front->prev = e;
    else back = e;
    front = e;
}

static void remove_entry(Entry *e) {
    Entry **link = &buckets[bucket(e->path)];
    while (*link != e) link = &(*link)->hash_next;
    *link = e->hash_next;
    unlink_lru(e);
    e->used = 0;
    e->prev = e->next = e->hash_next = NULL;
}

int cache_same_stamp(const CacheStamp *a, const CacheStamp *b) {
    return memcmp(a->value, b->value, sizeof(a->value)) == 0;
}

int cache_file_stamp(file_t file, CacheStamp *stamp) {
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION info;
    FILE_BASIC_INFO basic;
    if (!GetFileInformationByHandle(file, &info) ||
        !GetFileInformationByHandleEx(file, FileBasicInfo, &basic, sizeof(basic))) return -1;
    stamp->value[0] = ((uint64_t)info.nFileSizeHigh << 32) | info.nFileSizeLow;
    stamp->value[1] = info.dwVolumeSerialNumber;
    stamp->value[2] = ((uint64_t)info.nFileIndexHigh << 32) | info.nFileIndexLow;
    stamp->value[3] = (uint64_t)basic.LastWriteTime.QuadPart;
    stamp->value[4] = (uint64_t)basic.ChangeTime.QuadPart;
    stamp->value[5] = (uint64_t)basic.CreationTime.QuadPart;
    stamp->value[6] = 0;
#else
    struct stat info;
    if (fstat(file, &info) < 0 || info.st_size < 0) return -1;
    stamp->value[0] = (uint64_t)info.st_size;
    stamp->value[1] = (uint64_t)info.st_dev;
    stamp->value[2] = (uint64_t)info.st_ino;
    stamp->value[3] = (uint64_t)info.st_mtim.tv_sec;
    stamp->value[4] = (uint64_t)info.st_mtim.tv_nsec;
    stamp->value[5] = (uint64_t)info.st_ctim.tv_sec;
    stamp->value[6] = (uint64_t)info.st_ctim.tv_nsec;
#endif
    return 0;
}

/* A hit moves the entry to the front. A changed file is removed, not served. */
const unsigned char *cache_get(const char *path, const CacheStamp *stamp) {
    Entry *e = find(path);
    if (!e) return NULL;
    if (!cache_same_stamp(&e->stamp, stamp)) {
        fprintf(stderr, "[cache] INVALIDATE %s\n", path);
        remove_entry(e);
        return NULL;
    }
    unlink_lru(e);
    push_front(e);
    return e->data;
}

void cache_forget(const char *path) {
    Entry *e = find(path);
    if (e) remove_entry(e);
}

void cache_put(const char *path, const CacheStamp *stamp,
               const unsigned char *data, size_t length) {
    if (length > CACHE_MAX_FILE || length != stamp->value[0] ||
        strlen(path) >= PATH_MAX_LEN) return;
    cache_forget(path);
    Entry *e = NULL;
    for (size_t i = 0; i < CACHE_CAPACITY; ++i) {
        if (!entries[i].used) { e = &entries[i]; break; }
    }
    if (!e) {
        e = back;                  /* Least recently used entry */
        fprintf(stderr, "[cache] EVICT %s\n", e->path);
        remove_entry(e);
    }
    e->used = 1;
    strcpy(e->path, path);
    e->stamp = *stamp;
    memcpy(e->data, data, length);
    size_t b = bucket(path);
    e->hash_next = buckets[b];
    buckets[b] = e;
    push_front(e);
}

void cache_clear(void) {
    while (back) remove_entry(back);
}
