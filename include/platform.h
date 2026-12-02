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
#include <process.h>
typedef SOCKET socket_t;
typedef HANDLE file_t;
typedef SRWLOCK mutex_t;
typedef CONDITION_VARIABLE cond_t;
typedef HANDLE thread_t;
typedef unsigned (__stdcall *thread_func)(void *);
#define THREAD_RETURN unsigned __stdcall
#define THREAD_DONE 0
#define MUTEX_INIT SRWLOCK_INIT
#define COND_INIT CONDITION_VARIABLE_INIT
#define BAD_SOCKET INVALID_SOCKET
#define BAD_FILE INVALID_HANDLE_VALUE
#define strcasecmp _stricmp
#define strdup _strdup
typedef struct { int64_t st_size; uint64_t volume, index, write_time, change_time; } FileInfo;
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
static inline void mutex_lock(mutex_t *m) { AcquireSRWLockExclusive(m); }
static inline void mutex_unlock(mutex_t *m) { ReleaseSRWLockExclusive(m); }
static inline void cond_wait(cond_t *c, mutex_t *m) { SleepConditionVariableSRW(c,m,INFINITE,0); }
static inline void cond_signal(cond_t *c) { WakeConditionVariable(c); }
static inline void cond_broadcast(cond_t *c) { WakeAllConditionVariable(c); }
static inline int thread_start(thread_t *t, thread_func fn) { uintptr_t h=_beginthreadex(NULL,0,fn,NULL,0,NULL); *t=(HANDLE)h; return h?0:-1; }
static inline void thread_join(thread_t t) { WaitForSingleObject(t,INFINITE); CloseHandle(t); }
static inline void file_close(file_t f) { CloseHandle(f); }
static inline ptrdiff_t file_read(file_t f,void *buf,size_t n) { DWORD got=0; return ReadFile(f,buf,(DWORD)n,&got,NULL)?(ptrdiff_t)got:-1; }
static inline int file_interrupted(void) { return 0; }
#else
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <strings.h>
#include <unistd.h>
typedef int socket_t;
typedef int file_t;
typedef pthread_mutex_t mutex_t;
typedef pthread_cond_t cond_t;
typedef pthread_t thread_t;
typedef void *(*thread_func)(void *);
typedef struct stat FileInfo;
#define THREAD_RETURN void *
#define THREAD_DONE NULL
#define MUTEX_INIT PTHREAD_MUTEX_INITIALIZER
#define COND_INIT PTHREAD_COND_INITIALIZER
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
static inline void mutex_lock(mutex_t *m) { pthread_mutex_lock(m); }
static inline void mutex_unlock(mutex_t *m) { pthread_mutex_unlock(m); }
static inline void cond_wait(cond_t *c,mutex_t *m) { pthread_cond_wait(c,m); }
static inline void cond_signal(cond_t *c) { pthread_cond_signal(c); }
static inline void cond_broadcast(cond_t *c) { pthread_cond_broadcast(c); }
static inline int thread_start(thread_t *t,thread_func fn) { return pthread_create(t,NULL,fn,NULL); }
static inline void thread_join(thread_t t) { pthread_join(t,NULL); }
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
