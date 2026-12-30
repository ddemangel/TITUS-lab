#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <stdlib.h>
#include <string.h>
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

/* Only local drive paths under a trusted project directory. SQLite reopens
   files itself. Check all standard sidecars and reject reparse points. */
int win_database(const char *path){
    const char *suffix[]={"","-journal","-wal","-shm"};
    if(!path[0] || path[1]!=':' || path[2]!='/' || strchr(path+2,':'))return 0;
    char drive[]={path[0],':','\\',0};
    if(GetDriveTypeA(drive)!=DRIVE_FIXED)return 0;
    for(int i=0;i<4;i++){
        char name[32768];
        if(strlen(path)+strlen(suffix[i])>=sizeof name)return 0;
        sprintf(name,"%s%s",path,suffix[i]);
        DWORD a=GetFileAttributesA(name);
        if(a==INVALID_FILE_ATTRIBUTES){
            if(GetLastError()!=ERROR_FILE_NOT_FOUND)return 0;
        }else if(a&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_DEVICE))return 0;
    }
    return 1;
}

/* Create a protected DACL at creation, then verify the actual open handle
   before any read or write. Reject inherited access, extra links and pipes. */
int win_key(const char *path,int create){
    HANDLE token;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return -1;
    DWORD got=0;
    TOKEN_USER *user=malloc(4096);
    int ok=user&&GetTokenInformation(token,TokenUser,user,4096,&got);
    CloseHandle(token);
    if(!ok){free(user);return -1;}
    PSID sid=user->User.Sid;
    SECURITY_DESCRIPTOR desc;
    PACL acl=malloc(1024);
    if(!acl || !InitializeAcl(acl,1024,ACL_REVISION) ||
       !AddAccessAllowedAce(acl,ACL_REVISION,FILE_ALL_ACCESS,sid) ||
       !InitializeSecurityDescriptor(&desc,SECURITY_DESCRIPTOR_REVISION) ||
       !SetSecurityDescriptorOwner(&desc,sid,FALSE) ||
       !SetSecurityDescriptorDacl(&desc,TRUE,acl,FALSE) ||
       !SetSecurityDescriptorControl(&desc,SE_DACL_PROTECTED,SE_DACL_PROTECTED)){
        free(user);free(acl);return -1;
    }
    SECURITY_ATTRIBUTES sa={sizeof sa,&desc,FALSE};
    HANDLE h=CreateFileA(path,(create?GENERIC_WRITE:GENERIC_READ)|READ_CONTROL,0,
                          create?&sa:NULL,create?CREATE_NEW:OPEN_EXISTING,
                          FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    free(acl);
    if(h==INVALID_HANDLE_VALUE){free(user);return -1;}
    PACL actual=NULL;
    PSECURITY_DESCRIPTOR sd=NULL;
    PSID owner=NULL;
    BY_HANDLE_FILE_INFORMATION info;
    ok=GetFileType(h)==FILE_TYPE_DISK && GetFileInformationByHandle(h,&info) &&
        !(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) &&
        info.nNumberOfLinks==1 &&
        GetSecurityInfo(h,SE_FILE_OBJECT,OWNER_SECURITY_INFORMATION|DACL_SECURITY_INFORMATION,
                 &owner,NULL,&actual,NULL,&sd)==ERROR_SUCCESS &&
        owner && EqualSid(sid,owner) && actual && actual->AceCount>0;
    for(DWORD i=0;ok && i<actual->AceCount;++i){
        ACCESS_ALLOWED_ACE *ace=NULL;
        ok=GetAce(actual,i,(void**)&ace) && ace->Header.AceType==ACCESS_ALLOWED_ACE_TYPE &&
           !(ace->Header.AceFlags&INHERITED_ACE) && EqualSid(sid,&ace->SidStart);
    }
    if(sd)LocalFree(sd);
    free(user);
    int fd=ok?_open_osfhandle((intptr_t)h,(create?_O_WRONLY:_O_RDONLY)|_O_BINARY):-1;
    if(fd<0)CloseHandle(h);
    return fd;
}

static int finished(HANDLE proc){
    DWORD code;
    int ok=WaitForSingleObject(proc,INFINITE)==WAIT_OBJECT_0 && GetExitCodeProcess(proc,&code) && !code;
    CloseHandle(proc);
    return ok;
}
static int launch(const char *file,char *line,STARTUPINFOA *start,HANDLE *child){
    PROCESS_INFORMATION process={0};
    start->cb=sizeof *start;
    if(!CreateProcessA(file,line,NULL,NULL,start->dwFlags&STARTF_USESTDHANDLES?TRUE:FALSE,0,NULL,NULL,start,&process))return 0;
    CloseHandle(process.hThread);
    *child=process.hProcess;
    return 1;
}
/* Compiler-owned paths, quoted arguments and no command interpreter. */
int win_build(const char *kit,const char *src,size_t len,const char *dest){
    char gcc[MAX_PATH],temp[MAX_PATH],folder[MAX_PATH],c[MAX_PATH+16],exe[MAX_PATH+16],line[32768];
    const char *search=getenv("PATH");
    if(!search||strlen(kit)>9000||strchr(kit,'"'))return 0;
    DWORD n=SearchPathA(search,"gcc.exe",NULL,sizeof gcc,gcc,NULL);
    if(!n||n>=sizeof gcc)return 0;
    n=GetTempPathA(sizeof temp,temp);
    if(!n||n>sizeof temp-24)return 0;
    int made=0;
    for(int i=0;i<32&&!made;i++){
        snprintf(folder,sizeof folder,"%stt-%08lx-%08x",temp,GetCurrentProcessId(),i);
        made=CreateDirectoryA(folder,NULL);
    }
    if(!made)return 0;
    sprintf(c,"%s\\app.c",folder);sprintf(exe,"%s\\app.exe",folder);
    FILE *f=fopen(c,"wb");
    int ok=f&&fwrite(src,1,len,f)==len;
    if(f&&fclose(f))ok=0;
    if(ok){
        STARTUPINFOA si={0};HANDLE child;
        snprintf(line,sizeof line,"\"%s\" -std=c11 -O2 -s -I\"%s\" \"%s\" \"%s/rt.o\" \"%s/windows.o\" -static -lsqlite3 -lssl -lcrypto -lz -lwinpthread -lws2_32 -lcrypt32 -lbcrypt -ladvapi32 -luser32 -lgdi32 -o \"%s\"",gcc,kit,c,kit,kit,exe);
        ok=launch(gcc,line,&si,&child)&&finished(child)&&MoveFileA(exe,dest);
    }
    DeleteFileA(c);DeleteFileA(exe);RemoveDirectoryA(folder);
    return ok;
}
typedef struct {HANDLE stream[3],child;} Job;
/* Each child receives only its own three temporary file handles. All are
   delete-on-close, with a copy of the validated source as standard input. */
static HANDLE spool(void){
    char tmp[MAX_PATH],name[MAX_PATH];
    DWORD n=GetTempPathA(sizeof tmp,tmp);
    if(!n||n>MAX_PATH-30)return INVALID_HANDLE_VALUE;
    static unsigned seq;
    for(int k=0;k<32;k++){
        snprintf(name,sizeof name,"%stt-%08lx-%08x.tmp",tmp,GetCurrentProcessId(),++seq);
        HANDLE h=CreateFileA(name,GENERIC_READ|GENERIC_WRITE,0,NULL,CREATE_NEW,
                              FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,NULL);
        if(h!=INVALID_HANDLE_VALUE)return h;
    }
    return INVALID_HANDLE_VALUE;
}
static int launch_job(Job *j,const char *path,const char *src){
    const char *app=win_self();
    if(!app||strchr(path,'"')||strlen(app)+strlen(path)>32000)return 0;
    char line[32768];
    snprintf(line,sizeof line,"\"%s\" --parallel-worker \"%s\"",app,path);
    for(int k=0;k<3;++k){
        j->stream[k]=spool();
        if(j->stream[k]==INVALID_HANDLE_VALUE)return 0;
    }
    DWORD written=0;
    if(!WriteFile(j->stream[0],src,(DWORD)strlen(src),&written,NULL)||written!=strlen(src)||
       SetFilePointer(j->stream[0],0,NULL,FILE_BEGIN)!=0)return 0;
    STARTUPINFOA si={0};
    si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdInput=j->stream[0];si.hStdOutput=j->stream[1];si.hStdError=j->stream[2];
    for(int k=0;k<3;++k)
        if(!SetHandleInformation(j->stream[k],HANDLE_FLAG_INHERIT,HANDLE_FLAG_INHERIT))return 0;
    int ok=launch(app,line,&si,&j->child);
    for(int k=0;k<3;++k)SetHandleInformation(j->stream[k],HANDLE_FLAG_INHERIT,0);
    return ok;
}
int win_dispatch(const char *const *pairs,int count,int limit){
    for(int base=0;base<count;base+=limit){
        Job jobs[16]={0};
        int ok=1;
        for(int i=0;i<limit && base+i<count;++i)
            if(!launch_job(jobs+i,pairs[2*(base+i)],pairs[2*(base+i)+1])){ok=0;break;}
        for(int i=0;i<limit && base+i<count;++i){
            Job *j=jobs+i;
            if(j->child&&!finished(j->child)){fprintf(stderr,"TITUS job %d failed\n",base+i+1);ok=0;}
            for(int k=0;k<3;k++){
                HANDLE h=j->stream[k];
                if(!h||h==INVALID_HANDLE_VALUE)continue;
                if(k&&j->child){
                    FILE *dest=k==1?stdout:stderr;
                    int mode=_setmode(_fileno(dest),_O_BINARY);
                    char buf[8192];DWORD n;
                    if(SetFilePointer(h,0,NULL,FILE_BEGIN)!=0)ok=0;
                    for(;;){
                        if(!ReadFile(h,buf,sizeof buf,&n,NULL)){ok=0;break;}
                        if(!n)break;
                        if(fwrite(buf,1,n,dest)!=n){ok=0;break;}
                    }
                    fflush(dest);_setmode(_fileno(dest),mode);
                }
                CloseHandle(h);
            }
        }
        if(!ok)return 0;
    }
    return 1;
}
int win_module_dir(const char *path){
    DWORD attr=GetFileAttributesA(path);
    return attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY)
        && !(attr&FILE_ATTRIBUTE_REPARSE_POINT);
}

