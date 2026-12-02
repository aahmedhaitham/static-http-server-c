#include "server.h"
#include <stdio.h>

#ifdef _WIN32
static volatile LONG stopped;
static BOOL WINAPI on_console(DWORD event) {
    if (event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT) {
        InterlockedExchange(&stopped,1); return TRUE;
    }
    return FALSE;
}
int set_stop_handler(void) { return SetConsoleCtrlHandler(on_console,TRUE)?0:-1; }
int should_stop(void) { return InterlockedCompareExchange(&stopped,0,0)!=0; }
void print_net_error(const char *message) { fprintf(stderr,"%s: Winsock error %d\n",message,WSAGetLastError()); }
file_t open_root(const char *root) {
    HANDLE f=CreateFileA(root,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        NULL,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,NULL);
    if(f==BAD_FILE)return BAD_FILE;
    BY_HANDLE_FILE_INFORMATION st;
    if(!GetFileInformationByHandle(f,&st) || !(st.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)){
        file_close(f); return BAD_FILE;
    }
    return f;
}
int file_info(file_t file,FileInfo *info) {
    BY_HANDLE_FILE_INFORMATION st;
    FILE_BASIC_INFO basic;
    if(!GetFileInformationByHandle(file,&st) ||
        !GetFileInformationByHandleEx(file,FileBasicInfo,&basic,sizeof(basic)))return -1;
    info->st_size=(int64_t)(((uint64_t)st.nFileSizeHigh<<32)|st.nFileSizeLow);
    info->volume=st.dwVolumeSerialNumber;
    info->index=((uint64_t)st.nFileIndexHigh<<32)|st.nFileIndexLow;
    info->write_time=(uint64_t)basic.LastWriteTime.QuadPart;
    info->change_time=(uint64_t)basic.ChangeTime.QuadPart;
    return 0;
}
static int open_status(DWORD err) {
    if(err==ERROR_FILE_NOT_FOUND || err==ERROR_PATH_NOT_FOUND)return 404;
    if(err==ERROR_ACCESS_DENIED || err==ERROR_SHARING_VIOLATION || err==ERROR_INVALID_NAME)return 403;
    return 500;
}
// Open each Windows path segment without following reparse points. Validate
// the actual final handle against the canonical document root before serving.
file_t open_static(file_t root,const char *path,FileInfo *st,int *status) {
    char base[4096],candidate[4096],actual[4096];
    DWORD n=GetFinalPathNameByHandleA(root,base,sizeof(base),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    if(!n || n>=sizeof(base)){*status=500;return BAD_FILE;}
    size_t base_len=strlen(base);
    if(base_len && base[base_len-1]=='\\')base[--base_len]='\0';
    if(base_len+strlen(path)+2>sizeof(candidate)){*status=414;return BAD_FILE;}
    strcpy(candidate,base);
    size_t pos=base_len;
    const char *p=path;
    for(;;){
        size_t len=strcspn(p,"/");
        candidate[pos++]='\\';
        memcpy(candidate+pos,p,len);pos+=len;candidate[pos]='\0';
        int more=p[len]=='/';
        HANDLE f=CreateFileA(candidate,more?FILE_READ_ATTRIBUTES:GENERIC_READ,
            FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
        if(f==BAD_FILE){*status=open_status(GetLastError());return BAD_FILE;}
        BY_HANDLE_FILE_INFORMATION meta;
        if(!GetFileInformationByHandle(f,&meta)){file_close(f);*status=500;return BAD_FILE;}
        if((meta.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) ||
           (!!(meta.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=more) ||
           (!more && GetFileType(f)!=FILE_TYPE_DISK)){
            file_close(f);*status=403;return BAD_FILE;
        }
        if(more){file_close(f);p+=len+1;continue;}
        n=GetFinalPathNameByHandleA(f,actual,sizeof(actual),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
        if(!n || n>=sizeof(actual) || _strnicmp(actual,base,base_len) || actual[base_len]!='\\'){
            file_close(f);*status=403;return BAD_FILE;
        }
        if(file_info(f,st)<0){file_close(f);*status=500;return BAD_FILE;}
        *status=200;return f;
    }
}
#else
#include <signal.h>
#include <poll.h>
#include <fcntl.h>
static volatile sig_atomic_t stopped;
static void on_signal(int sig){(void)sig;stopped=1;}
int set_stop_handler(void){
    struct sigaction action={0};action.sa_handler=on_signal;sigemptyset(&action.sa_mask);
    return sigaction(SIGINT,&action,NULL)<0 || sigaction(SIGTERM,&action,NULL)<0 ? -1:0;
}
int should_stop(void){return stopped;}
void print_net_error(const char *message){perror(message);}
file_t open_root(const char *root){return open(root,O_RDONLY|O_DIRECTORY|O_CLOEXEC);}
int file_info(file_t file,FileInfo *info){return fstat(file,info);}
#endif

int wait_listener(socket_t listener){
#ifdef _WIN32
    fd_set fds;FD_ZERO(&fds);FD_SET(listener,&fds);
    struct timeval delay={0,250000};
    return select(0,&fds,NULL,NULL,&delay);
#else
    struct pollfd pfd={.fd=listener,.events=POLLIN};
    int ready=poll(&pfd,1,250);
    if(ready>0 && !(pfd.revents&POLLIN)){errno=EIO;return -1;}
    return ready;
#endif
}
