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

static int unhex(const char *text, Byte *out, size_t n) {
#ifdef TITUS_REUSE_PUBLIC
    /* One-based values keep the entire unassigned byte range invalid. */
    static const unsigned char value[256] = {
        ['0']=1,['1']=2,['2']=3,['3']=4,['4']=5,['5']=6,['6']=7,['7']=8,
        ['8']=9,['9']=10,['a']=11,['b']=12,['c']=13,['d']=14,['e']=15,['f']=16
    };
    for (size_t i=0;i<n;i++) {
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
    for (size_t i = 0; i < n; i++) {
        memcpy(o->bytes + off + 2*i, pairs + 2*raw[i], 2);
    }
    o->bytes[o->len] = 0;
    return o;
}
