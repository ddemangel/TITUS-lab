/* Reference arithmetic is signed 128-bit and independent of either kernel. */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
typedef long long I;
typedef union { I i; void *o; } Item;
#define TITUS_TEST_REDUCTION
#include "../runtime/reduction.h"
extern I tt_sum_avx2(const Item *, I, uint64_t);
extern I tt_squares_avx2(const Item *, I, uint64_t);
extern I tt_dot_avx2(const Item *, const Item *, I, uint64_t);
extern I tt_min_avx2(const Item *, I);
extern I tt_max_avx2(const Item *, I);
extern I tt_count_equal_avx2(const Item *, I, I);
static uint32_t state = 0x11d02;
static uint32_t next(void) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}
int main(void) {
    int avx = !!__builtin_cpu_supports("avx2");
    if (tt_bound(0) || tt_bound(31) || tt_bound(UINT64_MAX)) return 1;
    if (tt_sum_bound(0) || tt_sum_bound(31) || tt_sum_bound(UINT64_MAX)) return 7;
    for (int k = 5; k <= 62; ++k) {
        uint64_t hi = (UINT64_C(1) << (k+1)) - 1;
        uint64_t b = tt_sum_bound(hi);
        if (!b || (b & (b-1)) || b != tt_sum_bound(UINT64_C(1) << k)
            || (__int128)hi * b > INT64_MAX) return 8;
        uint64_t limit = tt_bound(hi);
        if (!limit || (limit & (limit - 1)) || limit != tt_bound(UINT64_C(1) << k)
            || (__int128)hi * limit * limit > INT64_MAX) return 2;
    }
    static const I outliers[] = {
        LLONG_MIN,LLONG_MAX,4294967296LL,-4294967296LL,
        3037000499LL,-3037000500LL
    };
    Item x[1024],y[1024];
    for (int trial=0; trial<10000; ++trial) {
        int n=32+4*(int)(next()%249);
        I b=(I)tt_bound(n);
        __int128 square=0, product=0;
        for(int i=0;i<n;++i) {
            I a=(I)(next()%(2*b))-b, c=(I)(next()%(2*b))-b;
            if(trial%41==0) { a=-b; c=b-1; }
            if(trial%41==1) { a=b-1; c=-b; }
            if(trial%41==2) { a=-b; c=-b; }
            x[i].i=a; y[i].i=c;
            square+=(__int128)a*a;
            product+=(__int128)a*c;
        }
        if (square>INT64_MAX || product>INT64_MAX || product<=INT64_MIN) return 3;
        if(trial%2) {
            int k=trial%5==1?0:trial%5==2?n-1:(int)(next()%(uint32_t)n);
            I bad=trial%8==1?b:trial%8==3?-b-1:outliers[next()%6];
            x[k].i=bad;
            square=-1;
            product=LLONG_MIN;
        }
        if(tt_portable_product(x,x,n,b,-1)!=square ||
            tt_portable_product(x,y,n,b,LLONG_MIN)!=product ||
            tt_portable_product(y,x,n,b,LLONG_MIN)!=product) return 4;
        if(avx && (tt_x64_product(x,x,n,b)!=square || tt_x64_product(x,y,n,b)!=product ||
                   tt_x64_product(y,x,n,b)!=product)) return 6;
        if(avx && (tt_squares_avx2(x,n,b)!=square || tt_dot_avx2(x,y,n,b)!=product ||
                   tt_dot_avx2(y,x,n,b)!=product)) {
            fprintf(stderr,"AVX2 mismatch on trial %d, length %d\n",trial,n);
            return 5;
        }
    }
    for (int trial=0; trial<10000; ++trial) {
        int n=32+4*(int)(next()%249);
        I b=(I)tt_sum_bound(n);
        __int128 total=0;
        for(int i=0;i<n;++i) {
            uint64_t u = ((uint64_t)next()<<32) | next();
            I a = (I)(u % (2*b)) - b;
            if(trial%41==0) a=-b;
            if(trial%41==1) a=b-1;
            x[i].i=a;
            total+=a;
        }
        if(total<=LLONG_MIN || total>LLONG_MAX) return 9;
        if(trial%2) {
            int k=trial%5==1?0:trial%5==2?n-1:(int)(next()%(uint32_t)n);
            x[k].i=trial%8==1?b:trial%8==3?-b-1:trial%8==5?LLONG_MAX:LLONG_MIN;
            total=LLONG_MIN;
        }
        if(tt_portable_sum(x,n,b)!=total || (avx && tt_sum_avx2(x,n,b)!=total)) return 10;
    }
    for(int trial=0;avx && trial<10000;trial++){
        int n=(1+next()%256)*4;
        I target=outliers[trial%6],lo=LLONG_MAX,hi=LLONG_MIN,same=0;
        for(int i=0;i<n;++i){
            I v=(int32_t)next();
            v=v*INT64_C(4294967296)+(I)next();
            if(next()%7==0)v=target;
            if(v<lo)lo=v;
            if(v>hi)hi=v;
            same+=v==target;
            x[i].i=v;
        }
        if(tt_min_avx2(x,n)!=lo || tt_max_avx2(x,n)!=hi || tt_count_equal_avx2(x,n,target)!=same)return 11;
    }
    puts("10000 sum cases passed against signed 128-bit reference and range rejection");
    puts("10000 square and 10000 dot cases passed for portable C, half outside the bound");
    puts(avx?"All 60000 cases passed for LLVM AVX2. Products also passed for x64 C AVX2":"SKIP hardware AVX2 unavailable");
    return 0;
}
