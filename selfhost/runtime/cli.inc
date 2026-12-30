Obj *r_zStdin(void){
    Obj *value=rt_string("");
    char buf[8192];size_t n;
    while((n=fread(buf,1,sizeof buf,stdin))){
        if(value->len+n>16777216||memchr(buf,0,n))fail("invalid or oversized source");
        extend_text(value,buf,n);
    }
    if(ferror(stdin)||!pack_utf8((unsigned char*)value->bytes,value->len))fail("expected UTF-8 input");
    return value;
}
static int demo_write=-1;
#ifdef _WIN32
Obj *r_zPrivate(void){fail("requires the POSIX demo runtime");return NULL;}
N r_zForkDemo(void){fail("requires the POSIX demo runtime");return 0;}
Obj *r_zWaitPort(void){return NULL;}
N r_zEndDemo(void){return 0;}
#else
#include <poll.h>
#include <signal.h>
#ifdef __APPLE__
static char demo_home[]="/private/tmp/titus-demo-XXXXXX";
#else
static char demo_home[]="/tmp/titus-demo-XXXXXX";
#endif
static pid_t demo_owner,demo_child;
static int demo_read=-1;
static void remove_demo(void){
    if(getpid()!=demo_owner)return;
    if(demo_child>0){
        kill(demo_child,SIGTERM);
        while(waitpid(demo_child,NULL,0)<0&&errno==EINTR){}
    }
    const char *names[]={"buyer.pem","buyer.pub","items.csv","stock.db","shop.db","stock.db-journal","shop.db-journal",NULL};
    for(int i=0;names[i];i++){
        char path[128];snprintf(path,sizeof path,"%s/%s",demo_home,names[i]);
        unlink(path);
    }
    rmdir(demo_home);
}
Obj *r_zPrivate(void){
    if(demo_owner||!mkdtemp(demo_home))fail("cannot create private working directory");
    demo_owner=getpid();
    if(atexit(remove_demo)){rmdir(demo_home);fail("demo cleanup unavailable");}
    unsigned char raw[32];char pass[65];
    if(RAND_bytes(raw,sizeof raw)!=1)fail("demo random source unavailable");
    for(int i=0;i<32;i++)snprintf(pass+2*i,3,"%02x",raw[i]);
    if(unsetenv("TITUS_KEY_PASSWORD_FILE") || setenv("TITUS_KEY_PASSWORD",pass,1))fail("cannot set temporary demo password");
    OPENSSL_cleanse(pass,sizeof pass);OPENSSL_cleanse(raw,sizeof raw);
    return rt_string(demo_home);
}
N r_zForkDemo(void){
    int fds[2];
    if(demo_owner!=getpid()||demo_child||pipe(fds))fail("cannot start demo");
    fflush(NULL);demo_child=fork();
    if(demo_child<0)fail("cannot fork demo server");
    if(!demo_child){
        close(fds[0]);demo_write=fds[1];return 1;
    }
    close(fds[1]);demo_read=fds[0];return 0;
}
Obj *r_zWaitPort(void){
    struct pollfd fd={demo_read,POLLIN,0};int port=0;
    if(poll(&fd,1,10000)<=0 || read(demo_read,&port,sizeof port)!=sizeof port || port<1 || port>65535)
        fail("demo listener unavailable");
    close(demo_read);return to_text(port);
}
N r_zEndDemo(void){
    int status=0;pid_t pid;
    do pid=waitpid(demo_child,&status,0);while(pid<0&&errno==EINTR);
    demo_child=0;
    if(pid<1||!WIFEXITED(status)||WEXITSTATUS(status)) fail("demo listener error");
    return 1;
}
#endif
