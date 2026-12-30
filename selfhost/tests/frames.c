/* Exercise native frame ownership, fallbacks and guard storage in one process. */
#include "../runtime/rt.c"
#include <assert.h>
int main(int argc,char **argv){
    rt_start(argc,argv);
    /* Public transport data. Compare every byte, tail and invalid symbol
       against scalar conversion, even at unaligned prefix offsets. */
    Byte raw[289],decoded[290];
    for(size_t i=0;i<sizeof raw;i++)raw[i]=(Byte)i;
    for(size_t n=0;n<=sizeof raw;n++){
        Obj *hex=hex_text("titus1.",raw,n);
        char *data=hex->bytes+7;
        assert(hex->len==(N)(7+2*n) && !data[2*n]);
        for(size_t i=0;i<n;i++){
            assert(nibble(data[2*i])==(raw[i]>>4));
            assert(nibble(data[2*i+1])==(raw[i]&15));
        }
        assert(unhex(data,decoded+1,n) && !memcmp(raw,decoded+1,n));
        release(hex);
    }
    char valid[66];
    memset(valid,'0',sizeof valid);
    for(size_t i=0;i<sizeof valid;i++){
        for(int ch=0;ch<256;ch++){
            valid[i]=(char)ch;
            assert(unhex(valid,decoded,sizeof valid/2)==(nibble((char)ch)>=0));
        }
        valid[i]='0';
    }
    puts("Transport byte, alignment, length and alphabet parity passed");
    for(int count=0;count<200;count++){
        N *parent=rt_frame(10);
        assert(frame_top==12 && parent[0]==0);
        parent[0]=555;
        N *big=rt_frame(5100);
        assert(frame_top==12&&big[5100]==0);
        big[5000]=3;
        N *nested=rt_frame(4082);
        assert(frame_top==FRAME_WORDS);
        N *last=rt_frame(0);
        rt_finish(last,"",0);
        assert(rt_finish(nested,"",20)==20);
        assert(frame_top==12&&big[5000]==3);
        rt_finish(big,"",0);
        assert(parent[0]==555);
        rt_finish(parent,"",0);
        assert(frame_top==0&&depth==0);
    }
    for(volatile int attempt=0;attempt<50;attempt++){
        if(setjmp(guard_target)){
            discard_guard();
            assert(!guard_active&&used_slots==0&&tracked==NULL&&live_objects==0);
            release(r_zError());
            continue;
        }
        guard_active=true;
        for(int i=0;i<100;i++){
            Obj *p=rt_string("scratch");
            if(i%3==0)release(p);
        }
        assert(used_slots==100&&tracked!=local_tracking);
        fail("test rollback");
    }
    rt_close();
    puts("Native frame arena, heap fallback and guarded spill passed");
    return 0;
}
