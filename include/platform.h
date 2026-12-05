#ifndef PLATFORM_H
#define PLATFORM_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET socket_t;
typedef HANDLE file_t;
#define BAD_SOCKET INVALID_SOCKET
#define BAD_FILE INVALID_HANDLE_VALUE
#define strcasecmp _stricmp
typedef struct { int64_t st_size; } FileInfo;
static inline int net_start(void) { WSADATA w; return WSAStartup(MAKEWORD(2,2), &w); }
static inline void net_stop(void) { WSACleanup(); }
static inline void socket_close(socket_t fd) { closesocket(fd); }
static inline int net_interrupted(void) { return WSAGetLastError() == WSAEINTR; }
static inline int net_timeout(void) { int e=WSAGetLastError(); return e==WSAETIMEDOUT || e==WSAEWOULDBLOCK; }
static inline ptrdiff_t net_recv(socket_t fd, void *p, size_t n) { return recv(fd,(char *)p,(int)n,0); }
static inline ptrdiff_t net_send(socket_t fd, const void *p, size_t n) { return send(fd,(const char *)p,(int)n,0); }
static inline int set_socket_timeout(socket_t fd) {
    DWORD ms=3000;
    return setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,(const char *)&ms,sizeof(ms)) ||
           setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,(const char *)&ms,sizeof(ms));
}
static inline int set_reuse(socket_t fd) { int v=1; return setsockopt(fd,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(const char *)&v,sizeof(v)); }
static inline void file_close(file_t f) { CloseHandle(f); }
static inline ptrdiff_t file_read(file_t f,void *buf,size_t n) { DWORD got=0; return ReadFile(f,buf,(DWORD)n,&got,NULL)?(ptrdiff_t)got:-1; }
static inline int file_interrupted(void) { return 0; }
#else
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <strings.h>
#include <unistd.h>
typedef int socket_t;
typedef int file_t;
typedef struct stat FileInfo;
#define BAD_SOCKET (-1)
#define BAD_FILE (-1)
static inline int net_start(void) { return 0; }
static inline void net_stop(void) {}
static inline void socket_close(socket_t fd) { close(fd); }
static inline int net_interrupted(void) { return errno==EINTR; }
static inline int net_timeout(void) { return errno==EAGAIN || errno==EWOULDBLOCK; }
static inline ptrdiff_t net_recv(socket_t fd,void *p,size_t n) { return recv(fd,p,n,0); }
static inline ptrdiff_t net_send(socket_t fd,const void *p,size_t n) { return send(fd,p,n,MSG_NOSIGNAL); }
static inline int set_socket_timeout(socket_t fd) {
    struct timeval tv={3,0};
    return setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv)) || setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof(tv));
}
static inline int set_reuse(socket_t fd) { int v=1; return setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&v,sizeof(v)); }
static inline void file_close(file_t f) { close(f); }
static inline ptrdiff_t file_read(file_t f,void *buf,size_t n) { return read(f,buf,n); }
static inline int file_interrupted(void) { return errno==EINTR; }
#endif
file_t open_root(const char *root);
int file_info(file_t file,FileInfo *info);
int set_stop_handler(void);
int should_stop(void);
int wait_listener(socket_t listener);
void print_net_error(const char *message);
#endif
