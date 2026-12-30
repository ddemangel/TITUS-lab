#ifdef __APPLE__
#define _DARWIN_C_SOURCE 1
#endif
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#include "rt.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <errno.h>
#ifndef _WIN32
#include <sys/wait.h>
#endif
// clang-format off
static int json_diagnostics = 0;
#define TITUS_DIAGNOSTICS 1
static void report_json(int line,const char *reason){
    const char *code="T100";
    if(strstr(reason,"permission")) code="T300";
    else if(strstr(reason,"SQL") || strstr(reason,"column")) code="T400";
    else if(strstr(reason,"expected") || strstr(reason,"type") || strstr(reason,"defined") ||
            strstr(reason,"definite")) code="T200";
    fprintf(stderr,"{\"ok\":false,\"diagnostics\":[{\"severity\":\"error\",\"code\":\"%s\",\"line\":%d,\"message\":\"",code,line);
    for(const unsigned char *p=(const unsigned char*)reason;*p;p++){
        if(*p<32 || *p=='"' || *p=='\\') fprintf(stderr,"\\u%04x",*p);
        else fputc(*p,stderr);
    }
    const char *hint="Check indentation, syntax and the current operation.";
    if(!strcmp(code,"T200"))hint="Check the expected type, arguments and assignments on each path.";
    if(!strcmp(code,"T300"))hint="Review the resource and declare only an intended literal permission.";
    if(!strcmp(code,"T400"))hint="Check table and column names and bind values with {name}.";
    fprintf(stderr,"\",\"hint\":\"%s\"}]}\n",hint);
}
#define TITUS_FLOW 1
#include "runtime.c"
#define TITUS_USES_ONCE 1
#include "sql.c"
#ifdef _WIN32
#include "platform.inc"
#endif
#include "once.c"
#include "range.c"
#include "pack.c"
#define TITUS_REUSE_PUBLIC 1
#include "transport.c"
#include "crypto.c"
#include "keys.c"
// clang-format on

static int nargs;
static char **argsv;
static OSSL_PROVIDER *key_support;
static sqlite3 *schema;
static Obj *db_names[16];
static sqlite3_stmt *pending;
static EVP_MD_CTX *digest;
static char *held_sql[DML_CAPACITY];
static void (*volatile close_databases)(void);
static void (*volatile close_provider)(void);

/* Only the C emitter calls this with immutable, process-lifetime literals.
   Collisions evict one reference, never a caller's live object. */
