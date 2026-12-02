#include "server.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int root_fd = -1;
int cache_enabled = 1;
static volatile sig_atomic_t stopping = 0;
static void stop(int sig) { (void)sig; stopping = 1; }

static long number(const char *s, long low, long high) {
    char *end;
    errno = 0;
    long n = strtol(s, &end, 10);
    return errno || !*s || *end || n < low || n > high ? -1 : n;
}
static void usage(const char *prog) {
    fprintf(stderr, "Usage: %s [port 1024-65535] [document root] [threads 1-32] [cache entries 0-256]\n", prog);
}
int main(int argc, char **argv) {
    long port = argc > 1 ? number(argv[1], 1024, 65535) : 8080;
    const char *root = argc > 2 ? argv[2] : "www";
    long threads = argc > 3 ? number(argv[3], 1, 32) : 4;
    long capacity = argc > 4 ? number(argv[4], 0, 256) : 16;
    if (argc > 5 || port < 0 || threads < 0 || capacity < 0) { usage(argv[0]); return 1; }
    root_fd = open(root, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (root_fd < 0) { perror("document root"); return 1; }
    int listener = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (listener < 0) { perror("socket"); close(root_fd); return 1; }
    int one = 1;
    if (setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)) < 0) {
        perror("setsockopt"); close(listener); close(root_fd); return 1;
    }
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons((uint16_t)port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // Local demo only.
    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) < 0 || listen(listener, 128) < 0) {
        perror("bind/listen"); close(listener); close(root_fd); return 1;
    }
    struct sigaction action = {0};
    action.sa_handler = stop;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) < 0 || sigaction(SIGTERM, &action, NULL) < 0) {
        perror("sigaction"); close(listener); close(root_fd); return 1;
    }
    cache_enabled = capacity > 0;
    cache_init((size_t)capacity);
    if (pool_start((unsigned)threads, serve_client) < 0) {
        fprintf(stderr,"Could not start worker pool\n"); close(listener); close(root_fd); return 1;
    }
    printf("Listening on http://127.0.0.1:%ld | root=%s | workers=%ld | cache=%ld\n", port, root, threads, capacity);
    fflush(stdout);
    struct pollfd pfd = { .fd = listener, .events = POLLIN };
    int result = 0;
    // Poll periodically so a signal delivered to a worker also stops the accept loop.
    while (!stopping) {
        int ready = poll(&pfd, 1, 250);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0) { perror("poll"); result = 1; break; }
        if (!ready) continue;
        if (!(pfd.revents & POLLIN)) { fprintf(stderr,"Listener error\n"); result = 1; break; }
        int fd = accept(listener, NULL, NULL);
        if (fd < 0 && errno == EINTR) continue;
        if (fd < 0) { perror("accept"); result = 1; break; }
        struct timeval timeout = { .tv_sec = 3, .tv_usec = 0 };
        if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0 ||
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0) {
            perror("client timeout"); close(fd); continue;
        }
        if (pool_submit(fd) < 0) { http_error(fd, 503, 0); close(fd); }
    }
    close(listener);
    pool_stop();
    cache_destroy();
    close(root_fd);
    puts("Server stopped.");
    return result;
}
