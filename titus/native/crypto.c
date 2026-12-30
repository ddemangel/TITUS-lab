/* Included only when compiling a PQ operation. OpenSSL owns all private key
 * objects. Hex is a transport encoding for public data and envelopes only. */
#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/core_names.h>
#include <openssl/params.h>
#include <openssl/opensslv.h>
#include <openssl/rand.h>
#if OPENSSL_VERSION_NUMBER < 0x30500000L
#error "TITUS post-quantum operations require OpenSSL 3.5+ headers and libcrypto"
#endif

static void free_key(void *p) { EVP_PKEY_free(p); }
static Obj *wrap_pair(EVP_PKEY *pkey, const char *alg) {
    Byte pub[DSA_PUB];
    size_t n = sizeof pub;
    if (!pkey || !EVP_PKEY_is_a(pkey, alg) || EVP_PKEY_get_raw_public_key(pkey, pub, &n) != 1 ||
        n != (strcmp(alg, SIGN_ALG) == 0 ? DSA_PUB : KEM_PUB))
        fail("post-quantum key unavailable; check OpenSSL provider");
    Obj *out = new_obj(RECORD), *priv = new_obj(PRIVATE_KEY), *public = hex_text("", pub, n);
    priv->opaque = pkey;
    priv->destroy = free_key;
    add_obj(out, priv);
    add_obj(out, public);
    release(priv);
    release(public);
    return out;
}

static Obj *pq_generate(const char *alg) {
    return wrap_pair(EVP_PKEY_Q_keygen(NULL, NULL, alg), alg);
}
static EVP_PKEY *pq_private(Obj *o, const char *alg) {
    if (!o || o->kind != PRIVATE_KEY || !EVP_PKEY_is_a(o->opaque, alg))
        fail("expected a matching private key");
    return o->opaque;
}
static EVP_PKEY *pq_public(Obj *o, const char *alg, size_t n) {
#ifdef TITUS_REUSE_PUBLIC
    if (o->kind == TEXT && o->opaque && o->destroy == free_key) {
        EVP_PKEY *cached = o->opaque;
        if (!EVP_PKEY_is_a(cached, alg) || EVP_PKEY_up_ref(cached) != 1)
            return NULL;
        return cached;
    }
#endif
    Byte raw[DSA_PUB];
    if (o->len != (long long)(2 * n) || !unhex(o->bytes, raw, n))
        return NULL;
    EVP_PKEY *pub = EVP_PKEY_new_raw_public_key_ex(NULL, alg, NULL, raw, n);
#ifdef TITUS_REUSE_PUBLIC
    /* Retain only the parsed public key, owned by its immutable text.
       No private handle, message, signature or verification result is cached. */
    if (pub && !o->opaque && EVP_PKEY_up_ref(pub) == 1) {
        o->opaque = pub;
        o->destroy = free_key;
    }
#endif
    return pub;
}

/* Share the provider method only. Each message gets its own operation
   context. Verification always sees the supplied signature and message. */
static CRYPTO_ONCE signature_once = CRYPTO_ONCE_STATIC_INIT;
static EVP_SIGNATURE *signature_method;
static void release_signature_method(void) {
    EVP_SIGNATURE_free(signature_method);
    signature_method = NULL;
}
static void select_signature_method(void) {
    EVP_SIGNATURE *method = EVP_SIGNATURE_fetch(NULL, SIGN_ALG, NULL);
    if (!method) return;
    if (atexit(release_signature_method)) {
        EVP_SIGNATURE_free(method);
        return;
    }
    signature_method = method;
}
static EVP_PKEY_CTX *signature_context(EVP_PKEY *key) {
    if (!key || !CRYPTO_THREAD_run_once(&signature_once, select_signature_method) ||
        !signature_method)
        return NULL;
    return EVP_PKEY_CTX_new_from_pkey(NULL, key, NULL);
}
static Obj *pq_sign(Obj *msg, Obj *private_key) {
    if (msg->len > MAX_MESSAGE)
        fail("message exceeds 16 MiB");
    EVP_PKEY_CTX *ctx = signature_context(pq_private(private_key, SIGN_ALG));
    Byte sig[SIG_LEN];
    size_t n = sizeof sig;
    int ok = ctx && EVP_PKEY_sign_message_init(ctx, signature_method, NULL) == 1 &&
             EVP_PKEY_sign(ctx, sig, &n, (const Byte *)msg->bytes, (size_t)msg->len) == 1 &&
             n == sizeof sig;
    EVP_PKEY_CTX_free(ctx);
    if (!ok)
        fail("signature failed");
    return hex_text("", sig, n);
}

