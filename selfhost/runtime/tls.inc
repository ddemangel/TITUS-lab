/* Operator-bound mTLS for an exact loopback origin. Credentials never
   enter the TITUS program or a compiled image. Each peer is checked anew. */
#include <openssl/ssl.h>
#include <limits.h>
#ifndef _WIN32
#include <signal.h>
#endif
typedef struct { char fingerprint[65],role[33]; } Principal;
typedef struct { Principal accounts[64]; int count; } Directory;

static int load_roles(Directory *dir,const char *s){
    if(!s || !*s || strlen(s)>64*98)return 0;
    for(;;){
        if(dir->count>=64 || strspn(s,"0123456789abcdef")!=64 || s[64]!='=')return 0;
        Principal *p=dir->accounts+dir->count;
        memcpy(p->fingerprint,s,64);p->fingerprint[64]=0;
        for(int i=0;i<dir->count;i++)
            if(!strcmp(p->fingerprint,dir->accounts[i].fingerprint))return 0;
        s+=65;
        size_t len=strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
        if(!len || len>32)return 0;
        memcpy(p->role,s,len);p->role[len]=0;
        ++dir->count;s+=len;
        if(!*s)return 1;
        if(*s++!=',')return 0;
    }
}
static const Principal *tls_identity(SSL *tls,const Directory *dir){
    X509 *peer=SSL_get0_peer_certificate(tls);
    unsigned char hash[EVP_MAX_MD_SIZE];unsigned n=0;
    if(!peer || SSL_get_verify_result(tls)!=X509_V_OK ||
       X509_digest(peer,EVP_sha256(),hash,&n)!=1 || n!=32)return NULL;
    const char digits[]="0123456789abcdef";
    char id[65];
    for(unsigned i=0;i<n;++i){id[2*i]=digits[hash[i]>>4];id[2*i+1]=digits[hash[i]&15];}
    id[64]=0;
    for(int i=0;i<dir->count;++i)
        if(!strcmp(id,dir->accounts[i].fingerprint))return dir->accounts+i;
    return NULL;
}
static int no_prompt(char *buf,int size,int flag,void *arg){
    (void)buf;(void)size;(void)flag;(void)arg;return 0;
}
static SSL_CTX *tls_context(int server,const char *url,size_t length){
    const char *origin=getenv(server?"TITUS_TLS_SERVER_ORIGIN":"TITUS_TLS_CLIENT_ORIGIN");
    const char *ca=getenv(server?"TITUS_TLS_CLIENT_CA":"TITUS_TLS_SERVER_CA");
    const char *cert=getenv(server?"TITUS_TLS_SERVER_CERT":"TITUS_TLS_CLIENT_CERT");
    const char *path=getenv(server?"TITUS_TLS_SERVER_KEY":"TITUS_TLS_CLIENT_KEY");
    if(!origin || strlen(origin)!=length || memcmp(origin,url,length) ||
       !ca || !*ca || !cert || !*cert || !path || !*path)return NULL;
#if !defined(_WIN32) && !defined(SO_NOSIGPIPE)
    /* OpenSSL's socket BIO uses write(). Preserve custom signal handlers. */
    struct sigaction action;
    if(sigaction(SIGPIPE,NULL,&action))return NULL;
    if(action.sa_handler==SIG_DFL && signal(SIGPIPE,SIG_IGN)==SIG_ERR)return NULL;
#endif
    ERR_clear_error();
    int fd=key_input(path,65536);
    if(fd<0)return NULL;
    FILE *f=fdopen(fd,"rb");
    if(!f){close(fd);return NULL;}
    EVP_PKEY *key=PEM_read_PrivateKey(f,NULL,no_prompt,NULL);
    fclose(f);
    SSL_CTX *ctx=key?SSL_CTX_new(server?TLS_server_method():TLS_client_method()):NULL;
    int ok=ctx && SSL_CTX_set_min_proto_version(ctx,TLS1_3_VERSION)==1 &&
        SSL_CTX_load_verify_locations(ctx,ca,NULL)==1 &&
        SSL_CTX_use_certificate_chain_file(ctx,cert)==1 &&
        SSL_CTX_use_PrivateKey(ctx,key)==1 && SSL_CTX_check_private_key(ctx)==1;
    EVP_PKEY_free(key);
    if(!ok){SSL_CTX_free(ctx);ERR_clear_error();return NULL;}
    SSL_CTX_set_verify(ctx,SSL_VERIFY_PEER|(server?SSL_VERIFY_FAIL_IF_NO_PEER_CERT:0),NULL);
    SSL_CTX_set_session_cache_mode(ctx,SSL_SESS_CACHE_OFF);
    if(server && !SSL_CTX_set_num_tickets(ctx,0)){SSL_CTX_free(ctx);return NULL;}
    return ctx;
}
static SSL *tls_attach(SSL_CTX *ctx,NetFd fd){
    if(!ctx || fd<0 || fd>INT_MAX)return NULL;
    SSL *s=SSL_new(ctx);
    if(s && !SSL_set_fd(s,(int)fd)){SSL_free(s);s=NULL;}
    return s;
}
static SSL *tls_connect(NetFd fd,const char *url,size_t length){
    SSL_CTX *ctx=tls_context(0,url,length);
    SSL *tls=tls_attach(ctx,fd);
    SSL_CTX_free(ctx);
    if(tls && X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(tls),"127.0.0.1")==1 &&
       SSL_connect(tls)==1 && SSL_get0_peer_certificate(tls) &&
       SSL_get_verify_result(tls)==X509_V_OK)return tls;
    SSL_free(tls);ERR_clear_error();return NULL;
}
static void tls_finish(SSL *tls){
    if(tls){
        /* One connection per frame. Never wait for a second shutdown. */
        if(SSL_is_init_finished(tls))SSL_shutdown(tls);
        SSL_free(tls);
        ERR_clear_error();
    }
}