/* Run the very same bundled server as the POSIX demo. Its first line reports
   the actual port. Only the local temporary program uses a child process. */
static char demo_dir[MAX_PATH];
static HANDLE listener,reader;
static void demo_release(void){
    if(listener){
        if(WaitForSingleObject(listener,0)==WAIT_TIMEOUT){
            TerminateProcess(listener,1);
            WaitForSingleObject(listener,2000);
        }
        CloseHandle(listener);listener=NULL;
    }
    if(reader){CloseHandle(reader);reader=NULL;}
    const char *files[]={"buyer.pem","buyer.pub","items.csv","server.titus","stock.db","shop.db",
                         "stock.db-journal","shop.db-journal",NULL};
    for(int i=0;files[i];i++){
        char path[MAX_PATH+32];
        sprintf(path,"%s/%s",demo_dir,files[i]);DeleteFileA(path);
    }
    RemoveDirectoryA(demo_dir);
}
char *win_demo_home(const char *id){
    char temp[MAX_PATH];
    DWORD n=GetTempPathA(sizeof temp,temp);
    if(!n||n>MAX_PATH-72||demo_dir[0]||temp[1]!=':')return NULL;
    snprintf(demo_dir,sizeof demo_dir,"%stitus-%s",temp,id);
    for(char *p=demo_dir;*p;p++)if(*p=='\\')*p='/';
    if(!CreateDirectoryA(demo_dir,NULL))return NULL;
    if(atexit(demo_release)){RemoveDirectoryA(demo_dir);return NULL;}
    return demo_dir;
}
int win_demo_start(void){
    const char *app=win_self();
    if(!app||!demo_dir[0]||listener||strlen(app)>32000)return 0;
    SECURITY_ATTRIBUTES sa={sizeof sa,NULL,TRUE};
    HANDLE writer=NULL;
    if(!CreatePipe(&reader,&writer,&sa,0))return 0;
    char line[32768];
    snprintf(line,sizeof line,"\"%s\" run \"%s/server.titus\"",app,demo_dir);
    STARTUPINFOA si={0};
    si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdOutput=writer;
    si.hStdError=GetStdHandle(STD_ERROR_HANDLE);
    si.hStdInput=GetStdHandle(STD_INPUT_HANDLE);
    int ok=SetHandleInformation(reader,HANDLE_FLAG_INHERIT,0)&&launch(app,line,&si,&listener);
    CloseHandle(writer);return ok;
}
int win_demo_port(void){
    ULONGLONG until=GetTickCount64()+10000;
    char line[100]={0};size_t len=0;
    while(reader && len<sizeof line-1 && GetTickCount64()<until){
        DWORD n=0;
        if(!PeekNamedPipe(reader,NULL,0,NULL,&n,NULL))return 0;
        if(!n){Sleep(10);continue;}
        if(!ReadFile(reader,line+len,1,&n,NULL)||n!=1)return 0;
        if(line[len++]=='\n'){
            int port=0;
            if(sscanf(line,"TITUS API http://127.0.0.1:%d",&port)!=1)return 0;
            return port>0&&port<=65535?port:0;
        }
    }
    return 0;
}
int win_demo_end(void){
    if(!listener||WaitForSingleObject(listener,10000)!=WAIT_OBJECT_0)return 0;
    int ok=finished(listener);
    listener=NULL;
    return ok;
}
