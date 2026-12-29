/* Build-time only. Remove the empty code section from a new runtime image.
   The compiler needs neither a linker nor a C compiler once installed. */
#include "image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv) {
    if(argc != 3 || strlen(IMAGE_MAGIC)!=16) return 1;
    FILE *f=fopen(argv[1],"rb");
    if(!f || fseek(f,0,SEEK_END)) return 1;
    long n=ftell(f);
    if(n < IMAGE_LIMIT || n > 67108864L) return 1;
    rewind(f);
    char *buf=malloc(n);
    if(!buf || fread(buf,1,n,f)!=(size_t)n || fclose(f)) return 1;
    long offset=0;
    for(long i=16;i+IMAGE_LIMIT+20<=n;i++) {
        if(!memcmp(buf+i-16,IMAGE_MAGIC,16) && !memcmp(buf+i+IMAGE_LIMIT,"END-" IMAGE_MAGIC,20)){
            if(offset) return 2;
            offset=i;
        }
    }
    if(!offset) return 3;
    for(long i=0;i<IMAGE_LIMIT;i++) if(buf[offset+i]) return 4;
    FILE *out=fopen(argv[2],"wb");
    if(!out) return 5;
    fprintf(out,IMAGE_MAGIC "%08ld",offset);
    fwrite(buf,1,offset,out);
    fwrite(buf+offset+IMAGE_LIMIT,1,n-offset-IMAGE_LIMIT,out);
    free(buf);
    return ferror(out) || fclose(out);
}
