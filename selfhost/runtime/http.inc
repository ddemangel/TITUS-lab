/* A deliberately small HTTP/1.1 profile. Numeric loopback, explicit origins,
   one message per connection, fixed lengths and no credential forwarding. */
#define TT_ORIGIN "http://127.0.0.1:"
#define TT_TLS_ORIGIN "https://127.0.0.1:"
static int secure_url(const char *s){return !strncmp(s,TT_TLS_ORIGIN,sizeof(TT_TLS_ORIGIN)-1);}
/* Local policy only. An incoming message can never raise this ceiling. */
static int http_limit(void){
    const char *v=getenv("TITUS_HTTP_MAX_BYTES");
    if (!v) return 1048576;
    if (!*v) fail("empty HTTP limit");
    int n=0;
    for (;*v;++v) {
        if (*v<'0'||*v>'9') fail("invalid HTTP limit");
        n=n*10+(*v-'0');
        if (n>16777216) fail("HTTP limit exceeds 16 MiB");
    }
    if (n<1024) fail("HTTP limit below 1024 bytes");
    return n;
}
#define HTTP_MAX http_limit()
static int local_port(const char *s,const char **path){
    int secure=secure_url(s);
    if(!secure && strncmp(s,TT_ORIGIN,sizeof(TT_ORIGIN)-1))return -1;
    const char *p=s+(secure?sizeof(TT_TLS_ORIGIN):sizeof(TT_ORIGIN))-1;
    if(!isdigit((unsigned char)*p)||(*p=='0'&&isdigit((unsigned char)p[1])))return -1;
    int port=0;
    while(isdigit((unsigned char)*p)){port=port*10+(*p++-'0');if(port>65535)return -1;}
    if(*p&&*p!='/')return -1;
    *path=p;
    if(strlen(p)>4096)return -1;
    for(;*p;++p)if((unsigned char)*p<=32||(unsigned char)*p>=127||strchr("#\\@",*p))return -1;
    return port;
}
N r_zOrigin(Obj *url,N listen_mode){
    const char *path=NULL;int p=local_port(url->bytes,&path);
    return p>=0&&(p||listen_mode)&&!*path&&strlen(url->bytes)==(size_t)url->len;
}
Obj *r_zResponse(N code,Obj *payload){
    if(code<200||code>599||payload->len>HTTP_MAX)return rt_string("500null");
    Obj *v=to_text(code);extend_text(v,payload->bytes,payload->len);return v;
}
N r_zRequest(Obj *o){return strcmp(o->bytes,"null")!=0;}
#include <time.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#undef TEXT
typedef intptr_t NetFd;
#define net_close closesocket
#define net_poll WSAPoll
#define net_count ULONG
static void net_stop(void){ WSACleanup(); }
static NetFd local_socket(void){
    static int initialized;
    if (!initialized) {
        WSADATA d;
        if (WSAStartup(MAKEWORD(2,2),&d)) return -1;
        if (atexit(net_stop)) { WSACleanup(); return -1; }
        initialized=1;
    }
    return (NetFd)socket(AF_INET,SOCK_STREAM,0);
}
static int net_interrupted(void){return WSAGetLastError()==WSAEINTR;}
static long long net_seconds(void){return (long long)(GetTickCount64()/1000);}
#else
#include <poll.h>
#include <strings.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
typedef int NetFd;
#define net_close close
#define net_poll poll
#define net_count nfds_t
static NetFd local_socket(void){return socket(AF_INET,SOCK_STREAM,0);}
static int net_interrupted(void){return errno==EINTR;}
static long long net_seconds(void){
    struct timespec t;
    return clock_gettime(CLOCK_MONOTONIC,&t) ? -1 : (long long)t.tv_sec;
}
#endif
enum { HTTP_SERVER=29,HTTP_FUTURE,HTTP_STREAM };
#include "tls.inc"
enum { PEERS=16, INGRESS_LIMIT=32*1024*1024 };
typedef struct {NetFd fd; SSL *tls;} Request;
typedef struct {char start[4160];Obj *body;} Message;
typedef struct {
    Request socket;
    Message msg;
    char head[16385];size_t got;
    int length;short events;
    long long since;
    const Principal *principal;
} Incoming;
typedef struct {
    NetFd fd;int port;Request active;N remaining;
    SSL_CTX *ctx;
    Directory roles;
    Incoming *queue[PEERS];
    int pending,cursor;
    size_t reserved;
} Server;
typedef struct {Obj *urls,*allow,*queue[4];N width,next;} Stream;
static N in_flight;
static Obj *network_error(const char *why){capture_fault(why);return rt_string("null");}
static int socket_limits(NetFd fd){
#ifdef _WIN32
    DWORD limit=5000;
#else
    struct timeval limit={5,0};
#endif
#ifdef SO_NOSIGPIPE
    int yes=1;
    if(setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&yes,sizeof yes))return 0;
