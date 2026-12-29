/* File I/O is compiled only for programs that request persistent keys. */
#include <fcntl.h>
#include <openssl/pem.h>
#include <openssl/pkcs12.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *key_password(void) {
    const char *password = getenv("TITUS_KEY_PASSWORD");
    if (password && strlen(password) == 64) {
        size_t i = 0;
        for (; i < 64 && nibble(password[i]) >= 0; i++) {
        }
        if (i == 64)
            return password;
    }
    fail("set TITUS_KEY_PASSWORD to 32 random bytes in lowercase hex");
    return NULL;
}
static long long pq_save(const char *path, Obj *private_key) {
    const char *password = key_password();
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0)
        fail("cannot create key file; key file already exists or path denied");
    FILE *f = fdopen(fd, "wb");
    int ok = f &&
             PEM_write_PKCS8PrivateKey(f, private_key->opaque, EVP_aes_256_cbc(), password, 64,
                                       NULL, NULL) == 1 &&
             fflush(f) == 0 && fsync(fd) == 0;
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
    const char *password = key_password();
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || (st.st_mode & 077) ||
        st.st_uid != geteuid() || st.st_nlink != 1 || st.st_size > 65536)
        fail("cannot load encrypted key");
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
