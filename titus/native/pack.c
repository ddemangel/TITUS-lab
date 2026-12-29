/* TITUS text packets: tp1r:<plain> or tp1z:<8 hex length>:<hex zlib stream>.
 * This format is deliberately separate from encrypted envelopes. */
#ifndef _WIN32
#include <zlib.h>
#endif
enum { PACK_MAX = 16 * 1024 * 1024, PACK_MIN = 128 };
static const char pack_digits[] = "0123456789abcdef";
static int pack_digit(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
static bool pack_utf8(const unsigned char *p, size_t n) {
    for (size_t i = 0; i < n;) {
        unsigned char b = p[i++];
        if (b < 128) continue;
        if (b < 0xc2 || b > 0xf4) return false;
        int extra = b < 0xe0 ? 1 : b < 0xf0 ? 2 : 3;
        if ((size_t)extra > n - i) return false;
        unsigned char first = p[i];
        if ((b == 0xe0 && first < 0xa0) || (b == 0xed && first > 0x9f) ||
            (b == 0xf0 && first < 0x90) || (b == 0xf4 && first > 0x8f)) return false;
        for (int j = 0; j < extra; ++j)
            if ((p[i++] & 0xc0) != 0x80) return false;
    }
    return true;
}
#ifdef _WIN32
static Obj *pack_text(Obj *s){fail("zlib is unavailable on Windows preview");return NULL;}
static Obj *unpack_text(Obj *s){fail("zlib is unavailable on Windows preview");return NULL;}
#else
static Obj *pack_text(Obj *source) {
    if (source->len > PACK_MAX) fail("text exceeds 16 MiB");
    size_t n = (size_t)source->len;
    if (n >= PACK_MIN) {
        uLongf len = compressBound(n);
        Bytef *p = grow(NULL, len);
        int rc = compress2(p, &len, (Bytef *)source->bytes, n, Z_BEST_SPEED);
        Obj *out = NULL;
        if (rc == Z_OK && 14 + 2 * len < n) {
            out = new_obj(TEXT);
            out->len = (long long)(14 + 2 * len);
            out->bytes = grow(NULL, (size_t)out->len + 1);
            snprintf(out->bytes, 15, "tp1z:%08x:", (unsigned)n);
            for (size_t i = 0; i < len; ++i) {
                out->bytes[14 + 2*i] = pack_digits[p[i] >> 4];
                out->bytes[15 + 2*i] = pack_digits[p[i] & 15];
            }
            out->bytes[out->len] = 0;
        }
        free(p);
        if (rc != Z_OK) fail("compression failed");
        if (out) return out;
    }
    Obj *prefix = text_new("tp1r:", 5);
    Obj *out = concat(prefix, source);
    release(prefix);
    return out;
}
/* The caller owns the compressed bytes on every exit path. */
static Obj *pack_inflate(const Bytef *bytes, size_t compressed, uint32_t size) {
    Obj *out = new_obj(TEXT);
    out->len = size;
    out->bytes = grow(NULL, (size_t)size + 1);
    uLongf len = size;
    uLong used = (uLong)compressed;
    int rc = uncompress2((Bytef *)out->bytes, &len, bytes, &used);
    if (rc != Z_OK || len != size || used != compressed ||
        !pack_utf8((const unsigned char *)out->bytes, size)) {
        release(out);
        return NULL;
    }
    out->bytes[size] = 0;
    return out;
}
static Obj *unpack_text(Obj *packet) {
    const char *p = packet->bytes;
    size_t n = (size_t)packet->len;
    if (n > PACK_MAX + 5 || n < 5) fail("invalid text packet");
    if (!memcmp(p, "tp1r:", 5)) {
        if (!pack_utf8((const unsigned char *)p + 5, n - 5)) fail("invalid text packet");
        return text_new(p + 5, (long long)n - 5);
    }
    if (n < 16 || memcmp(p, "tp1z:", 5) || p[13] != ':' || n % 2)
        fail("invalid text packet");
    uint32_t size = 0;
    for (int j = 5; j < 13; ++j) {
        int d = pack_digit((unsigned char)p[j]);
        if (d < 0) fail("invalid text packet");
        size = size * 16 + (unsigned)d;
    }
    if (size > PACK_MAX || size < PACK_MIN || n >= size) fail("invalid text packet");
    size_t compressed = (n - 14) / 2;
    Bytef *bytes = grow(NULL, compressed);
    size_t i = 0;
    for (; i < compressed; ++i) {
        int a = pack_digit((unsigned char)p[14 + 2*i]);
        int b = pack_digit((unsigned char)p[15 + 2*i]);
        if (a < 0 || b < 0) break;
        bytes[i] = (Bytef)(16*a + b);
    }
    Obj *out = i == compressed ? pack_inflate(bytes, compressed, size) : NULL;
    free(bytes);
    if (!out) fail("invalid text packet");
    return out;
}
#endif
