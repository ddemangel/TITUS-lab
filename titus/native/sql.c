#if defined(__has_include) && __has_include(<sqlite3.h>)
#include <sqlite3.h>
#else /* no development headers: declare the few stable functions we use */
typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
int sqlite3_open_v2(const char *, sqlite3 **, int, const char *);
int sqlite3_exec(sqlite3 *, const char *, int (*)(void *, int, char **, char **), void *, char **);
int sqlite3_close(sqlite3 *);
int sqlite3_changes(sqlite3 *);
int sqlite3_busy_timeout(sqlite3 *, int);
int sqlite3_stricmp(const char *, const char *);
int sqlite3_prepare_v2(sqlite3 *, const char *, int, sqlite3_stmt **, const char **);
int sqlite3_step(sqlite3_stmt *);
int sqlite3_finalize(sqlite3_stmt *);
int sqlite3_reset(sqlite3_stmt *);
int sqlite3_clear_bindings(sqlite3_stmt *);
int sqlite3_strnicmp(const char *, const char *, int);
int sqlite3_bind_int64(sqlite3_stmt *, int, long long);
int sqlite3_bind_text(sqlite3_stmt *, int, const char *, int, void (*)(void *));
int sqlite3_column_type(sqlite3_stmt *, int);
int sqlite3_column_count(sqlite3_stmt *);
const char *sqlite3_column_name(sqlite3_stmt *, int);
long long sqlite3_column_int64(sqlite3_stmt *, int);
const unsigned char *sqlite3_column_text(sqlite3_stmt *, int);
int sqlite3_column_bytes(sqlite3_stmt *, int);
const char *sqlite3_errmsg(sqlite3 *);
int sqlite3_set_authorizer(sqlite3 *,
                           int (*)(void *, int, const char *, const char *, const char *,
                                   const char *),
                           void *);
#define SQLITE_OPEN_READWRITE 2
#define SQLITE_OPEN_CREATE 4
#define SQLITE_OPEN_NOFOLLOW 0x01000000
#define SQLITE_OK 0
#define SQLITE_DENY 1
#define SQLITE_ROW 100
#define SQLITE_DONE 101
#define SQLITE_INTEGER 1
#define SQLITE_TEXT 3
#define SQLITE_ATTACH 24
#define SQLITE_TRANSIENT ((void (*)(void *)) - 1)
#endif

enum { RECEIPT_BEGIN, RECEIPT_CREATE, RECEIPT_FIND, RECEIPT_ADD, RECEIPT_COMMIT, RECEIPT_SLOTS };
static struct {
    sqlite3_stmt *receipt[RECEIPT_SLOTS];
    bool receipt_ready;
    const char *path;
    sqlite3 *con;
} dbs[16];
static int ndbs = 0;
static bool once_internal = false;
static int deny_attach(void *u, int action, const char *a, const char *b, const char *c,
                       const char *d) {
    (void)u;
    if (!once_internal && a && !sqlite3_stricmp(a, "__titus_once_v1"))
        return SQLITE_DENY;
    (void)b;
    (void)c;
    (void)d;
    return action == SQLITE_ATTACH ? SQLITE_DENY : SQLITE_OK;
}
static long long db_open(const char *path) {
    for (int i = 0; i < ndbs; i++)
        if (!strcmp(dbs[i].path, path))
            return i;
    if (ndbs == 16)
        fail("too many databases");
#if defined(TITUS_FLOW) && !defined(_WIN32)
#ifndef SQLITE_OPEN_NOMUTEX
#define SQLITE_OPEN_NOMUTEX 0x00008000
#endif
    /* One owning thread. Crypto workers never see this handle. */
    const int mode = SQLITE_OPEN_NOMUTEX;
#else
    const int mode = 0;
#endif
    if (sqlite3_open_v2(path, &dbs[ndbs].con,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOFOLLOW | mode,
                        NULL) != SQLITE_OK)
        fail("cannot open database");
    if (sqlite3_exec(dbs[ndbs].con, "PRAGMA trusted_schema=OFF", NULL, NULL, NULL) != SQLITE_OK ||
        sqlite3_set_authorizer(dbs[ndbs].con, deny_attach, NULL) != SQLITE_OK)
        fail("cannot configure database");
#ifdef TITUS_USES_ONCE
    if (sqlite3_busy_timeout(dbs[ndbs].con, 5000) != SQLITE_OK)
        fail("cannot set SQLite lock timeout");
#endif
    dbs[ndbs].receipt_ready = false;
    dbs[ndbs].path = path;
    return ndbs++;
}
/* Both local backends pass immutable, program-lifetime SQL literals.
 * Keep only application DML. Internal receipts use a different authorizer
 * context and must never share a handle with the application. sqlite3_prepare_v2
 * automatically re-prepares a statement if the schema changes. */
