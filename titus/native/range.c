/* Sum [lo, hi). When crossing zero the negative prefix can overflow
 * even if the final mathematical sum fits. */
static int range_total(long long lo, long long hi, long long *out) {
    *out = 0;
    if (hi <= lo) return 1;
#if defined(__SIZEOF_INT128__)
    typedef __int128 Wide;
    Wide a = lo, b = hi;
    if (a < 0 && b > 0 && (-a) * (a - 1) / 2 < LLONG_MIN) return 0;
    Wide total = (b - a) * (a + b - 1) / 2;
    if (total < LLONG_MIN || total > LLONG_MAX) return 0;
    *out = (long long)total;
#else
    for (long long i = lo; i < hi; ++i) {
        long long next;
        if (__builtin_add_overflow(*out, i, &next)) return 0;
        *out = next;
    }
#endif
    return 1;
}
static long long sum_range(long long lo, long long hi) {
    long long total;
    if (!range_total(lo, hi, &total)) fail("number too large");
    return total;
}
