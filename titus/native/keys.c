/* File I/O is compiled only for programs that request persistent keys. */
#include <fcntl.h>
#include <openssl/pem.h>
#include <openssl/pkcs12.h>
#include <sys/stat.h>
#include <unistd.h>

/* Accept one owner-only, regular file or the legacy environment value.
 * Read afresh for each use so rotation needs no global secret cache. */
static int key_input(const char *path, long maximum) {
#ifdef _WIN32
    int fd = win_key(path, 0);
#else
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
#endif
    struct stat st;
    if (fd < 0) return -1;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 0 || st.st_size > maximum
#ifndef _WIN32
        || st.st_uid != geteuid() || (st.st_mode & 077) || st.st_nlink != 1
#endif
    ) {
        close(fd);
        return -1;
    }
    return fd;
}
static void key_password(char out[65]) {
    const char *path = getenv("TITUS_KEY_PASSWORD_FILE");
    const char *direct = getenv("TITUS_KEY_PASSWORD");
    if (path && direct) fail("choose exactly one key password source");
    char buf[67] = {0};
    int ok = 0;
    if (path) {
        int fd = key_input(path, 66);
        FILE *f = fd < 0 ? NULL : fdopen(fd, "rb");
        if (f) {
            size_t n = fread(buf, 1, sizeof buf, f);
            ok = feof(f) && !ferror(f) && (n == 64 || (n == 65 && buf[64]=='\n')
                   || (n == 66 && buf[64]=='\r' && buf[65]=='\n'));
            fclose(f);
        } else if (fd >= 0) close(fd);
    } else if (direct && strlen(direct) == 64) {
        memcpy(buf, direct, 64);
        ok = 1;
    }
    for (int i=0; i<64; i++) ok &= nibble(buf[i]) >= 0;
    if (ok) { memcpy(out, buf, 64); out[64]=0; }
    OPENSSL_cleanse(buf, sizeof buf);
    if (!ok) fail("set TITUS_KEY_PASSWORD_FILE or TITUS_KEY_PASSWORD to 32 random bytes in lowercase hex");
}
static long long pq_save(const char *path, Obj *private_key) {
    char password[65];
    key_password(password);
#ifdef _WIN32
    int fd = win_key(path, 1);
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
#endif
    if (fd < 0) {
        OPENSSL_cleanse(password, sizeof password);
        fail("cannot create key file; key file already exists or path denied");
    }
    FILE *f = fdopen(fd, "wb");
    int ok = f &&
             PEM_write_PKCS8PrivateKey(f, private_key->opaque, EVP_aes_256_cbc(), password, 64,
                                       NULL, NULL) == 1 &&
             fflush(f) == 0 && fsync(fd) == 0;
    OPENSSL_cleanse(password, sizeof password);
    if (f) {
        if (fclose(f) != 0)
            ok = 0;
    } else
        close(fd);
    if (!ok) {
        unlink(path);
        fail("cannot save encrypted key");
    }
    return 1;
}
static Obj *pq_load(const char *path, const char *alg) {
    char password[65];
    key_password(password);
    int fd = key_input(path, 65536);
    if (fd < 0) {
        OPENSSL_cleanse(password, sizeof password);
        fail("cannot load encrypted key");
    }
    FILE *f = fdopen(fd, "rb");
    char header[64] = {0};
    EVP_PKEY *key = NULL;
    if (f && fgets(header, sizeof header, f) &&
        strcmp(header, "-----BEGIN ENCRYPTED PRIVATE KEY-----\n") == 0) {
        rewind(f);
        X509_SIG *pem = PEM_read_PKCS8(f, NULL, NULL, NULL);
        PKCS8_PRIV_KEY_INFO *info = pem ? PKCS8_decrypt(pem, password, 64) : NULL;
        if (info)
            key = EVP_PKCS82PKEY(info);
        PKCS8_PRIV_KEY_INFO_free(info);
        X509_SIG_free(pem);
    }
    if (f)
        fclose(f);
    else
        close(fd);
    OPENSSL_cleanse(password, sizeof password);
    if (!key || !EVP_PKEY_is_a(key, alg)) {
        EVP_PKEY_free(key);
        fail("cannot load encrypted key");
    }
    return wrap_pair(key, alg);
}

/* PyCA and OpenSSL both accept the seed-only PKCS#8 representation.
 * Configure it before the single-threaded main program generates any keys. */
#include <openssl/provider.h>
static OSSL_PROVIDER *key_provider(void) {
    OSSL_PROVIDER *provider = OSSL_PROVIDER_load(NULL, "default");
    if (!provider ||
        !OSSL_PROVIDER_add_conf_parameter(provider, "ml-dsa.output_formats", "seed-only") ||
        !OSSL_PROVIDER_add_conf_parameter(provider, "ml-kem.output_formats", "seed-only"))
        fail("cannot select interoperable PKCS#8 encoding");
    return provider;
}