static long long pq_verify(Obj *msg, Obj *signature, Obj *public_key) {
    if (msg->len > MAX_MESSAGE)
        fail("message exceeds 16 MiB");
    Byte sig[SIG_LEN];
    if (signature->len != SIG_LEN * 2 || !unhex(signature->bytes, sig, sizeof sig))
        return 0;
    EVP_PKEY *key = pq_public(public_key, SIGN_ALG, DSA_PUB);
    EVP_PKEY_CTX *ctx = signature_context(key);
    int ok = ctx && EVP_PKEY_verify_message_init(ctx, signature_method, NULL) == 1 &&
             EVP_PKEY_verify(ctx, sig, sizeof sig, (const Byte *)msg->bytes,
                             (size_t)msg->len) == 1;
    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(key);
    ERR_clear_error();
    return ok;
}

/* Derive a separate AES key for every encapsulation. The label and the
 * encapsulation are authenticated as associated data, in this order. */
#ifdef TITUS_FLOW
/* Resolve provider algorithms on the owner thread before starting workers.
   Use a fresh context and a fresh shared secret for every envelope. */
static EVP_KDF *hkdf_cached;
static EVP_CIPHER *gcm_cached;
static void drop_algorithms(void){
    EVP_KDF_free(hkdf_cached);
    EVP_CIPHER_free(gcm_cached);
    hkdf_cached=NULL;
    gcm_cached=NULL;
}
static void prepare_algorithms(void){
    if(!hkdf_cached){
        hkdf_cached=EVP_KDF_fetch(NULL,"HKDF",NULL);
        gcm_cached=EVP_CIPHER_fetch(NULL,"AES-256-GCM",NULL);
        if(!hkdf_cached||!gcm_cached||atexit(drop_algorithms)){
            drop_algorithms();
            fail("crypto provider unavailable");
        }
    }
}
#define TITUS_GCM (prepare_algorithms(),gcm_cached)
#else
#define TITUS_DIGEST EVP_sha256()
#define TITUS_GCM EVP_aes_256_gcm()
#endif
static int derive_key(const Byte shared[32], Byte key[32]) {
#ifdef TITUS_FLOW
    prepare_algorithms();
    EVP_KDF_CTX *ctx=EVP_KDF_CTX_new(hkdf_cached);
    OSSL_PARAM args[]={
        OSSL_PARAM_construct_utf8_string(OSSL_KDF_PARAM_DIGEST, "SHA256", 0),
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_KEY, (void *)shared, 32),
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_INFO, (void *)KDF_LABEL, sizeof(KDF_LABEL)-1),
        OSSL_PARAM_construct_end()
    };
    int ok=ctx && EVP_KDF_derive(ctx,key,32,args)==1;
    EVP_KDF_CTX_free(ctx);
    return ok;
#else
    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, NULL);
    size_t n = 32;
    int ok = ctx && EVP_PKEY_derive_init(ctx) > 0 &&
             EVP_PKEY_CTX_set_hkdf_md(ctx, TITUS_DIGEST) > 0 &&
             EVP_PKEY_CTX_set1_hkdf_key(ctx, shared, 32) > 0 &&
             EVP_PKEY_CTX_add1_hkdf_info(ctx, (const Byte *)KDF_LABEL, sizeof(KDF_LABEL) - 1) > 0 &&
             EVP_PKEY_derive(ctx, key, &n) > 0 && n == 32;
    EVP_PKEY_CTX_free(ctx);
    return ok;
#endif
}