enum { DML_CAPACITY = 32 };
static struct {
    long long db;
    const char *sql;
    sqlite3_stmt *stmt;
    bool busy;
} dml[DML_CAPACITY];
static int dml_count = 0;

static bool reusable_write(const char *sql) {
    sql += strspn(sql, " \t\r\n");
    return !sqlite3_strnicmp(sql, "INSERT", 6) || !sqlite3_strnicmp(sql, "UPDATE", 6) ||
           !sqlite3_strnicmp(sql, "DELETE", 6);
}

static void db_close_all(void) {
    while (dml_count)
        sqlite3_finalize(dml[--dml_count].stmt);
    while (ndbs) {
        --ndbs;
        for(int i=0;i<RECEIPT_SLOTS;i++){
            sqlite3_finalize(dbs[ndbs].receipt[i]);
            dbs[ndbs].receipt[i]=NULL;
        }
        sqlite3_close(dbs[ndbs].con);
    }
}
static sqlite3_stmt *sql_prepare(long long db, const char *query) {
    bool cacheable = !once_internal && reusable_write(query);
    if (cacheable) {
        for (int i = 0; i < dml_count; ++i) {
            if (dml[i].db == db && !dml[i].busy && !strcmp(dml[i].sql, query)) {
                dml[i].busy = true;
                return dml[i].stmt;
            }
        }
    }
    sqlite3_stmt *s;
    if (sqlite3_prepare_v2(dbs[db].con, query, -1, &s, NULL) != SQLITE_OK)
        fail(sqlite3_errmsg(dbs[db].con));
    if (cacheable && dml_count < DML_CAPACITY && sqlite3_column_count(s) == 0) {
        dml[dml_count].db = db;
        dml[dml_count].sql = query;
        dml[dml_count].stmt = s;
        dml[dml_count++].busy = true;
    }
    return s;
}
static void sql_done(sqlite3_stmt *s) {
    for (int i = 0; i < dml_count; ++i) {
        if (dml[i].stmt == s) {
            if (sqlite3_reset(s) != SQLITE_OK || sqlite3_clear_bindings(s) != SQLITE_OK)
                fail("cannot reset SQLite statement");
            dml[i].busy = false;
            return;
        }
    }
    if (sqlite3_finalize(s) != SQLITE_OK)
        fail("cannot finish SQLite statement");
}
static void bind_int(sqlite3_stmt *s, int n, long long v) {
    if (sqlite3_bind_int64(s, n, v) != SQLITE_OK)
        fail("cannot bind value");
}
static void bind_text(sqlite3_stmt *s, int n, Obj *t) {
    if (t->len > 1000000000 ||
        sqlite3_bind_text(s, n, t->bytes, (int)t->len, SQLITE_TRANSIENT) != SQLITE_OK)
        fail("cannot bind value");
}
static bool sql_step(long long db, sqlite3_stmt *s) {
    int rc = sqlite3_step(s);
    if (rc == SQLITE_ROW)
        return true;
    if (rc != SQLITE_DONE)
        fail(sqlite3_errmsg(dbs[db].con));
    return false;
}
static long long col_int(sqlite3_stmt *s, int n) {
    if (sqlite3_column_type(s, n) != SQLITE_INTEGER)
        fail("database value is missing or is not a whole number");
    return sqlite3_column_int64(s, n);
}
static Obj *col_text(sqlite3_stmt *s, int n) {
    if (sqlite3_column_type(s, n) != SQLITE_TEXT)
        fail("database value is missing or is not a text");
    const unsigned char *p = sqlite3_column_text(s, n);
    return text_new((const char *)p, sqlite3_column_bytes(s, n));
}

static void check_column(sqlite3_stmt *st, int n, const char *expected) {
    const char *actual = sqlite3_column_name(st, n);
    if (!actual || strcmp(actual, expected) != 0)
        fail("SQL result schema changed");
}
