#include "server.h"
#include <stdlib.h>
#include <string.h>
#define BUCKETS 127

typedef struct Entry {
    char *key;
    FileInfo st;
    unsigned char *data;
    struct Entry *prev, *next, *chain;
} Entry;

static Entry *buckets[BUCKETS], *front, *back;
static size_t count, capacity;
static uintmax_t hits, misses, evictions;
static mutex_t lock = MUTEX_INIT;

static size_t hash(const char *key) {
    unsigned long h = 5381;
    for (; *key; ++key) h = h * 33 + (unsigned char)*key;
    return h % BUCKETS;
}

int same_file(const FileInfo *a, const FileInfo *b) {
#ifdef _WIN32
    return a->volume == b->volume && a->index == b->index &&
        a->st_size == b->st_size && a->write_time == b->write_time &&
        a->change_time == b->change_time;
#else
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino &&
        a->st_size == b->st_size &&
        a->st_mtim.tv_sec == b->st_mtim.tv_sec && a->st_mtim.tv_nsec == b->st_mtim.tv_nsec &&
        a->st_ctim.tv_sec == b->st_ctim.tv_sec && a->st_ctim.tv_nsec == b->st_ctim.tv_nsec;
#endif
}

static Entry *find(const char *key) {
    for (Entry *e = buckets[hash(key)]; e; e = e->chain)
        if (!strcmp(e->key, key)) return e;
    return NULL;
}
static void unlink_list(Entry *e) {
    if (e->prev) e->prev->next = e->next; else front = e->next;
    if (e->next) e->next->prev = e->prev; else back = e->prev;
}
static void push_front(Entry *e) {
    e->prev = NULL; e->next = front;
    if (front) front->prev = e; else back = e;
    front = e;
}
static void remove_entry(Entry *e) {
    Entry **p = &buckets[hash(e->key)];
    while (*p != e) p = &(*p)->chain;
    *p = e->chain;
    unlink_list(e);
    free(e->key); free(e->data); free(e); --count;
}

void cache_init(size_t cap) { capacity = cap; }

// Copy while locked so another worker cannot evict data being sent.
int cache_get(const char *key, const FileInfo *st, unsigned char *out) {
    mutex_lock(&lock);
    Entry *e = find(key);
    int ok = e && same_file(&e->st, st);
    if (ok) {
        memcpy(out, e->data, (size_t)st->st_size);
        unlink_list(e); push_front(e); ++hits;
    } else {
        if (e) remove_entry(e);
        ++misses;
    }
    mutex_unlock(&lock);
    return ok;
}

void cache_put(const char *key, const FileInfo *st, const unsigned char *data) {
    if (!capacity || st->st_size < 0 || st->st_size > CACHE_FILE_MAX) return;
    Entry *e = calloc(1, sizeof(*e));
    if (!e) return;
    e->key = strdup(key);
    e->data = malloc(st->st_size ? (size_t)st->st_size : 1);
    if (!e->key || !e->data) { free(e->key); free(e->data); free(e); return; }
    memcpy(e->data, data, (size_t)st->st_size);
    e->st = *st;
    mutex_lock(&lock);
    Entry *old = find(key);
    if (old) remove_entry(old);
    if (count == capacity) { remove_entry(back); ++evictions; }
    size_t slot = hash(key);
    e->chain = buckets[slot]; buckets[slot] = e;
    push_front(e); ++count;
    mutex_unlock(&lock);
}
void cache_stats(size_t *entries, uintmax_t *h, uintmax_t *m, uintmax_t *ev) {
    mutex_lock(&lock);
    *entries = count; *h = hits; *m = misses; *ev = evictions;
    mutex_unlock(&lock);
}
void cache_destroy(void) {
    while (back) remove_entry(back);
}
