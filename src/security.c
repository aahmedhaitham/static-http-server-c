#include "server.h"
#include <errno.h>
#include <string.h>

static int hex(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Decode exactly once, remove query string, reject dot segments and controls.
int normalize_path(const char *target, char *path) {
    size_t n = 0;
    if (*target != '/') return 400;
    for (size_t i = 1; target[i] && target[i] != '?'; ++i) {
        unsigned char c = (unsigned char)target[i];
        if (c == '%') {
            if (!target[i+1] || !target[i+2]) return 400;
            int a = hex(target[i+1]), b = hex(target[i+2]);
            if (a < 0 || b < 0) return 400;
            c = (unsigned char)(a * 16 + b);
            i += 2;
        }
        if (c == '\\' || c < 32 || c == 127 || c == '%') return 403;
        #ifdef _WIN32
        if (strchr(":*?\"<>|", c)) return 403;
#endif
        if (c == '/' && (!n || path[n-1] == '/')) continue;
        if (n == PATH_MAX_LEN - 1) return 414;
        path[n++] = (char)c;
    }
    path[n] = '\0';
    if (!n) { strcpy(path, "index.html"); return 200; }
    if (path[n-1] == '/') return 403;
    const char *p = path;
    while (*p) {
        size_t len = strcspn(p, "/");
        if ((len == 1 && p[0] == '.') || (len == 2 && p[0] == '.' && p[1] == '.')) return 403;
#ifdef _WIN32
        // Windows ignores trailing dots/spaces and reserves DOS device names.
        if (p[len-1] == '.' || p[len-1] == ' ') return 403;
        size_t name_len = strcspn(p, "./");
        char name[5] = {0};
        if (name_len <= 4) {
            memcpy(name, p, name_len);
            if (!strcasecmp(name,"CON") || !strcasecmp(name,"PRN") ||
                !strcasecmp(name,"AUX") || !strcasecmp(name,"NUL") ||
                (name_len == 4 && (!_strnicmp(name,"COM",3) || !_strnicmp(name,"LPT",3)) &&
                 name[3] >= '1' && name[3] <= '9')) return 403;
        }
#endif
        p += len;
        if (*p) ++p;
    }
    return 200;
}

#ifndef _WIN32
#include <fcntl.h>
static int open_error(int e) {
    if (e == ELOOP || e == EACCES || e == EPERM || e == ENOTDIR) return 403;
    if (e == ENOENT) return 404;
    return 500;
}

// Walk relative to an open directory descriptor: never follow a symlink,
// even in an intermediate path component. No check-then-open pathname race.
file_t open_static(file_t root, const char *path, FileInfo *st, int *status) {
    char copy[PATH_MAX_LEN];
    strcpy(copy, path);
    int dir = dup(root);
    if (dir < 0) { *status = 500; return -1; }
    char *part = copy;
    for (;;) {
        char *slash = strchr(part, '/');
        if (slash) *slash = '\0';
        int flags = O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK;
        if (slash) flags |= O_DIRECTORY;
        int fd = openat(dir, part, flags);
        int e = errno;
        close(dir);
        if (fd < 0) { *status = open_error(e); return -1; }
        if (slash) { dir = fd; part = slash + 1; continue; }
        if (fstat(fd, st) < 0) { close(fd); *status = 500; return -1; }
        if (!S_ISREG(st->st_mode)) { close(fd); *status = 403; return -1; }
        *status = 200;
        return fd;
    }
}

#endif
