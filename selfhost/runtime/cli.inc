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
extern char *win_demo_home(const char *);
extern int win_demo_start(void);
extern int win_demo_port(void);
extern int win_demo_end(void);
Obj *r_zPrivate(void){
    unsigned char bytes[48];char hex[97];
    if(RAND_bytes(bytes,sizeof bytes)!=1)fail("demo random source unavailable");
    for(size_t i=0;i<sizeof bytes;i++)snprintf(hex+2*i,3,"%02x",bytes[i]);
    char *dir=win_demo_home(hex+64);
    hex[64]=0;
    int ok=dir&&!_putenv_s("TITUS_KEY_PASSWORD_FILE","")&&!_putenv_s("TITUS_KEY_PASSWORD",hex);
    OPENSSL_cleanse(bytes,sizeof bytes);OPENSSL_cleanse(hex,sizeof hex);
    if(!ok)fail("cannot prepare the local demo");
    return rt_string(dir);
}
N r_zForkDemo(void){
    if(!win_demo_start())fail("cannot start demo server");
    return 0;
}
Obj *r_zWaitPort(void){
    int port=win_demo_port();
    if(!port)fail("demo listener unavailable");
    return to_text(port);
}
N r_zEndDemo(void){
    if(!win_demo_end())fail("demo server failed");
    return 1;
}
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

/* EOF during an incomplete frame must not create a transaction. */
Obj *r_zLine(void){
    Obj *line=rt_string("");
    char buf[4096];
    size_t n=0;
    for(;;){
        int c=fgetc(stdin);
        if(c==EOF){
            if(ferror(stdin)||line->len||n)fail("incomplete input record");
            return line;
        }
        if(c=='\r'){
            if(fgetc(stdin)!='\n')fail("invalid record separator");
            c='\n';
        }
        if(c=='\n')break;
        if(!c||line->len+(N)n>=1048576)fail("invalid or oversized record");
        buf[n++]=(char)c;
        if(n==sizeof buf){extend_text(line,buf,n);n=0;}
    }
    if(n)extend_text(line,buf,n);
    if(!line->len||!pack_utf8((unsigned char*)line->bytes,line->len))fail("expected a nonempty UTF-8 record");
    return line;
}
N r_zLineReply(Obj *s){
    if(s->len>1048576||memchr(s->bytes,'\r',s->len)||memchr(s->bytes,'\n',s->len))
        fail("reply must fit on one line");
    rt_print(s);
    if(fflush(stdout))fail("cannot flush reply");
    return 1;
}
Obj *r_zIrBytes(Obj *s){
    static const char digits[]="0123456789ABCDEF";
    Obj *out=rt_string("");
    for(N i=0;i<=s->len;i++){
        unsigned char c=i<s->len?(unsigned char)s->bytes[i]:0;
        if(c>=32&&c<=126&&c!='"'&&c!='\\')extend_text(out,s->bytes+i,1);
        else{
            char esc[3]={'\\',digits[c>>4],digits[c&15]};
            extend_text(out,esc,3);
        }
    }
    return out;
}
