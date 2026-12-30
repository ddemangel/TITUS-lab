#define SIGN_ALG "ML-DSA-65"
#define KEM_ALG "ML-KEM-768"
#define ENVELOPE_PREFIX "titus1."
#define KDF_LABEL "TITUS/1:ML-KEM-768+HKDF-SHA256+AES-256-GCM"
enum {
    DSA_PUB = 1952,
    KEM_PUB = 1184,
    SIG_LEN = 3309,
    MAX_MESSAGE = 16 * 1024 * 1024,
    KEM_CT = 1088,
    NONCE_LEN = 12,
    TAG_LEN = 16,
    OVERHEAD = KEM_CT + NONCE_LEN + TAG_LEN,
    PREFIX_LEN = sizeof(ENVELOPE_PREFIX) - 1
};
typedef unsigned char Byte;

static int nibble(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

/* Only public transport data uses this conversion. Keep the scalar
   reference for small tails and hosts without SSE2. Both decoders accept
   exactly 0..9 and a..f. They do not consume partial vectors. */
#if defined(TITUS_REUSE_PUBLIC) && defined(__SSE2__)
#include <emmintrin.h>
static inline __m128i hex_chars(__m128i x){
    __m128i letters=_mm_cmpgt_epi8(x,_mm_set1_epi8(9));
    __m128i dot=_mm_and_si128(letters,_mm_set1_epi8('a'-'0'-10));
    return _mm_add_epi8(_mm_add_epi8(x,_mm_set1_epi8('0')),dot);
}
static inline __m128i decoded_pairs(__m128i x,__m128i *valid){
    __m128i digits=_mm_and_si128(_mm_cmpgt_epi8(x,_mm_set1_epi8('0'-1)),
                                 _mm_cmpgt_epi8(_mm_set1_epi8('9'+1),x));
    __m128i letters=_mm_and_si128(_mm_cmpgt_epi8(x,_mm_set1_epi8('a'-1)),
                                  _mm_cmpgt_epi8(_mm_set1_epi8('f'+1),x));
    *valid=_mm_and_si128(*valid,_mm_or_si128(digits,letters));
    __m128i bias=_mm_and_si128(letters,_mm_set1_epi8('a'-'0'-10));
    __m128i v=_mm_sub_epi8(_mm_sub_epi8(x,_mm_set1_epi8('0')),bias);
    return _mm_or_si128(_mm_and_si128(_mm_slli_epi16(v,4),_mm_set1_epi16(240)),
                        _mm_srli_epi16(v,8));
}
#endif

static int unhex(const char *text, Byte *out, size_t n) {
#ifdef TITUS_REUSE_PUBLIC
    /* One-based values keep the entire unassigned byte range invalid. */
    static const unsigned char value[256] = {
        ['0']=1,['1']=2,['2']=3,['3']=4,['4']=5,['5']=6,['6']=7,['7']=8,
        ['8']=9,['9']=10,['a']=11,['b']=12,['c']=13,['d']=14,['e']=15,['f']=16
    };
    size_t i=0;
#ifdef __SSE2__
    __m128i valid=_mm_set1_epi8(-1);
    for(;i+16<=n;i+=16){
        __m128i a=decoded_pairs(_mm_loadu_si128((const __m128i *)(text+2*i)),&valid);
        __m128i b=decoded_pairs(_mm_loadu_si128((const __m128i *)(text+2*i+16)),&valid);
        _mm_storeu_si128((__m128i *)(out+i),_mm_packus_epi16(a,b));
    }
    if(_mm_movemask_epi8(valid)!=65535)return 0;
#endif
    for (;i<n;i++) {
        unsigned a=value[(unsigned char)text[2*i]],b=value[(unsigned char)text[2*i+1]];
        if (!a || !b) return 0;
        out[i]=(Byte)(((a-1)<<4)|(b-1));
    }
#else
    for (size_t i = 0; i < n; i++) {
        int a = nibble(text[2 * i]), b = nibble(text[2 * i + 1]);
        if (a < 0 || b < 0)
            return 0;
        out[i] = (Byte)((a << 4) | b);
    }
#endif
    return 1;
}

static Obj *hex_text(const char *prefix, const Byte *raw, size_t n) {
    /* Public transport bytes only. memcpy keeps the pair unaligned and endian-neutral. */
    static const char pairs[] =
        "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"
        "202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f"
        "404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f"
        "606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f"
        "808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f"
        "a0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebf"
        "c0c1c2c3c4c5c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedf"
        "e0e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6f7f8f9fafbfcfdfeff";
    size_t off = strlen(prefix);
    Obj *o = new_obj(TEXT);
    o->len = (long long)(off + 2 * n);
    o->bytes = grow(NULL, off + 2 * n + 1);
    memcpy(o->bytes, prefix, off);
    size_t i=0;
#if defined(TITUS_REUSE_PUBLIC) && defined(__SSE2__)
    const __m128i mask=_mm_set1_epi8(15);
    for(;i+16<=n;i+=16){
        __m128i block=_mm_loadu_si128((const __m128i *)(raw+i));
        __m128i lo=hex_chars(_mm_and_si128(block,mask));
        __m128i hi=hex_chars(_mm_and_si128(_mm_srli_epi16(block,4),mask));
        _mm_storeu_si128((__m128i *)(o->bytes+off+2*i),_mm_unpacklo_epi8(hi,lo));
        _mm_storeu_si128((__m128i *)(o->bytes+off+2*i+16),_mm_unpackhi_epi8(hi,lo));
    }
#endif
    for (;i<n;++i) {
        memcpy(o->bytes + off + 2*i, pairs + 2*raw[i], 2);
    }
    o->bytes[o->len] = 0;
    return o;
}
