/* Local SQLite receipts. Keep the byte framing identical to sql._fingerprint. */
#include <openssl/evp.h>

static EVP_MD_CTX *once_hash_new(void) {
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    if (!ctx || EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) != 1)
        fail("cannot initialize receipt digest");
    return ctx;
}
static void once_frame(EVP_MD_CTX *ctx, char tag, const char *value, size_t n) {
    char header[40];
    int length = snprintf(header, sizeof header, "%c%zu:", tag, n);
    if (length <= 0 || (size_t)length >= sizeof header ||
        EVP_DigestUpdate(ctx, header, (size_t)length) != 1 ||
        EVP_DigestUpdate(ctx, value, n) != 1)
        fail("cannot update receipt digest");
}
static void once_text(EVP_MD_CTX *ctx, Obj *value) {
    once_frame(ctx, 'T', value->bytes, (size_t)value->len);
}
static void once_int(EVP_MD_CTX *ctx, long long value) {
    char buffer[32];
    int n = snprintf(buffer, sizeof buffer, "%lld", value);
    once_frame(ctx, 'I', buffer, (size_t)n);
}

/* Each connection owns this fixed set of private statements. Never place
   them in the application cache. Reset even on a caught database error. */
static const char *const receipt_sql[RECEIPT_SLOTS]={
    "BEGIN IMMEDIATE",
    "CREATE TABLE IF NOT EXISTS main.__titus_once_v1 ("
        "scope TEXT NOT NULL, request TEXT NOT NULL, fingerprint TEXT NOT NULL,"
        "PRIMARY KEY(scope,request)) WITHOUT ROWID",
    "SELECT fingerprint FROM main.__titus_once_v1 WHERE scope=? AND request=?",
    "INSERT INTO main.__titus_once_v1(scope,request,fingerprint) VALUES(?,?,?)",
    "COMMIT"
};
static sqlite3 *once_active;
static long long once_db;
static sqlite3_stmt *receipt_busy;
static sqlite3_stmt *receipt_start(int slot){
    if(receipt_busy)fail("nested receipt statement");
    sqlite3_stmt **p=&dbs[once_db].receipt[slot];
    sqlite3 *con=dbs[once_db].con;
    if(!*p && sqlite3_prepare_v2(con,receipt_sql[slot],-1,p,NULL)!=SQLITE_OK)
        fail(sqlite3_errmsg(con));
    return receipt_busy=*p;
}
static void receipt_finish(void){
    sqlite3_stmt *s=receipt_busy;
    receipt_busy=NULL;
    int status=sqlite3_reset(s);
    if(sqlite3_clear_bindings(s)!=SQLITE_OK || status!=SQLITE_OK)fail("cannot reset receipt statement");
}
static void receipt_run(int slot){
    sqlite3_stmt *s=receipt_start(slot);
    if(sqlite3_step(s)!=SQLITE_DONE)fail(sqlite3_errmsg(dbs[once_db].con));
    receipt_finish();
}
static void once_abort(void) {
    if(receipt_busy){
        sqlite3_reset(receipt_busy);
        sqlite3_clear_bindings(receipt_busy);
        receipt_busy=NULL;
    }
    if (once_active)sqlite3_exec(once_active,"ROLLBACK",NULL,NULL,NULL);
    once_active=NULL;
    once_internal=false;
}
static void once_commit(void) {
    receipt_run(RECEIPT_COMMIT);
    dbs[once_db].receipt_ready=true;
    once_active=NULL;
}
static void once_check(long long db) {
    if (sqlite3_changes(dbs[db].con) != 1)
        fail("once expected one affected row");
}
static void once_id(Obj *value) {
    if (value->len < 1 || value->len > 256 || memchr(value->bytes, 0, (size_t)value->len))
        fail("once IDs must be 1..256 UTF-8 bytes without NUL");
}
/* A finalized receipt is immutable. A miss is only a hint until the
   writer lock is held and the exact fingerprint is checked again. */
static bool receipt_lookup(long long db,Obj *scope,Obj *request,const char *hex){
    sqlite3_stmt *s=receipt_start(RECEIPT_FIND);
    bind_text(s,1,scope);
    bind_text(s,2,request);
    bool found=sql_step(db,s);
    bool match=true;
    if(found){
        const unsigned char *old=sqlite3_column_text(s,0);
        match=old && sqlite3_column_bytes(s,0)==64 && !memcmp(old,hex,64);
    }
    receipt_finish();
    if(!match)fail("once conflict: same ID, different SQL or values");
    return found;
}
static bool once_begin(long long db, Obj *scope, Obj *request, EVP_MD_CTX *fp) {
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int n;
    char hex[65];
    if (EVP_DigestFinal_ex(fp, digest, &n) != 1 || n != 32)
        fail("cannot finish receipt digest");
    EVP_MD_CTX_free(fp);
    static const char digits[]="0123456789abcdef";
    for(unsigned int i=0;i<n;++i){
        hex[2*i]=digits[digest[i]>>4];
        hex[2*i+1]=digits[digest[i]&15];
    }
    hex[64]=0;
    once_id(scope);
    once_id(request);
    if(once_active)fail("nested once transaction");
    once_db=db;
    if(dbs[db].receipt_ready){
        once_internal=true;
        bool replay=receipt_lookup(db,scope,request,hex);
        once_internal=false;
        if(replay)return false;
    }
    receipt_run(RECEIPT_BEGIN);
    once_active=dbs[db].con;
    once_internal=true;
    if(!dbs[db].receipt_ready)receipt_run(RECEIPT_CREATE);
    bool found=receipt_lookup(db,scope,request,hex);
    if(!found){
        sqlite3_stmt *s=receipt_start(RECEIPT_ADD);
        bind_text(s,1,scope);
        bind_text(s,2,request);
        if(sqlite3_bind_text(s,3,hex,64,SQLITE_TRANSIENT)!=SQLITE_OK)fail("cannot bind receipt");
        if(sqlite3_step(s)!=SQLITE_DONE)fail(sqlite3_errmsg(once_active));
        receipt_finish();
    }
    once_internal=false;
    if(found)once_commit();
    return !found;
}