#endif
    return !setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,(const char *)&limit,sizeof limit)
        && !setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,(const char *)&limit,sizeof limit);
}
static int write_all(NetFd fd,SSL *tls,const char *s,size_t n){
#ifdef MSG_NOSIGNAL
    const int flags=MSG_NOSIGNAL;
#else
    const int flags=0;
#endif
    while(n){
        ssize_t sent=tls?SSL_write(tls,s,(int)n):send(fd,s,n,flags);
        if(!tls&&sent<0&&net_interrupted())continue;
        if(sent<=0)return 0;
        s+=sent;n-=(size_t)sent;
    }
    return 1;
}
static struct sockaddr_in local_address(int port){
    struct sockaddr_in a={0};
    a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    return a;
}
static int allowed_target(Obj *url,Obj *allow,const char **path){
    if(strlen(url->bytes)!=(size_t)url->len)return 0;
    int port=local_port(url->bytes,path);
    if(port<=0)return 0;
    size_t len=(size_t)(*path-url->bytes);
    for(const char *s=allow->bytes;*s;){
        size_t n=strcspn(s,"\n");
        if(n==len&&!memcmp(s,url->bytes,len))return port;
        s+=n;if(*s)s++;
    }
    return 0;
}
static void close_request(void *p){
    Request *r=p;tls_finish(r->tls);net_close(r->fd);--in_flight;free(r);
}
Obj *r_zStart(Obj *url,Obj *body,Obj *allow){
    const char *path=NULL;int port=allowed_target(url,allow,&path);
    if(!port)return network_error("permission denied for network origin");
    if(in_flight>=16||body->len>HTTP_MAX)return network_error("HTTP request limit");
    char header[4500];
    int n=snprintf(header,sizeof header,
      "%s %s HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nAccept: application/json\r\n"
      "Content-Type: application/json\r\nContent-Length: %lld\r\nConnection: close\r\n\r\n",
      body->len?"POST":"GET",*path?path:"/",port,body->len);
    struct sockaddr_in addr=local_address(port);
    NetFd fd=local_socket();
    if(fd<0||!socket_limits(fd)||connect(fd,(struct sockaddr*)&addr,sizeof addr)||n<=0||n>=(int)sizeof header){
        if(fd>=0)net_close(fd);
        return network_error("local HTTP connection failed");
    }
    int secure=secure_url(url->bytes);
    SSL *tls=secure?tls_connect(fd,url->bytes,(size_t)(path-url->bytes)):NULL;
    if((secure&&!tls)||!write_all(fd,tls,header,n)||!write_all(fd,tls,body->bytes,(size_t)body->len)){
        SSL_free(tls);net_close(fd);
        return network_error("local HTTP request failed");
    }
    Obj *ticket=new_obj(HTTP_FUTURE);Request *r=grow(NULL,sizeof *r);
    r->fd=fd;r->tls=tls;ticket->opaque=r;ticket->destroy=close_request;++in_flight;
    return ticket;
}
static int parse_head(char *head,char *body,Message *msg,int port,int *length){
    *body=0;
    char *line=strstr(head,"\r\n");
    if(!line||line-head>=(ptrdiff_t)sizeof msg->start)return 400;
    *line=0;strcpy(msg->start,head);line+=2;
    int size=-1,host=0,json=0,ceiling=HTTP_MAX;
    while(line&&*line){
        char *next=strstr(line,"\r\n");if(next){*next=0;next+=2;}
        char *v=strchr(line,':');if(!v||v==line)return 400;
        *v++=0;
        for(char *p=line;*p;p++)if(!isalnum((unsigned char)*p)&&*p!='-')return 400;
        while(*v==' '||*v=='\t')++v;
        if(!strcasecmp(line,"Transfer-Encoding")||!strcasecmp(line,"Origin"))return 403;
        if(!strcasecmp(line,"Host")&&port){
            char expected[64];snprintf(expected,sizeof expected,"127.0.0.1:%d",port);
            if(host++||strcmp(v,expected))return 403;
        }
        if(!strcasecmp(line,"Content-Type")){
            if(json++||strncasecmp(v,"application/json",16)||(v[16]&&v[16]!=';'))return 415;
        }
        if(!strcasecmp(line,"Content-Length")){
            if(size>=0||!*v)return 400;
            size=0;
            while(*v){
                if(!isdigit((unsigned char)*v))return 400;
                size=size*10+(*v++-'0');if(size>ceiling)return 413;
            }
        }
        line=next;
    }
    if(port&&!host)return 403;
    int get=port&&!strncmp(msg->start,"GET ",4);
    if(get&&size>0)return 400;
    if(get)size=0;
    if(size<0||(!get&&!json))return 400;
    *length=size;return 0;
}
static int read_http(NetFd fd,SSL *tls,Message *msg,int port){
    char head[16385]={0};size_t got=0;
    char *body=NULL;
    long long begin=net_seconds(),now;
    if(begin<0)return 400;
    while(!(body=strstr(head,"\r\n\r\n"))){
        if((now=net_seconds())<0||now-begin>5||got>=sizeof(head)-1)return 400;
        ssize_t n=tls?SSL_read(tls,head+got,(int)(sizeof(head)-got-1)):recv(fd,head+got,sizeof(head)-got-1,0);
        if(n<=0||memchr(head+got,0,n))return 400;
        got+=n;head[got]=0;
    }
    int size;
    int error=parse_head(head,body,msg,port,&size);
    if(error)return error;
    body+=4;
    size_t bytes=got-(size_t)(body-head);
    if(bytes>(size_t)size)return 400;
    Obj *v=text_new(body,bytes);
    while(v->len<size){
        if((now=net_seconds())<0||now-begin>5){release(v);return 400;}
        size_t need=(size_t)(size-v->len);
        size_t take=need<sizeof head?need:sizeof head;
        ssize_t n=tls?SSL_read(tls,head,(int)take):recv(fd,head,take,0);
        if(n<=0){release(v);return 400;}
        extend_text(v,head,n);
    }
    if(memchr(v->bytes,0,v->len)||!pack_utf8((const unsigned char*)v->bytes,v->len)){release(v);return 400;}
    msg->body=v;return 0;
}
Obj *r_zAwait(Obj *ticket){
    if(ticket->kind!=HTTP_FUTURE||!ticket->opaque)return network_error("expected a pending request");
    Request *req=ticket->opaque;
    Message msg={0};int bad=read_http(req->fd,req->tls,&msg,0);
    close_request(req);ticket->opaque=NULL;ticket->destroy=NULL;
    if(bad)return network_error("invalid HTTP JSON response");
    int status=0;
    if((strncmp(msg.start,"HTTP/1.1 ",9)&&strncmp(msg.start,"HTTP/1.0 ",9))||
        sscanf(msg.start+9,"%3d",&status)!=1||status<100||status>599||
        (msg.start[12]&&msg.start[12]!=' ')){
        release(msg.body);return network_error("invalid HTTP status");
    }
    if(status<200||status>299){
        char err[32];snprintf(err,sizeof err,"HTTP %d",status);
        release(msg.body);return network_error(err);
    }
    Obj *out=r_zSafeData(msg.body);release(msg.body);return out;
}
Obj *r_zGet(Obj *url,Obj *body,Obj *allow){
    Obj *job=r_zStart(url,body,allow);
    if(caught[0])return job;
    Obj *out=r_zAwait(job);release(job);return out;
}
static void stream_free(void *p){
    Stream *s=p;
    for(int i=0;i<4;i++)release(s->queue[i]);
    release(s->urls);release(s->allow);free(s);
}
Obj *r_zStream(Obj *urls,N width,Obj *allow){
    if(width<1||width>4||urls->len>100000||width+in_flight>16)
        return network_error("expected a stream width from 1 to 4 within pending limit");
    const char *path;
    for(N i=0;i<urls->len;i++)
        if(!allowed_target(urls->items[i].o,allow,&path))return network_error("permission denied for stream origin");
    Stream *s=calloc(1,sizeof *s);if(!s)fail("out of memory");
    s->width=width;s->urls=rt_list();s->allow=retain(allow);
    for(N i=0;i<urls->len;i++)push_obj(s->urls,urls->items[i].o);
    Obj *out=new_obj(HTTP_STREAM);out->len=urls->len;out->opaque=s;out->destroy=stream_free;return out;
}
Obj *r_zNextHttp(Obj *iter,N at){
    if(iter->kind!=HTTP_STREAM)return network_error("expected a stream");
    Stream *s=iter->opaque;
    if(s->next!=at||at<0||at>=iter->len)return network_error("stream is single pass");
    Obj *empty=rt_string("");
    for(N i=at;i<at+s->width&&i<iter->len;++i){
        Obj **slot=s->queue+i%s->width;
        if(!*slot)*slot=r_zStart(s->urls->items[i].o,empty,s->allow);
        if(caught[0]){release(empty);return rt_string("null");}
    }
    release(empty);
    Obj **slot=s->queue+at%s->width;
    Obj *value=r_zAwait(*slot);release(*slot);*slot=NULL;++s->next;
    return value;
}
N r_zWaitAny(Obj *jobs){
    struct pollfd sockets[16];
    if(jobs->len<1||jobs->len>16){capture_fault("expected 1..16 requests");return 0;}
    for(N i=0;i<jobs->len;i++){
        Obj *ticket=jobs->items[i].o;
        if(ticket->kind!=HTTP_FUTURE||!ticket->opaque){capture_fault("request already consumed");return 0;}
        Request *r=ticket->opaque;
        if(r->tls && SSL_pending(r->tls))return i;
        sockets[i]=(struct pollfd){r->fd,POLLIN,0};
    }
    if(net_poll(sockets,(net_count)jobs->len,5000)>0)
        for(N i=0;i<jobs->len;i++)if(sockets[i].revents)return i;
    capture_fault("no response before timeout");return 0;
}
N r_zCancel(Obj *ticket){
    if(ticket->kind!=HTTP_FUTURE||!ticket->opaque){capture_fault("request already consumed");return 0;}
    close_request(ticket->opaque);ticket->opaque=NULL;ticket->destroy=NULL;return 1;
}
Obj *r_zMany(Obj *urls,Obj *allow){
    if(urls->len+in_flight>16)return network_error("too many pending requests");
    Obj *out=rt_list();if(!urls->len)return out;
    Obj *iterator=r_zStream(urls,urls->len<4?urls->len:4,allow);
    for(N i=0;i<urls->len&&!caught[0];++i){
        Obj *v=r_zNextHttp(iterator,i);push_obj(out,v);release(v);
    }
    release(iterator);
    if(caught[0]){release(out);return rt_list();}
    return out;
}
static void drop_incoming(Incoming *in){
    if(!in)return;
    SSL_free(in->socket.tls);net_close(in->socket.fd);release(in->msg.body);free(in);
}
static void server_free(void *p){
    Server *s=p;
    for(int i=0;i<PEERS;++i)drop_incoming(s->queue[i]);
    if(s->active.fd>=0){SSL_free(s->active.tls);net_close(s->active.fd);}
    SSL_CTX_free(s->ctx);
    if(s->fd>=0)net_close(s->fd);
    free(s);
}
Obj *r_zListen(Obj *url,N count){
    const char *path;
    if(!r_zOrigin(url,1)||count<0||count>100000)fail("invalid listener or request count");
    struct sockaddr_in a=local_address(local_port(url->bytes,&path));
    socklen_t len=sizeof a;
    NetFd fd=local_socket();
    if(fd<0||bind(fd,(struct sockaddr*)&a,sizeof a)||listen(fd,64)||getsockname(fd,(struct sockaddr*)&a,&len))
        fail("cannot bind local server");
    Server *s=grow(NULL,sizeof *s);
    memset(s,0,sizeof *s);
    s->fd=fd;s->active.fd=-1;s->port=ntohs(a.sin_port);s->remaining=count?count:-1;
    if(secure_url(url->bytes)){
        s->ctx=tls_context(1,url->bytes,(size_t)url->len);
        if(!s->ctx||!load_roles(&s->roles,getenv("TITUS_TLS_ROLES"))){
            server_free(s);fail("invalid HTTPS credentials, origin or role directory");
        }
    }
    Obj *v=new_obj(HTTP_SERVER);v->opaque=s;v->destroy=server_free;
    if(demo_write>=0){
        if(write(demo_write,&s->port,sizeof s->port)!=sizeof s->port)fail("no demo control pipe");
        close(demo_write);demo_write=-1;
    }else{
        printf("TITUS API %s://127.0.0.1:%d\n",s->ctx?"https":"http",s->port);fflush(stdout);
    }
    return v;
}
static void reply_frame(Server *s,int code,const char *data,size_t len){
    char header[320];
    int n=snprintf(header,sizeof header,
        "HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n",
        code,code<300?"OK":"Error",len);
    if(n>0&&n<(int)sizeof header&&write_all(s->active.fd,s->active.tls,header,n))write_all(s->active.fd,s->active.tls,data,len);
    tls_finish(s->active.tls);
    net_close(s->active.fd);s->active=(Request){-1,NULL};
}
static int nonblocking(NetFd fd,int on){
#ifdef _WIN32
    u_long flag=(u_long)on;
    return ioctlsocket(fd,FIONBIO,&flag)==0;
#else
    int flags=fcntl(fd,F_GETFL,0);
    return flags>=0 && fcntl(fd,F_SETFL,on?flags|O_NONBLOCK:flags&~O_NONBLOCK)==0;
#endif
}
static int would_block(void){
#ifdef _WIN32
    return WSAGetLastError()==WSAEWOULDBLOCK;
#else
    return errno==EAGAIN || errno==EWOULDBLOCK;
#endif
}
/* Only a complete, verified frame can enter a handler. A partial client
   owns a bounded slot, never the application's SQLite connection. */
