#ifndef TITUS_REDUCTION_H
#define TITUS_REDUCTION_H
#include <stdint.h>
#include <limits.h>

/* For n >= 32, k = floor(log2(n)) and b = 2^floor((62-k)/2).
   Then n*b*b < 2^63, b <= 2^28. Every signed product and prefix sum
   fits if the operands are in [-b,b). The bound is a power of two,
   so OR-ing the biased values checks all operands, including INT64_MIN.
   Never call clz on zero. */
static inline uint64_t tt_bound(uint64_t n) {
    if (n < 32 || n > INT64_MAX) return 0;
    unsigned leading = (unsigned)__builtin_clzll(n);
    return UINT64_C(1) << ((leading - 1) / 2);
}

/* The sum needs one factor instead of two. For n in [2^k, 2^(k+1)),
   b = 2^(62-k) gives n*b < 2^63 even if every input equals -b. */
static inline uint64_t tt_sum_bound(uint64_t n) {
    if (n < 32 || n > INT64_MAX) return 0;
    return UINT64_C(1) << (__builtin_clzll(n) - 1);
}

#if defined(TITUS_DESKTOP) || defined(TITUS_TEST_REDUCTION)
static inline int64_t tt_portable_sum(const Item *x, int64_t n, uint64_t bound) {
    uint64_t flags = 0, sum = 0;
    for (int64_t j = 0; j < n; ++j) {
        uint64_t a = (uint64_t)x[j].i;
        flags |= a + bound;
        sum += a;
    }
    if (flags >= 2 * bound) return INT64_MIN;
    return sum <= INT64_MAX ? (int64_t)sum : -1 - (int64_t)~sum;
}

/* The desktop compiler can vectorise these independent unsigned operations.
   All speculative arithmetic is defined even for invalid input. Only
   publish a result when every value satisfied the bound. */
static inline __attribute__((always_inline)) int64_t tt_portable_product(const Item *x, const Item *y,
                                         int64_t n, uint64_t bound, int64_t invalid) {
    uint64_t mask = 0, sum = 0;
#if defined(__clang__) && defined(__x86_64__)
#pragma clang loop vectorize_width(4) interleave_count(2)
#endif
    for (int64_t j = 0; j < n; ++j) {
        uint64_t a = (uint64_t)x[j].i, b = (uint64_t)y[j].i;
        mask |= (a + bound) | (b + bound);
        /* Sign-extend the lower 32 bits for widening multiplies. */
        int64_t l = (int64_t)((uint32_t)a ^ 0x80000000u) - INT64_C(2147483648);
        int64_t r = (int64_t)((uint32_t)b ^ 0x80000000u) - INT64_C(2147483648);
        sum += (uint64_t)(l * r);
    }
    if (mask >= bound * 2) return invalid;
    return sum <= INT64_MAX ? (int64_t)sum : -1 - (int64_t)~sum;
}
#if (defined(_WIN32) && defined(__x86_64__)) || defined(TITUS_TEST_REDUCTION)
/* Keep AVX2 in this function only. The Windows loader, compiler and
   portable fallback must run on older x64 machines. */
__attribute__((target("avx2"), noinline))
static int64_t tt_x64_product(const Item *x, const Item *y, int64_t n, uint64_t bound) {
    if (x==y) return tt_portable_product(x,x,n,bound,-1);
    return tt_portable_product(x,y,n,bound,LLONG_MIN);
}
#endif
#endif
#endif
