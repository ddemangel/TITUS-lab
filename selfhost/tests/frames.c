/* Exercise native frame ownership, fallbacks and guard storage in one process. */
#include "../runtime/rt.c"
#include <assert.h>
int main(int argc,char **argv){
    rt_start(argc,argv);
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
