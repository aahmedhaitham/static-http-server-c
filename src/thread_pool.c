#include "server.h"
#include <stdlib.h>

static socket_t queue[QUEUE_CAP];
static int stopping;
static size_t first, count;
static thread_t *workers;
static unsigned created;
static void (*handle)(socket_t);
static mutex_t mutex = MUTEX_INIT;
static cond_t available = COND_INIT;

static THREAD_RETURN worker(void *unused) {
    (void)unused;
    for (;;) {
        mutex_lock(&mutex);
        // A while loop is needed because condition waits may wake spuriously.
        while (!count && !stopping) cond_wait(&available, &mutex);
        if (!count && stopping) { mutex_unlock(&mutex); return THREAD_DONE; }
        socket_t fd = queue[first];
        first = (first + 1) % QUEUE_CAP; --count;
        mutex_unlock(&mutex);
        handle(fd); socket_close(fd);
    }
}

int pool_start(unsigned threads, void (*handler)(socket_t)) {
    handle = handler;
    workers = calloc(threads, sizeof(*workers));
    if (!workers) return -1;
    for (; created < threads; ++created)
        if (thread_start(&workers[created], worker)) {
            pool_stop(); return -1;
        }
    return 0;
}
int pool_submit(socket_t fd) {
    mutex_lock(&mutex);
    if (count == QUEUE_CAP || stopping) { mutex_unlock(&mutex); return -1; }
    queue[(first + count) % QUEUE_CAP] = fd; ++count;
    cond_signal(&available);
    mutex_unlock(&mutex);
    return 0;
}
void pool_stop(void) {
    mutex_lock(&mutex);
    stopping = 1;
    // Drop waiting sockets; active workers finish their current requests.
    while (count) {
        socket_close(queue[first]); first = (first + 1) % QUEUE_CAP; --count;
    }
    cond_broadcast(&available);
    mutex_unlock(&mutex);
    for (unsigned i = 0; i < created; ++i) thread_join(workers[i]);
    free(workers);
}
