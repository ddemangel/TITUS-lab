/* Buffers are private to the compiler. Integer encoding is little endian.
   The instruction selector and branch resolution live in machine.titus. */
#include "image.h"
Obj *r_zBuffer(void) { return rt_string(""); }
N r_zPosition(Obj *o){ return o->len; }
N r_zBits(N x,N start,N mask){
    if(start<0 || start>63 || mask<0) fail("invalid bit range");
    return ((uint64_t)x>>start) & (uint64_t)mask;
}
N r_zPut(Obj *o,N value,N count){
    if(count < 1 || count > 8 || o->len+count>IMAGE_LIMIT) fail("native code capacity exceeded");
    char bytes[8];
    N at=o->len;
    for(N i=0;i<count;i++) bytes[i]=(char)((uint64_t)value>>(8*i));
    extend_text(o,bytes,count);
    return at;
}
N r_zPatch(Obj *o,N at,N value){
    if(at<0 || at>o->len-4) fail("invalid relocation");
    for(int i=0;i<4;i++) o->bytes[at+i]=(char)((uint64_t)value>>(8*i));
    return 1;
}
N r_zStringZ(Obj *o,Obj *s){
    if(s->len >= IMAGE_LIMIT-o->len) fail("literal capacity exceeded");
    extend_text(o,s->bytes,s->len+1);
    return o->len;
}
#define FULL(name) #name,
#define SERVICE(name) #name,
static const char *const services[]={
#include "services.def"
};
#undef SERVICE
#undef FULL
#define SERVICE(name) 0,
#define FULL(name) 1,
static const unsigned char needs_full[]={
#include "services.def"
};
#undef SERVICE
#undef FULL
N r_zSymbol(Obj *s){
    for(size_t i=0;i<sizeof(services)/sizeof(*services);i++)
        if(!strcmp(services[i],s->bytes)) return needs_full[i] ? -(N)i-1 : (N)i;
    fail("unknown runtime symbol");
    return -1;
}
Obj *r_zHost(void){
#if defined(__linux__) && defined(__x86_64__)
    return rt_string("linux-x86_64");
#elif defined(__linux__) && defined(__aarch64__)
    return rt_string("linux-arm64");
#elif defined(_WIN32)
    return rt_string("windows-x86_64");
#elif defined(__APPLE__) && defined(__aarch64__)
    return rt_string("macos-arm64");
#elif defined(__APPLE__) && defined(__x86_64__)
    return rt_string("macos-x86_64");
#else
    return rt_string("c11");
#endif
}
N r_zImage(Obj *code,Obj *dest,Obj *target){
    const char *name=target->bytes;
    static const char *names[]={"linux-x86_64","linux-arm64","macos-arm64","macos-x86_64","windows-x86_64"};
    int compact=0;
    for(size_t i=0;i<sizeof names/sizeof names[0];i++){
        size_t n=strlen(names[i]);
        if(!strncmp(name,names[i],n)&&!strcmp(name+n,"-small")){
            name=names[i];
            compact=code->len<=SMALL_LIMIT;
            break;
        }
    }
    int mach=!strcmp(name,"macos-arm64") || !strcmp(name,"macos-x86_64");
    int win=!strcmp(name,"windows-x86_64");
    if(!mach && !win && strcmp(name,"linux-x86_64") && strcmp(name,"linux-arm64"))
        fail("unsupported native target");
    Obj *kit=r_zAssets();
    extend_text(kit,"/",1);
    extend_text(kit,name,strlen(name));
    if(compact){
        size_t pos=kit->len;
        extend_text(kit,"-small.kit",10);
        if(access(kit->bytes,0)!=0){kit->len=pos;compact=0;}
        else kit->len-=4;
        kit->bytes[kit->len]=0;
    }
    extend_text(kit,".kit",4);
    Obj *data=file_data(kit,67108864);
    release(kit);
    const char *magic=compact?SMALL_MAGIC:IMAGE_MAGIC;
    const size_t capacity=compact?SMALL_LIMIT:IMAGE_LIMIT;
    if(data->len<60 || memcmp(data->bytes,magic,16)) fail("incompatible runtime kit");
    N prefix=0;
    for(int i=16;i<24;i++){
        int n=data->bytes[i]-'0';
        if(n<0||n>9) fail("invalid runtime header");
        prefix=prefix*10+n;
    }
    char *image=data->bytes+24;
    if(prefix<20 || prefix>data->len-44 || memcmp(image+prefix-16,magic,16)
        || memcmp(image+prefix,"END-",4) || memcmp(image+prefix+4,magic,16) || (win && memcmp(image,"MZ",2))
        || (mach && (memcmp(image,"\xcf\xfa\xed\xfe",4) ||
            image[4] != (!strcmp(name,"macos-arm64")?12:7)))
        || (!mach && !win && (memcmp(image,"\177ELF",4) ||
           (unsigned char)image[18] != (!strcmp(name,"linux-x86_64")?62:183)))
        || code->len<=0 || (size_t)code->len>capacity) fail("runtime target mismatch");
#ifdef _WIN32
    int ok=win_standalone(dest->bytes,code->bytes,code->len,image,prefix,
                          data->len-24-prefix,capacity);
#else
    char *tmp=grow(NULL,strlen(dest->bytes)+18);
    sprintf(tmp,"%s.titus-XXXXXX",dest->bytes);
    int fd=mkstemp(tmp);
    if(fd<0) fail("cannot create native output");
    FILE *stream=fdopen(fd,"wb");
    size_t tail=(size_t)(data->len-24-prefix);
    int ok=0;
    if(stream){
        ok=fwrite(image,1,prefix,stream)==(size_t)prefix &&
           fwrite(code->bytes,1,code->len,stream)==(size_t)code->len &&
           fseek(stream,prefix+capacity,SEEK_SET)==0 &&
           fwrite(image+prefix,1,tail,stream)==tail && !fflush(stream) && !fchmod(fd,0700);
        if(fclose(stream)) ok=0;
    } else close(fd);
#ifdef __APPLE__
    if(ok && mach){
        pid_t child=fork();
        if(child==0){
            execl("/usr/bin/codesign","codesign","-f","-s","-","--",tmp,(char*)NULL);
            _exit(127);
        }
        int status=0;
        ok=child>0 && waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0;
    }
#endif
    if(ok) ok=link(tmp,dest->bytes)==0;
    unlink(tmp);
    free(tmp);
#endif
    release(data);
    if(!ok) fail("choose a new output file on a writable volume");
    return 1;
}
/* Calls own their register slots until rt_finish. Objects returned to the
   caller are retained separately. The arena never moves a live frame. */
