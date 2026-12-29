/* Independent integer oracle for the raw SIMD contract. Test scalar tails in reduction.titus. */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
typedef long long I;
extern I tt_squares_avx2(const I *, I);
extern I tt_dot_avx2(const I *, const I *, I);
static uint32_t state = 0x11d02;
static uint32_t next(void) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}
int main(void) {
    if (!__builtin_cpu_supports("avx2")) {
        puts("SKIP hardware AVX2 unavailable");
        return 0;
    }
    static const I outliers[] = {
        -32769,32768,LLONG_MIN,LLONG_MAX,4294967296LL,-4294967296LL,
        3037000499LL,-3037000500LL
    };
    I values[1024];
    for (int trial=0;trial<10000;trial++) {
        int n=32+4*(int)(next()%249);
        I sum=0;
        for(int i=0;i<n;++i) {
            I x=(I)(next()%65536)-32768;
            if(trial%41==0) x=-32768;
            if(trial%41==1) x=32767;
            values[i]=x;
            sum+=x*x;
        }
        if(trial%2) {
            int k=trial%5==1?0:trial%5==2?n-1:(int)(next()%(uint32_t)n);
            values[k]=outliers[next()%8];
            sum=-1;
        }
        if(tt_squares_avx2(values,n)!=sum) {
            fprintf(stderr,"AVX2 mismatch on trial %d, length %d\n",trial,n);
            return 1;
        }
    }
    puts("10000 AVX2 comparisons passed, including 5000 out-of-range inputs");
    I rhs[1024];
    for(int trial=0;trial<10000;trial++){
        int n=32+4*(int)(next()%249);
        I total=0;
        for(int i=0;i<n;++i){
            values[i]=(I)(next()%65536)-32768;
            rhs[i]=(I)(next()%65536)-32768;
            total+=values[i]*rhs[i];
        }
        if(trial%2){
            I *bad=trial%4==1?rhs:values;
            bad[next()%(uint32_t)n]=outliers[next()%8];
            total=LLONG_MIN;
        }
        if(tt_dot_avx2(values,rhs,n)!=total)return 2;
    }
    puts("10000 signed dot products checked, including 5000 rejected vector passes");
    return 0;
}
