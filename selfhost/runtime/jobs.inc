/* Compile and check every job before forking. The child uses the exact IR
   in memory; no reopening of program sources, no shell and no global pool. */
#ifdef _WIN32
N r_zDispatch(Obj *files,N limit){
    const char *pairs[512];
    if(limit<1 || limit>16 || files->len>512 || (files->len&1)) fail("invalid parallel job limit");
    for(N i=0;i<files->len;i++)pairs[i]=files->items[i].o->bytes;
    fflush(NULL);
    if(!win_dispatch(pairs,(int)files->len/2,(int)limit))fail("parallel group failed");
    return -1;
}
#else
N r_zDispatch(Obj *files,N limit){
    if(limit<1 || limit>16 || files->len>256) fail("invalid parallel job limit");
    fflush(NULL);
    for(N base=0;base<files->len;base+=limit){
        FILE *out[16]={0}, *err[16]={0};
        pid_t ids[16];
        int n=0, failed=0;
        for(;n<limit && base+n<files->len;++n){
            out[n]=tmpfile();
            err[n]=tmpfile();
            if(!out[n]||!err[n]){ failed=1;break; }
            ids[n]=fork();
            if(ids[n]<0){failed=1;break;}
            if(!ids[n]){
                if(dup2(fileno(out[n]),1)<0||dup2(fileno(err[n]),2)<0) _exit(125);
                for(int j=0;j<=n;j++){ fclose(out[j]); fclose(err[j]); }
                return base+n;
            }
        }
        for(int i=0;i<n;i++){
            int status=0;
            pid_t k;
            do k=waitpid(ids[i],&status,0);while(k<0 && errno==EINTR);
            if(k!=ids[i]||!WIFEXITED(status)||WEXITSTATUS(status)) {
                fprintf(stderr,"TITUS job %lld failed\n",base+i+1);
                failed=1;
            }
            for(int j=0;j<2;j++){
                FILE *src=j?err[i]:out[i], *dest=j?stderr:stdout;
                rewind(src);
                char buf[8192];
                size_t len;
                while((len=fread(buf,1,sizeof buf,src))) if(fwrite(buf,1,len,dest)!=len) failed=1;
                if(ferror(src)) failed=1;
                fclose(src);
            }
        }
        fflush(NULL);
        if(failed) fail("parallel group failed");
    }
    return -1;
}
#endif
N r_zDiagnostic(void){ json_diagnostics=1; return 1; }
/* Copy unescaped spans together, including long UTF-8 strings and
   encoded signatures. Keep the existing six-byte escape representation. */
static size_t json_plain_end(const char *s,size_t i,size_t n){
    while(i<n){
        unsigned char c=(unsigned char)s[i];
        if(c<32 || c=='"' || c=='\\')break;
        ++i;
    }
    return i;
}
Obj *r_zJsonEscape(Obj *s){
    Obj *out=rt_string("\"");
    size_t i=0,n=(size_t)s->len;
    while(i<n){
        size_t end=json_plain_end(s->bytes,i,n);
        if(end>i)extend_text(out,s->bytes+i,end-i);
        if(end==n)break;
        char b[7];
        snprintf(b,sizeof b,"\\u%04x",(unsigned char)s->bytes[end]);
        extend_text(out,b,6);
        i=end+1;
    }
    extend_text(out,"\"",1);
    return out;
}