enum { N_LITERAL = 4096 };
static struct {
    const char *key;
    Obj *value;
} literals[N_LITERAL];
Obj *rt_literal(const char *s) {
    uintptr_t addr = (uintptr_t)s;
    unsigned i = (addr ^ (addr >> 12)) % N_LITERAL;
    if (literals[i].key != s) {
        release(literals[i].value);
        literals[i].value = rt_string(s);
        literals[i].key = s;
    }
    return retain(literals[i].value);
}
void rt_start(int argc, char **argv) {
    nargs = argc;
    argsv = argv;
}
static void sql_cleanup(void) {
    once_abort();
    db_close_all();
    for (size_t i = 0; i < 16; ++i)
        release(db_names[i]);
    for (size_t i = 0; i < DML_CAPACITY; i++)
        free(held_sql[i]);
}
static void provider_cleanup(void) { OSSL_PROVIDER_unload(key_support); }
void rt_close(void) {
    if (close_databases)
        close_databases();
    if (close_provider)
        close_provider();
    for (size_t i = 0; i < N_LITERAL; i++)
        release(literals[i].value);
    free_spares();
    if (live_objects)
        fail("internal reference leak");
    if (fflush(stdout))
        fail("write failed");
}
void rt_enter(void) {
    if (++depth > 256)
        fail("too much recursion");
}
void rt_leave(Obj **refs, N count) {
    for (N i = 0; i < count; i++)
        release(refs[i]);
    depth--;
}
void rt_put(Obj **addr, Obj *v) { own(addr, v); }
Obj *rt_copy(Obj *v) { return retain(v); }
Obj *rt_string(const char *s) { return text_new(s, strlen(s)); }
Obj *rt_join(Obj *a, Obj *b) { return concat(a, b); }
N rt_equal(Obj *a, Obj *b) { return a == b || same(a, b); }
N rt_length(Obj *v) { return length(v); }
Obj *rt_list(void) { return new_obj(INTS); }
Obj *rt_record(void) { return new_obj(RECORD); }
void rt_push_i(Obj *o, N v) { push_int(o, v); }
void rt_push_o(Obj *o, Obj *v) { push_obj(o, v); }
void rt_add_i(Obj *o, N v) { add_int(o, v); }
void rt_add_o(Obj *o, Obj *v) { add_obj(o, v); }
static void item_type(Obj *o, N i, bool object) {
    if (i < 0 || i >= o->len || !(o->kind == INTS || o->kind == OBJS || o->kind == RECORD))
        fail("index out of range");
    if ((o->kind == OBJS || (o->kind == RECORD && ((o->mask >> i) & 1))) != object)
        fail("item type mismatch");
}
Obj *rt_get_o(Obj *o, N i) {
    item_type(o, i, true);
    return retain(o->items[i].o);
}
N rt_get_i(Obj *o, N i) {
    item_type(o, i, false);
    return o->items[i].i;
}
void rt_set_o(Obj *o, N i, Obj *v) {
    item_type(o, i, true);
    share(&o->items[i].o, v);
}
void rt_set_i(Obj *o, N i, N v) {
    item_type(o, i, false);
    o->items[i].i = v;
}
Obj *rt_number(N n) { return to_text(n); }
Obj *rt_bool(N n) { return bool_text(n); }
Obj *rt_show_list(Obj *o) { return list_text(o); }
static Obj *int_buffer(uint64_t count){
    if(count > SIZE_MAX/sizeof(Item) || count > LLONG_MAX)fail("list too large");
    Obj *xs=rt_list();
    if(count)xs->items=grow(NULL,(size_t)count*sizeof(Item));
    xs->len=xs->cap=(N)count;
    return xs;
}
Obj *rt_range(N lo, N hi) {
    if(hi<=lo)return rt_list();
    Obj *xs=int_buffer((uint64_t)hi-(uint64_t)lo);
    for(N i=0;i<xs->len;i++)xs->items[i].i=lo+i;
    return xs;
}
N rt_series(N a, N b) { return sum_range(a, b); }
#if defined(TITUS_LLVM_AVX2) || defined(TITUS_DESKTOP)
#include "reduction.h"
#ifdef TITUS_LLVM_AVX2
extern N tt_sum_avx2(const Item *items, N count, uint64_t bound);
#endif
#endif
N rt_sum(Obj *o) {
#if defined(TITUS_LLVM_AVX2) || defined(TITUS_DESKTOP)
    uint64_t b = tt_sum_bound(o->len);
    if (b && o->kind == INTS && (uint64_t)o->items[0].i + b < 2*b) {
        N count = o->len - o->len % 4;
#ifdef TITUS_LLVM_AVX2
        if (!__builtin_cpu_supports("avx2")) return sum_ints(o);
        N total = tt_sum_avx2(o->items,count,b);
#else
        N total = tt_portable_sum(o->items,count,b);
#endif
        /* Reject a speculative sum in its entirety. Replaying in order
           preserves the first overflow even if later terms cancel it. */
        if (total != LLONG_MIN) {
            for (N i = count; i < o->len; ++i) total = add(total,o->items[i].i);
            return total;
        }
    }
#endif
    return sum_ints(o);
}
N rt_ensure(N b, Obj *msg) {
    if (!b)
        fail(msg->bytes);
    return 1;
}
void rt_print(Obj *s) { print_text(s); }
void rt_overflow(int line) {
    if (line > 0)
        current_line = line;
    fail("number too large");
}
N r_zLocation(N i) {
    current_line = (int)i;
    return i;
}
N r_zSize(Obj *v) { return v->len; }
Obj *r_zAt(Obj *s, N i) {
    return (i < 0 || i >= s->len) ? text_new("", 0) : text_new(s->bytes + i, 1);
}
Obj *r_zChar(N n) {
    if (n < 1 || n > 127)
        fail("expected ASCII code");
    char c = (char)n;
    return text_new(&c, 1);
}
N r_zFind(Obj *s, Obj *q, N from) {
    if (from < 0 || from > s->len)
        return -1;
    const char *hit = strstr(s->bytes + from, q->bytes);
    return hit ? hit - s->bytes : -1;
}
Obj *r_zSlice(Obj *s, N i, N j) {
    if (i < 0 || j < i || j > s->len)
        fail("invalid slice");
    return text_new(s->bytes + i, j - i);
}
Obj *r_zSplit(Obj *s, Obj *delimiter) {
    if (!delimiter->len)
        fail("empty separator");
    Obj *xs = rt_list();
    for (N i = 0;;) {
        N j = r_zFind(s, delimiter, i);
        Obj *part = r_zSlice(s, i, j < 0 ? s->len : j);
        push_obj(xs, part);
        release(part);
        if (j < 0)
            break;
        i = j + delimiter->len;
    }
    return xs;
}
Obj *r_zTrim(Obj *s) {
    N i = 0, j = s->len;
    while (i < j && isspace((unsigned char)s->bytes[i]))
        i++;
    while (i < j && isspace((unsigned char)s->bytes[j - 1]))
        j--;
    return r_zSlice(s, i, j);
}
Obj *r_zLower(Obj *s) {
    Obj *out = text_new(s->bytes, s->len);
    for (N i = 0; i < out->len; ++i)
        out->bytes[i] = tolower((unsigned char)out->bytes[i]);
    return out;
}
Obj *r_zGlue(Obj *xs, Obj *sep) {
    Obj *out = new_obj(TEXT);
    extend_text(out, "", 0);
    for (N i = 0; i < xs->len; i++) {
        if (i)
            extend_text(out, sep->bytes, sep->len);
        Obj *v = xs->items[i].o;
        extend_text(out, v->bytes, v->len);
    }
    return out;
}
Obj *r_zQuote(Obj *s) {
    Obj *out = new_obj(TEXT);
    extend_text(out, "\"", 1);
    for (N i = 0; i < s->len; ++i) {
        unsigned char c = s->bytes[i];
        if (c >= 32 && c < 127 && c != '?' && c != '"' && c != '\\')
            extend_text(out, s->bytes + i, 1);
        else {
            char b[5];
            snprintf(b, sizeof b, "\\%03o", c);
            extend_text(out, b, 4);
        }
    }
    extend_text(out, "\"", 1);
    return out;
}
N r_zNum(Obj *s) {
    char *end = NULL;
    errno = 0;
    N v = strtoll(s->bytes, &end, 10);
    if (errno || s->len == 0 || end != s->bytes + s->len)
        fail("integer required or out of range");
    return v;
}
N r_number(Obj *s) { return r_zNum(s); }
Obj *r_zArgs(void) {
    Obj *xs = rt_list();
    for (int i = 0; i < nargs; ++i) {
        Obj *v = rt_string(argsv[i]);
        push_obj(xs, v);
        release(v);
    }
    return xs;
}
static Obj *file_data(Obj *path, size_t maximum) {
#ifdef _WIN32
    int fd = win_read(path->bytes);
#else
    int fd = open(path->bytes, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
#endif
    if (fd < 0 && strstr(path->bytes, "/lib/titus/ports/"))
        fail("missing export support: copy selfhost/templates to lib/titus/ports next to bin");
    struct stat st;
    if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 0 ||
        (uint64_t)st.st_size > maximum) {
        if(fd >= 0)close(fd);
        fail("expected readable regular file within size limit");
    }
    Obj *out = new_obj(TEXT);
    char buf[16384];
    extend_text(out, "", 0);
    for (;;) {
        ssize_t got = read(fd, buf, sizeof buf);
        if (got < 0 && errno == EINTR)
            continue;
        if (got < 0 || out->len + got > (N)maximum) {
            close(fd);
            fail("read failed");
        }
        if (!got)
            break;
        extend_text(out, buf, got);
    }
    close(fd);
    return out;
}
Obj *r_zLoad(Obj *path) {
    Obj *s = file_data(path, 16 * 1024 * 1024);
    if (memchr(s->bytes, 0, s->len) || !pack_utf8((unsigned char *)s->bytes, s->len))
        fail("expected UTF-8 without NUL");
    return s;
}
Obj *r_zFolder(Obj *p) {
    char *path = realpath(p->bytes, NULL);
    if (!path)
        fail("cannot resolve input file");
    char *last = strrchr(path, '/');
    if (!last)
        fail("expected absolute path");
    *last = 0;
    Obj *out = rt_string(path);
    free(path);
    return out;
}
N r_zSave(Obj *path, Obj *data) {
#ifdef _WIN32
    int fd = _open(path->bytes, _O_BINARY | _O_WRONLY | _O_CREAT | _O_EXCL, 0600);
#else
    int fd = open(path->bytes, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
#endif
    if (fd < 0)
        fail("choose a new output file");
    FILE *f = fdopen(fd, "wb");
    int failed = !f || fwrite(data->bytes,1,(size_t)data->len,f)!=(size_t)data->len ||
                 fflush(f) || fsync(fd);
    if(f){if(fclose(f))failed=1;}else close(fd);
    if(failed) {
        unlink(path->bytes);
        fail("write failed");
    }
    return 1;
}
Obj *r_read_text(Obj *p) { return r_zLoad(p); }
Obj *r_read_lines(Obj *p) {
    Obj *s = r_zLoad(p), *sep = r_zChar(10), *xs = r_zSplit(s, sep);
    if (xs->len && !xs->items[xs->len - 1].o->len)
        release(xs->items[--xs->len].o);
    release(s);
    release(sep);
    return xs;
}
Obj *r_sha256(Obj *s) {
    unsigned char hash[32];
    unsigned int n;
    if (!EVP_Digest(s->bytes, s->len, hash, &n, EVP_sha256(), NULL) || n != 32)
        fail("digest failed");
    return hex_text("", hash, n);
}
Obj *r_file_sha256(Obj *path) {
    Obj *s = file_data(path, 48 * 1024 * 1024), *result = r_sha256(s);
    release(s);
    return result;
}
static void keys_init(void) {
    if (!key_support) {
        key_support = key_provider();
        close_provider = provider_cleanup;
    }
}
Obj *r_signing_keys(void) {
    keys_init();
    return pq_generate(SIGN_ALG);
}
Obj *r_encryption_keys(void) {
    keys_init();
    return pq_generate(KEM_ALG);
}
Obj *r_load_signing_keys(Obj *s) {
    keys_init();
    return pq_load(s->bytes, SIGN_ALG);
}
Obj *r_load_encryption_keys(Obj *s) {
    keys_init();
    return pq_load(s->bytes, KEM_ALG);
}
N r_save_key(Obj *s, Obj *v) { return pq_save(s->bytes, v); }
Obj *r_sign(Obj *s, Obj *v) { return pq_sign(s, v); }
N r_verify(Obj *s, Obj *v, Obj *k) { return pq_verify(s, v, k); }
Obj *r_encrypt(Obj *s, Obj *v) { return pq_encrypt(s, v); }
Obj *r_decrypt(Obj *s, Obj *v) { return pq_decrypt(s, v); }
Obj *r_pack_text(Obj *v) { return pack_text(v); }
Obj *r_unpack_text(Obj *v) { return unpack_text(v); }
#ifndef SQLITE_VERSION
const char *sqlite3_column_decltype(sqlite3_stmt *, int);
#endif
static int restrict_sql(void *u, int op, const char *a, const char *b, const char *c,
                        const char *d) {
    if (op == 25 || (op == 31 && b && !sqlite3_stricmp(b, "load_extension")))
        return SQLITE_DENY;
    return deny_attach(u, op, a, b, c, d);
}
static int wal_confirm(void *flag,int n,char **v,char **names){
    (void)names;
    if(n==1 && v[0] && !sqlite3_stricmp(v[0],"wal"))*(int *)flag=1;
    return 0;
}
N r_database(Obj *path) {
#ifdef _WIN32
    if (strcmp(path->bytes,":memory:") && !win_database(path->bytes))
        fail("expected a local database in a trusted directory");
#endif
    if (!close_databases && atexit(once_abort))
        fail("cannot register rollback");
    close_databases = sql_cleanup;
    const char *journal=strcmp(path->bytes,":memory:")?getenv("TITUS_SQLITE_JOURNAL"):NULL;
    if(journal && strcmp(journal,"wal"))fail("expected TITUS_SQLITE_JOURNAL=wal or unset");
    N db = db_open(path->bytes);
    if (!db_names[db]) {
        if(journal){
            int enabled=0;
            sqlite3 *con=dbs[db].con;
            if(sqlite3_exec(con,"PRAGMA synchronous=FULL",NULL,NULL,NULL)!=SQLITE_OK ||
               sqlite3_exec(con,"PRAGMA journal_mode=WAL",wal_confirm,&enabled,NULL)!=SQLITE_OK ||
               !enabled)fail("cannot enable durable SQLite WAL");
        }
        db_names[db] = retain(path);
    }
    if (sqlite3_set_authorizer(dbs[db].con, restrict_sql, NULL) != SQLITE_OK)
        fail("cannot protect SQL");
    return db;
}
N r_zClear(void) {
    if (schema && sqlite3_close(schema) != SQLITE_OK)
        fail("schema busy");
    schema = NULL;
    return 1;
}
Obj *r_zSchema(Obj *q, N define) {
    if (!schema) {
        if (sqlite3_open_v2(":memory:", &schema, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
                            NULL) != SQLITE_OK ||
            sqlite3_exec(schema, "PRAGMA trusted_schema=OFF", NULL, NULL, NULL) != SQLITE_OK ||
            sqlite3_set_authorizer(schema, restrict_sql, NULL) != SQLITE_OK)
            fail("cannot create schema");
    }
    const char *tail = NULL;
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(schema, q->bytes, -1, &st, &tail) != SQLITE_OK){
        if(define==2 && !strncmp(sqlite3_errmsg(schema),"no such table:",14))return rt_list();
        fail(sqlite3_errmsg(schema));
    }
    if (!st || !tail || *tail)
        fail("expected one statement");
    if (define==1 && sqlite3_step(st) != SQLITE_DONE)
        fail(sqlite3_errmsg(schema));
    Obj *cols = rt_list();
    for (int i = 0; i < sqlite3_column_count(st); i++) {
        const char *key = sqlite3_column_name(st, i), *ty = sqlite3_column_decltype(st, i);
        if (!key || !ty)
            fail("SQL needs typed columns");
        bool numeric = !sqlite3_stricmp(ty, "INT") || !sqlite3_stricmp(ty, "INTEGER");
        if (!numeric && sqlite3_stricmp(ty, "TEXT"))
            fail("expected INTEGER or TEXT");
        Obj *a = rt_string(key), *b = rt_string(numeric ? "number" : "text");
        push_obj(cols, a);
        push_obj(cols, b);
        release(a);
        release(b);
    }
    if (sqlite3_finalize(st) != SQLITE_OK)
        fail("SQL finalization failed");
    return cols;
}
void rt_stmt(N db, const char *s) {
    if (pending || db < 0 || db >= ndbs)
        fail("unexpected SQL state");
    int before = dml_count;
    bool read = !once_internal && !sqlite3_strnicmp(s, "select", 6);
    if (read) {
        for (int i = 0; i < dml_count; i++) {
            if (!dml[i].busy && dml[i].db == db && !strcmp(dml[i].sql, s)) {
                dml[i].busy = true;
                pending = dml[i].stmt;
                return;
            }
        }
    }
    pending = sql_prepare(db, s);
    if (read && dml_count == before && before < DML_CAPACITY && sqlite3_column_count(pending) > 0) {
        dml[before].db = db;
        dml[before].stmt = pending;
        dml[before].busy = true;
        dml_count++;
    }
    if (dml_count > before) {
        char *key = strdup(s);
        if (!key)
            fail("out of memory");
        dml[before].sql = held_sql[before] = key;
    }
}
void rt_bind_i(N i, N n) { bind_int(pending, (int)i, n); }
void rt_bind_o(N i, Obj *s) { bind_text(pending, (int)i, s); }
/* The destination does not escape. Step to DONE even after the first row
   so late errors and invalid column types remain visible to the caller. */