enum { FRAME_WORDS=4096 };
static TT_LOCAL N frames[FRAME_WORDS];
static TT_LOCAL size_t frame_top;
N *rt_frame(N n){
    if(n<0||n>65000) fail("native frame too large");
    rt_enter();
    size_t words=(size_t)n+2;
    if(words<=FRAME_WORDS-frame_top){
        N *block=frames+frame_top;
        frame_top+=words;
        block[0]=(N)words;
        memset(block+1,0,(words-1)*sizeof *block);
        return block+1;
    }
    N *heap=calloc(words,sizeof *heap);
    if(!heap)fail("native frame allocation failed");
    return heap+1; /* zero tag denotes individually owned storage */
}
N rt_finish(N *v,const char *map,N result){
    for(size_t i=0;map[i];i++) if(map[i]=='o') release((Obj *)(uintptr_t)v[i]);
    size_t words=(size_t)v[-1];
    if(!words)free(v-1);
    else{
        if(words>frame_top||v-1!=frames+frame_top-words)fail("native frame order");
        frame_top-=words;
    }
    --depth;
    return result;
}
N rt_product(N a,N b,N line){ return rt_times(a,b,(int)line); }
N rt_add_num(N a,N b,N line){ return rt_plus(a,b,(int)line); }
N rt_sub_num(N a,N b,N line){ return rt_minus(a,b,(int)line); }
