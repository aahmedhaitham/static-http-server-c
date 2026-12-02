#include "server.h"
#include <pthread.h>
#include <unistd.h>
#include <stdlib.h>

static int queue[QUEUE_CAP], stopping;
static size_t first, count;
static pthread_t *workers;
static unsigned created;
static void (*handle)(int);
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t available = PTHREAD_COND_INITIALIZER;

static void *worker(void *unused) {
    (void)unused;
    for (;;) {
        pthread_mutex_lock(&mutex);
        // A while loop is needed because condition waits may wake spuriously.
        while (!count && !stopping) pthread_cond_wait(&available, &mutex);
        if (!count && stopping) { pthread_mutex_unlock(&mutex); return NULL; }
        int fd = queue[first];
        first = (first + 1) % QUEUE_CAP; --count;
        pthread_mutex_unlock(&mutex);
        handle(fd); close(fd);
    }
}

int pool_start(unsigned threads, void (*handler)(int)) {
    handle = handler;
    workers = calloc(threads, sizeof(*workers));
    if (!workers) return -1;
    for (; created < threads; ++created)
        if (pthread_create(&workers[created], NULL, worker, NULL)) {
            pool_stop(); return -1;
        }
    return 0;
}
int pool_submit(int fd) {
    pthread_mutex_lock(&mutex);
    if (count == QUEUE_CAP || stopping) { pthread_mutex_unlock(&mutex); return -1; }
    queue[(first + count) % QUEUE_CAP] = fd; ++count;
    pthread_cond_signal(&available);
    pthread_mutex_unlock(&mutex);
    return 0;
}
void pool_stop(void) {
    pthread_mutex_lock(&mutex);
    stopping = 1;
    // Drop waiting sockets; active workers finish their current requests.
    while (count) {
        close(queue[first]); first = (first + 1) % QUEUE_CAP; --count;
    }
    pthread_cond_broadcast(&available);
    pthread_mutex_unlock(&mutex);
    for (unsigned i = 0; i < created; ++i) pthread_join(workers[i], NULL);
    free(workers);
}
