/* Desktop profile: keep transaction hashes in the OS crypto library.
   Operations that need OpenSSL fail explicitly, never downgrade. */
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
typedef CC_SHA256_CTX EVP_MD_CTX;
static int os_init(EVP_MD_CTX *ctx){return CC_SHA256_Init(ctx);}
static int os_add(EVP_MD_CTX *ctx,const void *s,size_t n){
    return n<=UINT32_MAX && CC_SHA256_Update(ctx,s,(CC_LONG)n);
}
static int os_finish(EVP_MD_CTX *ctx,unsigned char *out){return CC_SHA256_Final(out,ctx);}
static void os_free(EVP_MD_CTX *ctx){free(ctx);}
#elif defined(_WIN32)
#include <io.h>
#include <direct.h>
#undef TEXT
typedef struct {void *algorithm,*hash;} EVP_MD_CTX;
extern int os_init(EVP_MD_CTX *);
extern int os_add(EVP_MD_CTX *,const void *,size_t);
extern int os_finish(EVP_MD_CTX *,unsigned char *);
extern void os_free(EVP_MD_CTX *);
extern int win_read(const char *);
extern int win_standalone(const char *,const char *,size_t,const char *,size_t,size_t,size_t);
extern char *win_self(void);
static char *win_absolute(const char *p, char *unused){
    char *s=_fullpath(NULL,p,0);
    if(s) for(char *j=s;*j;j++) if(*j=='\\')*j='/';
    return s;
}
#define realpath win_absolute
#define mkdir(p,m) _mkdir(p)
#define fsync _commit
#endif
#define EVP_MAX_MD_SIZE 32
static EVP_MD_CTX *EVP_MD_CTX_new(void){return calloc(1,sizeof(EVP_MD_CTX));}
#define EVP_DigestInit_ex(ctx,alg,engine) os_init(ctx)
#define EVP_DigestUpdate(ctx,data,len) os_add(ctx,data,len)
#define EVP_MD_CTX_free(ctx) os_free(ctx)
static int EVP_DigestFinal_ex(EVP_MD_CTX *c,unsigned char *out,unsigned int *n){
    *n=32;
    return os_finish(c,out);
}
static int os_hash(const void *p,size_t n,unsigned char *out,unsigned int *size){
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();
    if(!ctx)return 0;
    int ok=os_init(ctx)&&os_add(ctx,p,n)&&EVP_DigestFinal_ex(ctx,out,size);
    os_free(ctx);return ok;
}
#define EVP_Digest(p,n,out,size,kind,provider) os_hash(p,n,out,size)
static void unsupported_crypto(void){
    fail("this desktop preview has no OpenSSL provider for keys, signatures or encryption");
}
