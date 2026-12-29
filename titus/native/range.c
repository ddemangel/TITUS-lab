/* Sum [lo, hi). Use wide intermediates for the arithmetic series. Crossing
 * zero requires a second check at the minimum of the running total. */
static long long sum_range(long long lo, long long hi) {
    if (hi <= lo)
        return 0;
#if defined(__SIZEOF_INT128__)
    typedef __int128 Wide;
    Wide a = lo, b = hi;
    if (a < 0 && b > 0 && (-a) * (a - 1) / 2 < LLONG_MIN)
        fail("number too large");
    Wide total = (b - a) * (a + b - 1) / 2;
    if (total < LLONG_MIN || total > LLONG_MAX)
        fail("number too large");
    return (long long)total;
#else
    long long total = 0;
    for (long long i = lo; i < hi; ++i)
        total = add(total, i);
    return total;
#endif
}