static N scan_one(N db,const char *layout,N line,N *first,Obj **text){
    bool more=sql_step(db,pending);
    int expected=layout[1]=='n'?SQLITE_INTEGER:SQLITE_TEXT;
    const char *key=strchr(layout,':');
    const char *actual=sqlite3_column_name(pending,0);
    if(sqlite3_column_count(pending)!=1 || !actual || !key || strcmp(key+1,";")==0 ||
       strlen(key+1)!=strlen(actual)+1 || memcmp(key+1,actual,strlen(actual)) ||
       (first && expected!=SQLITE_INTEGER) || (text && expected!=SQLITE_TEXT))
        fail("SQL result schema changed");
    N count=0;
    while(more){
        if(sqlite3_column_type(pending,0)!=expected)
            fail(expected==SQLITE_INTEGER?"database value is missing or is not a whole number":"database value is missing or is not a text");
        if(!count && first) *first=sqlite3_column_int64(pending,0);
        if(!count && text) *text=col_text(pending,0);
        count++;
        more=sql_step(db,pending);
    }
    sql_done(pending);
    pending=NULL;
    if(!count && (first || text)){
        current_line=(int)line;
        fail("index out of range");
    }
    return count;
}
N rt_first_i(N db,const char *layout,N line){
    N v=0;
    scan_one(db,layout,line,&v,NULL);
    return v;
}
Obj *rt_first_o(N db,const char *layout,N line){
    Obj *v=NULL;
    scan_one(db,layout,line,NULL,&v);
    return v;
}
N rt_count(N db,const char *layout){return scan_one(db,layout,0,NULL,NULL);}
static Obj *collect_rows(N db, const char *desc, bool scalar, bool columns) {
    Obj *xs = rt_list();
    bool ints[64];
    int n = 0;
    if (*desc != '@')
        fail("missing row layout");
    bool flexible[64]={0};
    bool more = sql_step(db, pending);
    desc++;
    while (*desc) {
        if (n == 64)
            fail("too many columns");
        ints[n] = *desc == 'n';
        flexible[n] = *desc == 'a';
        const char *key = strchr(desc, ':'), *stop = strchr(desc, ';');
        if (!key || !stop || key >= stop)
            fail("bad layout");
        const char *name = sqlite3_column_name(pending, n);
        size_t len = (size_t)(stop - key - 1);
        if (!name || strlen(name) != len || memcmp(name, key + 1, len))
            fail("SQL result schema changed");
        desc = stop + 1;
        n++;
    }
    if (n != sqlite3_column_count(pending) || (scalar && n != 1))
        fail("SQL result schema changed");
    if(columns){
        if(!n || scalar)fail("bad column layout");
        for(int j=0;j<n;j++){
            if(!ints[j])fail("expected integer columns");
            Obj *xsj=rt_list();
            push_obj(xs,xsj);
            release(xsj);
        }
        xs->kind=COLUMNS;
    }
    while (more) {
        if(columns){
            for(int j=0;j<n;j++)push_int(xs->items[j].o,col_int(pending,j));
        }else if (scalar) {
            if (ints[0])
                push_int(xs, col_int(pending, 0));
            else {
                Obj *v = col_text(pending, 0);
                push_obj(xs, v);
                release(v);
            }
        } else {
            Obj *row = rt_record();
            for (int j = 0; j < n; j++) {
                if (ints[j])
                    add_int(row, col_int(pending, j));
                else {
                    Obj *v = flexible[j] && sqlite3_column_type(pending,j)==SQLITE_INTEGER
                             ? to_text(col_int(pending,j)) : col_text(pending, j);
                    add_obj(row, v);
                    release(v);
                }
            }
            push_obj(xs, row);
            release(row);
        }
        more = sql_step(db, pending);
    }
    sql_done(pending);
    pending = NULL;
    return xs;
}
Obj *rt_rows(N db, const char *desc) { return collect_rows(db, desc, false, false); }
Obj *rt_column(N db, const char *desc) { return collect_rows(db, desc, true, false); }
Obj *rt_columns(N db,const char *desc){return collect_rows(db,desc,false,true);}
static int guard_write;
void rt_execute(N db) {
    if(guard_write){
        guard_write=0;
        if(sqlite3_step(pending)!=SQLITE_DONE){
            capture_fault(sqlite3_errmsg(dbs[db].con));
            sqlite3_reset(pending);
            sql_done(pending);pending=NULL;
            once_abort();return;
        }
        sql_done(pending);pending=NULL;return;
    }
    if (sql_step(db, pending))
        fail("unexpected SQL result");
    sql_done(pending);
    pending = NULL;
}
void rt_digest(void) { digest = once_hash_new(); }
void rt_query(const char *s) { once_frame(digest, 'Q', s, strlen(s)); }
void rt_hash_o(Obj *s) { once_text(digest, s); }
void rt_hash_i(N n) { once_int(digest, n); }
N rt_begin(N db, Obj *s, Obj *k) {
    N ok = once_begin(db, s, k, digest);
    digest = NULL;
    return ok;
}
N rt_changed(N db) {
    if (sqlite3_changes(dbs[db].con) == 1)
        return 1;
    once_abort();
    return 0;
}
void rt_one(N db) { once_check(db); }
void rt_commit(void) { once_commit(); }
/* VM bridge. Values of the private opaque type share the native object heap. */
Obj *r_zEmpty(void) { return rt_string(""); }
Obj *r_zHandle(Obj *s) { return retain(s); }
Obj *r_zView(Obj *s) {
    if (!s || s->kind != TEXT)
        fail("expected text");
    return retain(s);
}
Obj *r_zList(void) { return rt_list(); }
Obj *r_zRecord(void) { return rt_record(); }
N r_zLength(Obj *o) { return rt_length(o); }
N r_zItemI(Obj *o, N i) { return rt_get_i(o, i); }
Obj *r_zItemO(Obj *o, N i) { return rt_get_o(o, i); }
N r_zPushI(Obj *o, N v) {
    rt_push_i(o, v);
    return 1;
}
N r_zPushO(Obj *o, Obj *v) {
    rt_push_o(o, v);
    return 1;
}
N r_zFieldI(Obj *o, N v) {
    rt_add_i(o, v);
    return 1;
}
N r_zFieldO(Obj *o, Obj *v) {
    rt_add_o(o, v);
    return 1;
}
N r_zSetI(Obj *o, N i, N v) {
    rt_set_i(o, i, v);
    return 1;
}
N r_zSetO(Obj *o, N i, Obj *v) {
    rt_set_o(o, i, v);
    return 1;
}
Obj *r_zShow(Obj *v) { return rt_show_list(v); }
N r_zSum(Obj *v) { return rt_sum(v); }
Obj *r_zRange(N a, N b) { return rt_range(a, b); }
Obj *r_zLines(Obj *p) { return r_read_lines(p); }
N r_zSeries(N a, N b) { return rt_series(a, b); }
N r_zOpen(Obj *s) { return r_database(s); }
Obj *r_zSignPair(void) { return r_signing_keys(); }
Obj *r_zEncPair(void) { return r_encryption_keys(); }
Obj *r_zLoadSign(Obj *s) { return r_load_signing_keys(s); }
Obj *r_zLoadEnc(Obj *s) { return r_load_encryption_keys(s); }
N r_zSaveKey(Obj *s, Obj *v) { return r_save_key(s, v); }
Obj *r_zSign(Obj *s, Obj *v) { return r_sign(s, v); }
N r_zVerify(Obj *s, Obj *v, Obj *k) { return r_verify(s, v, k); }
Obj *r_zEncrypt(Obj *s, Obj *v) { return r_encrypt(s, v); }
Obj *r_zDecrypt(Obj *s, Obj *v) { return r_decrypt(s, v); }
Obj *r_zFileHash(Obj *s) { return r_file_sha256(s); }
Obj *r_zTextHash(Obj *s) { return r_sha256(s); }
Obj *r_zPack(Obj *s) { return r_pack_text(s); }
Obj *r_zUnpack(Obj *s) { return r_unpack_text(s); }
N r_zStmt(N db, Obj *s) {
    rt_stmt(db, s->bytes);
    return 1;
}
N r_zBindI(N i, N n) {
    rt_bind_i(i, n);
    return 1;
}
N r_zBindO(N i, Obj *o) {
    rt_bind_o(i, o);
    return 1;
}
Obj *r_zRows(N db, Obj *s) { return rt_rows(db, s->bytes); }
N r_zExecute(N db) {
    rt_execute(db);
    return 1;
}
N r_zDigest(void) {
    rt_digest();
    return 1;
}
N r_zQuery(Obj *s) {
    rt_query(s->bytes);
    return 1;
}
N r_zHashO(Obj *s) {
    rt_hash_o(s);
    return 1;
}
N r_zHashI(N n) {
    rt_hash_i(n);
    return 1;
}
N r_zBegin(N db, Obj *s, Obj *v) { return rt_begin(db, s, v); }
N r_zChanged(N db) { return rt_changed(db); }
N r_zOne(N db) {
    rt_one(db);
    return 1;
}
N r_zCommit(void) {
    rt_commit();
    return 1;
}

