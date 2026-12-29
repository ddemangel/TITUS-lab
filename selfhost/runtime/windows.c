#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <io.h>
#include <fcntl.h>
#include <stdint.h>
#include "image.h"
/* The OS checks processor and context support, including virtual machines.
   Older SDK headers may predate the feature flag. */
#ifndef PF_AVX2_INSTRUCTIONS_AVAILABLE
#define PF_AVX2_INSTRUCTIONS_AVAILABLE 40
#endif
int win_has_avx2(void){
    return IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE) != 0;
}
typedef struct { void *algorithm,*hash; } Hash;
int os_init(Hash *ctx){
    return BCryptOpenAlgorithmProvider(&ctx->algorithm,BCRYPT_SHA256_ALGORITHM,NULL,0)>=0 &&
        BCryptCreateHash(ctx->algorithm,&ctx->hash,NULL,0,NULL,0,0)>=0;
}
int os_add(Hash *ctx,const void *s,size_t n){
    return n<=UINT32_MAX && BCryptHashData(ctx->hash,(PUCHAR)s,(ULONG)n,0)>=0;
}
int os_finish(Hash *ctx,unsigned char *out){return BCryptFinishHash(ctx->hash,out,32,0)>=0;}
void os_free(Hash *ctx){
    if(ctx->hash)BCryptDestroyHash(ctx->hash);
    if(ctx->algorithm)BCryptCloseAlgorithmProvider(ctx->algorithm,0);
    free(ctx);
}
int win_read(const char *p){
    HANDLE h=CreateFileA(p,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                          FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if(h==INVALID_HANDLE_VALUE)return -1;
    BY_HANDLE_FILE_INFORMATION info;
    if(!GetFileInformationByHandle(h,&info) || GetFileType(h)!=FILE_TYPE_DISK ||
       (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))){
        CloseHandle(h);return -1;
    }
    int fd=_open_osfhandle((intptr_t)h,_O_RDONLY|_O_BINARY);
    if(fd<0) CloseHandle(h);
    return fd;
}
char *win_self(void){
    static char path[32768];
    DWORD n=GetModuleFileNameA(NULL,path,sizeof path);
    if(!n || n>=sizeof path)return NULL;
    return path;
}
int win_standalone(const char *path,const char *code,size_t n,const char *image,
                   size_t prefix,size_t tail,size_t gap){
    int fd=_open(path,_O_BINARY|_O_WRONLY|_O_CREAT|_O_EXCL,0600);
    if(fd<0)return 0;
    int ok=_write(fd,image,prefix)==(int)prefix && _write(fd,code,n)==(int)n &&
        _lseek(fd,(long)(prefix+gap),SEEK_SET)>=0 &&
        _write(fd,image+prefix,tail)==(int)tail;
    if(_close(fd))ok=0;
    if(!ok)_unlink(path);
    return ok;
}
