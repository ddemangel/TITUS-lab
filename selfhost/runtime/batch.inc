/* No shared mutable key or SQLite connection. Each block has a single owner.
   All slots retain the input ordering even when operations finish out of order. */
#include <pthread.h>
#include <stdatomic.h>
enum { BSIGN, BCHECK, BSEAL, BOPEN };
typedef struct {
    int op; Obj *xs,*proofs,*out;
    _Atomic(N) cursor;
    atomic_int bad;
} Batch;
typedef struct { Batch *job; Obj *key; size_t transferred; } Worker;
static void *batch_worker(void *arg){
    Worker *w=arg;
    Batch *b=w->job;
    /* Each worker starts with its own inactive thread-local guard. */
    if(setjmp(guard_target)){
        discard_guard();atomic_store(&b->bad,1);free_spares();return NULL;
    }
    while(!atomic_load(&b->bad)){
        N lo=atomic_fetch_add_explicit(&b->cursor,8,memory_order_relaxed);
        if(lo>=b->xs->len)break;
        N hi=lo+8>b->xs->len?b->xs->len:lo+8;
        for(N i=lo;i<hi;++i){
            Obj *input=b->xs->items[i].o;
            Item *result=&b->out->items[i];
            guard_active=true;
            if(b->op==BSIGN)result->o=pq_sign(input,w->key);
            if(b->op==BCHECK)result->i=pq_verify(input,b->proofs->items[i].o,w->key);
            if(b->op==BSEAL)result->o=pq_encrypt(input,w->key);
            if(b->op==BOPEN)result->o=pq_decrypt(input,w->key);
            guard_active=false;
            if(b->op!=BCHECK){
                result->o->tracker=0;
                used_slots=0;
                ++w->transferred;
            }
        }
    }
    guard_end(); free_spares();return NULL;
}
static Obj *batch_run(int op,Obj *xs,Obj *proofs,Obj *key,N n){
    if(n<1||n>16||xs->len>65536)fail("expected 1..16 workers and up to 65536 messages");
    if(proofs&&proofs->len!=xs->len)fail("different message and proof counts");
    if(!xs->len)return rt_list();
    size_t volume=0;
    for(N i=0;i<xs->len;++i){
        volume+=xs->items[i].o->len;
        if(op==BSEAL)volume+=xs->items[i].o->len+2*OVERHEAD+PREFIX_LEN;
        if(op==BSIGN)volume+=2*SIG_LEN;
        if(proofs)volume+=proofs->items[i].o->len;
        if(volume>256u*1024u*1024u)fail("use smaller batches");
    }
    /* A worker takes eight items at a time. Avoid launching idle threads. */
    if(n>(xs->len+7)/8)n=(xs->len+7)/8;
    if(op==BSEAL||op==BOPEN)prepare_algorithms();
    Obj *out=new_obj(op==BCHECK?INTS:OBJS);
    out->len=out->cap=xs->len;
    out->items=calloc((size_t)out->len,sizeof(Item));
    if(!out->items)fail("out of memory");
    Batch job={.op=op,.xs=xs,.proofs=proofs,.out=out,.cursor=0,.bad=0};
    Worker workers[16]={0};pthread_t threads[16];
    for(N i=0;i<n;++i){
        Obj *copy;
        if(op==BSIGN||op==BOPEN){
            /* The owner waits for all joins. Only the first worker borrows
               its key. Providers that do not implement dup can still process
               the entire queue serially, without exporting key material. */
            EVP_PKEY *original=pq_private(key,op==BSIGN?SIGN_ALG:KEM_ALG);
            copy=new_obj(PRIVATE_KEY);
            if(!i){
                if(EVP_PKEY_up_ref(original)!=1)fail("cannot retain key");
                copy->opaque=original;
            }else{
                copy->opaque=EVP_PKEY_dup(original);
                if(!copy->opaque){
                    ERR_clear_error();
                    release(copy);
                    n=i;
                    break;
                }
            }
            copy->destroy=free_key;
        }else copy=text_new(key->bytes,key->len);
        workers[i]=(Worker){&job,copy,0};
    }
    N started=0;
    while(started<n){
        if(pthread_create(&threads[started],NULL,batch_worker,&workers[started])){
            atomic_store(&job.bad,1);break;
        }
        started++;
    }
    for(N i=0;i<started;++i){
        if(pthread_join(threads[i],NULL))fail("cannot join worker");
        live_objects+=workers[i].transferred;
    }
    for(N i=0;i<n;++i)release(workers[i].key);
    if(atomic_load(&job.bad)){release(out);fail("batch failed, no partial result");}
    return out;
}
Obj *r_zSignBatch(Obj *x,Obj *k,N n){return batch_run(BSIGN,x,NULL,k,n);}
Obj *r_zCheckBatch(Obj *x,Obj *s,Obj *k,N n){return batch_run(BCHECK,x,s,k,n);}
Obj *r_zSealBatch(Obj *x,Obj *k,N n){return batch_run(BSEAL,x,NULL,k,n);}
Obj *r_zOpenBatch(Obj *x,Obj *k,N n){return batch_run(BOPEN,x,NULL,k,n);}