static int gcm(int sealing, Byte *packet, const Byte *in, int n, Byte *out, const Byte *key) {
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    Byte *nonce = packet + KEM_CT, *tag = nonce + NONCE_LEN + n;
    int written = 0, last = 0;
    int ok = ctx && EVP_CipherInit_ex(ctx, TITUS_GCM, NULL, key, nonce, sealing) == 1 &&
             EVP_CipherUpdate(ctx, NULL, &written, (const Byte *)KDF_LABEL,
                              sizeof(KDF_LABEL) - 1) == 1 &&
             EVP_CipherUpdate(ctx, NULL, &written, packet, KEM_CT) == 1 &&
             EVP_CipherUpdate(ctx, out, &written, in, n) == 1 && written == n &&
             (sealing || EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, TAG_LEN, tag) == 1) &&
             EVP_CipherFinal_ex(ctx, out + written, &last) == 1 && last == 0 &&
             (!sealing || EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, TAG_LEN, tag) == 1);
    EVP_CIPHER_CTX_free(ctx);
    return ok;
}

static Obj *pq_encrypt(Obj *msg, Obj *public_key) {
    if (msg->len > MAX_MESSAGE)
        fail("message exceeds 16 MiB");
    EVP_PKEY *pub = pq_public(public_key, KEM_ALG, KEM_PUB);
    if (!pub)
        fail("invalid ML-KEM-768 public key");
    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_from_pkey(NULL, pub, NULL);
    Byte shared[32] = {0}, key[32] = {0};
    size_t enc_len = KEM_CT, secret_len = sizeof shared, total = (size_t)msg->len + OVERHEAD;
    Byte *packet = grow(NULL, total);
    int ok =
        ctx && EVP_PKEY_encapsulate_init(ctx, NULL) == 1 &&
        EVP_PKEY_encapsulate(ctx, packet, &enc_len, shared, &secret_len) == 1 &&
        enc_len == KEM_CT && secret_len == sizeof shared &&
        RAND_bytes(packet + KEM_CT, NONCE_LEN) == 1 && derive_key(shared, key) &&
        gcm(1, packet, (const Byte *)msg->bytes, (int)msg->len, packet + KEM_CT + NONCE_LEN, key);
    OPENSSL_cleanse(shared, sizeof shared);
    OPENSSL_cleanse(key, sizeof key);
    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(pub);
    Obj *result = ok ? hex_text(ENVELOPE_PREFIX, packet, total) : NULL;
    free(packet);
    if (!ok)
        fail("encryption failed");
    return result;
}

static Obj *pq_decrypt(Obj *envelope, Obj *private_key) {
    EVP_PKEY *priv = pq_private(private_key, KEM_ALG);
    long long digits = envelope->len - PREFIX_LEN;
    if (digits < 2 * OVERHEAD || digits > 2 * (MAX_MESSAGE + OVERHEAD) || digits % 2 ||
        memcmp(envelope->bytes, ENVELOPE_PREFIX, PREFIX_LEN))
        fail("decryption failed");
    size_t size = (size_t)digits / 2, n = size - OVERHEAD;
    Byte *packet = grow(NULL, size), *plain = grow(NULL, n + EVP_MAX_BLOCK_LENGTH);
    Byte shared[32] = {0}, key[32] = {0};
    size_t secret_len = sizeof shared;
    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_from_pkey(NULL, priv, NULL);
    int ok = unhex(envelope->bytes + PREFIX_LEN, packet, size) && ctx &&
             EVP_PKEY_decapsulate_init(ctx, NULL) == 1 &&
             EVP_PKEY_decapsulate(ctx, shared, &secret_len, packet, KEM_CT) == 1 &&
             secret_len == sizeof shared && derive_key(shared, key) &&
             gcm(0, packet, packet + KEM_CT + NONCE_LEN, (int)n, plain, key);
    EVP_PKEY_CTX_free(ctx);
    OPENSSL_cleanse(shared, sizeof shared);
    OPENSSL_cleanse(key, sizeof key);
    Obj *result = ok ? text_new((const char *)plain, (long long)n) : NULL;
    OPENSSL_cleanse(plain, n);
    free(plain);
    free(packet);
    if (!ok)
        fail("decryption failed");
    return result;
}