/* Locate a relocatable link kit and link via argv without a shell. */
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
Obj *r_zAssets(void) {
#ifdef __APPLE__
    char executable[PATH_MAX];
    uint32_t n = sizeof executable;
    if (_NSGetExecutablePath(executable, &n))
        fail("cannot locate TITUS");
#elif defined(_WIN32)
    const char *executable=win_self();
    if(!executable)fail("cannot locate TITUS");
#else
    const char *executable = "/proc/self/exe";
#endif
    char *program = realpath(executable, NULL);
    if (!program)
        fail("cannot locate TITUS installation");
    char *base = strrchr(program, '/');
    if (!base)
        fail("invalid TITUS installation");
    *base = 0;
    Obj *assets = rt_string(program);
    const char *lib = "/../lib/titus";
    extend_text(assets, lib, strlen(lib));
    free(program);
    return assets;
}
N r_zMkdir(Obj *p) {
    if (mkdir(p->bytes, 0700))
        fail("expected a new directory");
    return 1;
}
#ifdef _WIN32
N r_zBuildIR(Obj *s,Obj *dest){fail("LLVM build requires Linux x86-64");return 0;}
N r_zBuild(Obj *src, Obj *dest, N a,N b,N c){
    Obj *kit = r_zAssets();
    int ok = win_build(kit->bytes,src->bytes,(size_t)src->len,dest->bytes);
    release(kit);
    if (!ok) fail("C11 build needs a new path and UCRT64 gcc, OpenSSL, SQLite and zlib");
    return 1;
}
#else
static char *path_join(const char *a, const char *b) {
    size_t n = strlen(a) + strlen(b) + 2;
    char *p = grow(NULL, n);
    snprintf(p, n, "%s/%s", a, b);
    return p;
}
static int build_wait(pid_t child) {
    if(child<=0)return 0;
    int status=0;
    pid_t got;
    do { got=waitpid(child,&status,0); } while(got<0 && errno==EINTR);
    return got==child && WIFEXITED(status) && WEXITSTATUS(status)==0;
}
static N build_files(Obj *source, Obj *dest, N sqlite, N crypto, N compression,int ir) {
    Obj *kit = r_zAssets();
    char *runtime = path_join(kit->bytes, "rt.o");
    char *folder = strdup(dest->bytes);
    if (!folder)
        fail("out of memory");
    char *slash = strrchr(folder, '/');
    if (slash)
        slash[1] = 0;
    else
        *folder = 0;
    char *parent = realpath(*folder ? folder : ".", NULL);
    if (!parent)
        fail("missing output folder");
    char *work = path_join(parent, ".titus-XXXXXX");
    if (!mkdtemp(work))
        fail("cannot create build directory");
    char *src = path_join(work, ir?"program.ll":"program.c"), *out = path_join(work, "program");
    char *object=path_join(work,"program.o");
    char *helper=path_join(kit->bytes,"llvm-aot");
    int fd = open(src, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    FILE *stream = fd < 0 ? NULL : fdopen(fd, "wb");
    int ok = 0;
    if (stream) {
        ok = fwrite(source->bytes, 1, (size_t)source->len, stream) == (size_t)source->len;
        if (fclose(stream) != 0)
            ok = 0;
    } else if (fd >= 0)
        close(fd);
    if(ok && ir){
        pid_t worker=fork();
        if(worker==0){
            execl(helper,helper,src,object,(char *)NULL);
            perror("llvm-aot");
            _exit(127);
        }
        ok=build_wait(worker);
    }
    if (ok) {
        pid_t child = fork();
        if (child == 0) {
            char *argv[20] = {"cc", "-std=c11", "-O2", "-I", kit->bytes, ir?object:src, runtime};
            int n = 7;
            argv[n++] = "-pthread";
#ifdef __APPLE__
            argv[n++] = "-Wl,-dead_strip";
            argv[n++] = "-lsqlite3";
            if (!access("/opt/homebrew/opt/openssl@3/lib/libcrypto.a", R_OK)) {
                argv[n++] = "/opt/homebrew/opt/openssl@3/lib/libssl.a";
                argv[n++] = "/opt/homebrew/opt/openssl@3/lib/libcrypto.a";
            } else { argv[n++] = "-lssl"; argv[n++] = "-lcrypto"; }
            argv[n++] = "-lz";
#else
            argv[n++] = "-Wl,--gc-sections";
            if (sqlite)
                argv[n++] = "-l:libsqlite3.so.0";
            if (crypto) { argv[n++] = "-lssl"; argv[n++] = "-lcrypto"; }
            if (compression || crypto)
                argv[n++] = "-lz";
#endif
            argv[n++] = "-o";
            argv[n++] = out;
            argv[n] = NULL;
            execvp("cc", argv);
            perror("cc");
            _exit(127);
        }
        ok=build_wait(child);
    }
    int installed = ok && link(out, dest->bytes) == 0;
    unlink(src);
    unlink(object);
    free(object);
    free(helper);
    unlink(out);
    rmdir(work);
    free(folder);
    free(runtime);
    free(work);
    free(src);
    free(out);
    free(parent);
    release(kit);
    if (!ok)
        fail(ir?"LLVM build failed; check llvm-aot, LLVM 19, cc and the link kit":"C build failed; check cc and the TITUS link kit");
    if (!installed)
        fail("choose a new output file on a writable filesystem");
    return 1;
}
N r_zBuildIR(Obj *src,Obj *dest){return build_files(src,dest,1,1,1,1);}
N r_zBuild(Obj *src,Obj *dest,N sql,N crypto,N zip){return build_files(src,dest,sql,crypto,zip,0);}
#endif

Obj *r_read_base64(Obj *path) {
    Obj *raw = file_data(path, 16 * 1024 * 1024);
    Obj *encoded = new_obj(TEXT);
    encoded->bytes = grow(NULL, 4 * (((size_t)raw->len + 2) / 3) + 1);
    encoded->len = EVP_EncodeBlock((unsigned char *)encoded->bytes, (unsigned char *)raw->bytes,
                                   (int)raw->len);
    release(raw);
    if (encoded->len < 0)
        fail("cannot encode file");
    return encoded;
}
N r_write_text(Obj *path, Obj *s) { return r_zSave(path, s); }
N r_write_base64(Obj *path, Obj *s) {
    if (s->len % 4 || s->len > 24 * 1024 * 1024)
        fail("invalid base64 length");
    N pad = 0;
    while (pad < 2 && pad < s->len && s->bytes[s->len - pad - 1] == '=')
        pad++;
    for (N i = 0; i < s->len - pad; i++) {
        unsigned char c = s->bytes[i];
        if (!(isalnum(c) || c == '+' || c == '/'))
            fail("invalid base64 character");
    }
    Obj *raw = new_obj(TEXT);
    raw->bytes = grow(NULL, (size_t)s->len + 1);
    int decoded = s->len ? EVP_DecodeBlock((unsigned char *)raw->bytes, (unsigned char *)s->bytes,
                                           (int)s->len)
                         : 0;
    if (decoded < pad || decoded - pad > 16 * 1024 * 1024)
        fail("invalid or oversized binary");
    raw->len = decoded - pad;
    N result = r_zSave(path, raw);
    release(raw);
    return result;
}
Obj *r_zEncoded(Obj *path) { return r_read_base64(path); }
N r_zDecoded(Obj *path, Obj *s) { return r_write_base64(path, s); }

#include "snapshot.inc"
#include "link.inc"
#include "jobs.inc"
#include "data.inc"
#include "flow.inc"
#include "batch.inc"
#include "cli.inc"
#include "http.inc"