static int tls_retry(Incoming *in,int rc){
    int e=SSL_get_error(in->socket.tls,rc);
    if(e!=SSL_ERROR_WANT_READ && e!=SSL_ERROR_WANT_WRITE)return -1;
    in->events=e==SSL_ERROR_WANT_WRITE?POLLOUT:POLLIN;
    return 0;
}
static int receive_one(Server *s,Incoming *in){
    SSL *tls=in->socket.tls;
    in->events=POLLIN;
    if(tls && !in->principal){
        ERR_clear_error();
        int rc=SSL_accept(tls);
        if(rc!=1)return tls_retry(in,rc);
        in->principal=tls_identity(tls,&s->roles);
        if(!in->principal)return 403;
    }
    do{
        char chunk[16384];
        size_t room=in->length<0?sizeof(in->head)-1-in->got:(size_t)(in->length-in->msg.body->len);
        if(!room)return 400;
        if(room>sizeof chunk)room=sizeof chunk;
        char *dest=in->length<0?in->head+in->got:chunk;
        ssize_t n;
        if(tls){
            ERR_clear_error();
            n=SSL_read(tls,dest,(int)room);
            if(n<=0)return tls_retry(in,(int)n);
        }else{
            n=recv(in->socket.fd,dest,room,0);
            if(n<0 && (would_block()||net_interrupted()))return 0;
            if(n<=0)return -1;
        }
        if(memchr(dest,0,(size_t)n))return 400;
        if(in->length<0){
            size_t old=in->got;
            in->got+=(size_t)n;in->head[in->got]=0;
            char *end=strstr(in->head+(old>3?old-3:0),"\r\n\r\n");
            if(end){
                int length=0;
                int error=parse_head(in->head,end,&in->msg,s->port,&length);
                if(error)return error;
                size_t received=in->got-(size_t)(end+4-in->head);
                if(received>(size_t)length)return 400;
                if((size_t)length>INGRESS_LIMIT-s->reserved)return 503;
                in->length=length;s->reserved+=(size_t)length;
                in->msg.body=text_new(end+4,received);
            }else if(in->got==sizeof(in->head)-1)return 400;
        }else extend_text(in->msg.body,chunk,n);
        if(in->length>=0 && in->msg.body->len==in->length)
            return pack_utf8((const unsigned char*)in->msg.body->bytes,in->length)?1:400;
    }while(tls && SSL_pending(tls)>0);
    return 0;
}
static void enqueue(Server *s,long long now){
    NetFd fd=accept(s->fd,NULL,NULL);
    if(fd<0){if(net_interrupted()||would_block())return;fail("cannot accept local request");}
    if(!socket_limits(fd)||!nonblocking(fd,1)){net_close(fd);return;}
    SSL *tls=s->ctx?tls_attach(s->ctx,fd):NULL;
    if(s->ctx && !tls){net_close(fd);return;}
    Incoming *in=grow(NULL,sizeof *in);
    /* Only the written range of the header is ever inspected. */
    in->msg=(Message){0};in->got=0;in->head[0]=0;in->principal=NULL;
    in->socket=(Request){fd,tls};
    in->since=now;in->events=POLLIN;in->length=-1;
    for(int i=0;i<PEERS;++i)if(!s->queue[i]){
        s->queue[i]=in;++s->pending;return;
    }
    drop_incoming(in);
}
static int next_message(Server *s,Message *msg,const Principal **principal){
    for(;;){
        struct pollfd f[PEERS+1];
        int slots[PEERS+1],n=0;
        for(int j=0;j<PEERS;++j){
            int index=(s->cursor+j)%PEERS;
            Incoming *in=s->queue[index];
            if(in){
                f[n]=(struct pollfd){in->socket.fd,in->events,0};slots[n++]=index;
            }
        }
        if(s->pending<PEERS && (s->remaining<0 || s->pending<s->remaining)){
            f[n]=(struct pollfd){s->fd,POLLIN,0};slots[n++]=-1;
        }
        int polled=net_poll(f,(net_count)n,s->pending?250:(s->remaining<0?-1:15000));
        if(polled<0 && net_interrupted())continue;
        if(polled<0 || (!polled && !s->pending))fail("local API timeout");
        long long now=net_seconds();
        if(now<0)fail("local clock error");
        for(int k=0;k<n;++k){
            int index=slots[k];
            if(index<0){
                if(f[k].revents&POLLIN)enqueue(s,now);
                else if(f[k].revents)fail("listener failed");
                continue;
            }
            Incoming *in=s->queue[index];
            int result=0;
            if(now-in->since>5)result=-1;
            else if(f[k].revents)result=receive_one(s,in);
            if(!result)continue;
            s->cursor=(index+1)%PEERS;
            s->queue[index]=NULL;--s->pending;
            if(in->length>=0)s->reserved-=(size_t)in->length;
            if(s->remaining>0)--s->remaining;
            if(result<0 || !nonblocking(in->socket.fd,0)){
                drop_incoming(in);return -1;
            }
            *msg=in->msg;*principal=in->principal;
            s->active=in->socket;free(in);
            return result==1?0:result;
        }
    }
}
Obj *r_zAccept(Obj *o){
    Server *s=o->opaque;
    while(s->remaining){
        Message msg={0};
        const Principal *principal=NULL;
        int error=next_message(s,&msg,&principal);
        if(error<0)continue;
        char method[8]={0},path[4100]={0},version[12]={0},extra;
        if(!error&&(sscanf(msg.start,"%7s %4099s %11s%c",method,path,version,&extra)!=3||
                    (strcmp(method,"POST")&&strcmp(method,"GET"))||path[0]!='/'||
                    (strcmp(version,"HTTP/1.1")&&strcmp(version,"HTTP/1.0"))))error=400;
        for(char *p=path;*p;++p)if((unsigned char)*p<=32||(unsigned char)*p>=127)error=400;
        Obj *body=NULL;
        if(!error){
            body=strcmp(method,"POST")?rt_string("null"):r_zSafeData(msg.body);
            if(caught[0]){caught[0]=0;error=400;}
        }
        release(msg.body);
        if(error){release(body);reply_frame(s,error,"null",4);continue;}
        Obj *v=rt_string("{\"method\":\"");
        extend_text(v,method,strlen(method));
        extend_text(v,"\",\"path\":",9);
        Obj *target=rt_string(path);
        json_quoted(v,target);release(target);
        extend_text(v,",\"body\":",8);
        extend_text(v,body->bytes,body->len);release(body);
        if(principal){
            char fields[144];
            int n=snprintf(fields,sizeof fields,",\"peer\":\"%s\",\"role\":\"%s\"",principal->fingerprint,principal->role);
            if(n<0||n>=(int)sizeof fields)fail("identity too long");
            extend_text(v,fields,(size_t)n);
        }
        byte_add(v,'}');return v;
    }
    return rt_string("null");
}
N r_zReply(Obj *o,Obj *packet){
    int code=(packet->bytes[0]-'0')*100+(packet->bytes[1]-'0')*10+packet->bytes[2]-'0';
    reply_frame(o->opaque,code,packet->bytes+3,packet->len-3);return 1;
}
N r_zStop(Obj *o){server_free(o->opaque);o->opaque=NULL;o->destroy=NULL;return 1;}
