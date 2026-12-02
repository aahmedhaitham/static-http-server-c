#include "server.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <sys/socket.h>

const char *reason(int s) {
    switch (s) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 408: return "Request Timeout";
        case 414: return "URI Too Long";
        case 431: return "Request Header Fields Too Large";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "Error";
    }
}

// TCP may split a message across multiple receives; wait for the header end.
int http_read(int fd, Request *req) {
    char buf[HEADER_MAX + 1];
    size_t used = 0;
    memset(req, 0, sizeof(*req));
    for (;;) {
        if (used == HEADER_MAX) return 431;
        ssize_t n = recv(fd, buf + used, HEADER_MAX - used, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? 408 : -1;
        if (n == 0) return used ? 400 : -1;
        if (memchr(buf + used, '\0', (size_t)n)) return 400;
        used += (size_t)n;
        buf[used] = '\0';
        if (strstr(buf, "\r\n\r\n")) break;
    }
    char *end = strstr(buf, "\r\n");
    *end = '\0';
    char *method = buf;
    char *target = strchr(method, ' ');
    if (!target) return 400;
    *target++ = '\0';
    req->head = strcmp(method, "HEAD") == 0;
    if (!*method) return 400;
    for (char *p = method; *p; ++p)
        if (!isalpha((unsigned char)*p)) return 400;
    char *version = strchr(target, ' ');
    if (!version) return 400;
    *version++ = '\0';
    if (!*target || (strcmp(version, "HTTP/1.1") && strcmp(version, "HTTP/1.0"))) return 400;
    if (strlen(target) >= sizeof(req->target)) return 414;
    for (char *p = target; *p; ++p)
        if ((unsigned char)*p <= 32 || (unsigned char)*p == 127) return 400;
    if (*target != '/') return 400;
    strcpy(req->target, target);

    // This server supports no request bodies and closes after one response.
    int hosts = 0, lengths = 0;
    char *line = end + 2;
    while (strncmp(line, "\r\n", 2)) {
        char *next = strstr(line, "\r\n");
        if (!next) return 400;
        *next = '\0';
        char *colon = strchr(line, ':');
        if (!colon || colon == line) return 400;
        *colon++ = '\0';
        for (char *p = line; *p; ++p)
            if (!isalnum((unsigned char)*p) && !strchr("!#$%&'*+-.^_`|~", *p)) return 400;
        for (char *p = colon; *p; ++p)
            if (((unsigned char)*p < 32 && *p != '\t') || (unsigned char)*p == 127) return 400;
        while (*colon == ' ' || *colon == '\t') ++colon;
        char *tail = colon + strlen(colon);
        while (tail > colon && (tail[-1] == ' ' || tail[-1] == '\t')) *--tail = '\0';
        if (!strcasecmp(line, "Host")) {
            if (++hosts != 1 || !*colon) return 400;
        } else if (!strcasecmp(line, "Content-Length")) {
            if (++lengths != 1 || strcmp(colon, "0")) return 400;
        } else if (!strcasecmp(line, "Transfer-Encoding")) return 400;
        line = next + 2;
    }
    if (!strcmp(version, "HTTP/1.1") && hosts != 1) return 400;
    if (strcmp(method, "GET") && !req->head) return 405;
    return 200;
}

// send() is allowed to write fewer bytes than requested.
int send_all(int fd, const void *data, size_t length) {
    const unsigned char *p = data;
    while (length) {
        ssize_t n = send(fd, p, length, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        p += n;
        length -= (size_t)n;
    }
    return 0;
}

int http_send_header(int fd, int status, const char *type, uintmax_t length) {
    char buf[512];
    int n = snprintf(buf, sizeof(buf),
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %ju\r\n"
        "Connection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        "%s\r\n", status, reason(status), type, length,
        status == 405 ? "Allow: GET, HEAD\r\n" : "");
    return n > 0 && (size_t)n < sizeof(buf) ? send_all(fd, buf, (size_t)n) : -1;
}

void http_error(int fd, int status, int head) {
    char body[100];
    int n = snprintf(body, sizeof(body), "%d %s\n", status, reason(status));
    if (http_send_header(fd, status, "text/plain; charset=utf-8", (uintmax_t)n) == 0 && !head)
        send_all(fd, body, (size_t)n);
}

const char *mime_type(const char *path) {
    const char *ext = strrchr(path, '.');
    if (!ext) return "application/octet-stream";
    if (!strcasecmp(ext,".html")) return "text/html; charset=utf-8";
    if (!strcasecmp(ext,".css")) return "text/css; charset=utf-8";
    if (!strcasecmp(ext,".js")) return "text/javascript; charset=utf-8";
    if (!strcasecmp(ext,".txt")) return "text/plain; charset=utf-8";
    if (!strcasecmp(ext,".json")) return "application/json";
    if (!strcasecmp(ext,".png")) return "image/png";
    if (!strcasecmp(ext,".jpg") || !strcasecmp(ext,".jpeg")) return "image/jpeg";
    if (!strcasecmp(ext,".svg")) return "image/svg+xml";
    if (!strcasecmp(ext,".pdf")) return "application/pdf";
    return "application/octet-stream";
}
