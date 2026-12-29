#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int depth = 0, current_line = 0;
#ifdef TITUS_FLOW
#include <setjmp.h>
#define TT_LOCAL _Thread_local
static TT_LOCAL size_t live_objects;
/* One leaf primitive at a time per thread. Keep the environment here, never
   a pointer into a caller's stack. Its setjmp frame must still be active. */
static TT_LOCAL jmp_buf guard_target;
static TT_LOCAL bool guard_active;
static TT_LOCAL char caught[1100];
static TT_LOCAL int caught_line;
static void capture_fault(const char *reason){
    if(!caught[0]){
        caught_line=current_line;
        snprintf(caught,sizeof caught,"%s",reason);
    }
}
#else
static size_t live_objects = 0;
#endif
#ifdef TITUS_USES_ONCE
static void once_abort(void);
#endif
static void fail(const char *m) {
#ifdef TITUS_FLOW
    if(guard_active){capture_fault(m);longjmp(guard_target,1);}
#endif
    fflush(stdout);
#ifdef TITUS_DIAGNOSTICS
    if (json_diagnostics) report_json(current_line, m);
    else
#endif
    fprintf(stderr, "TITUS error at line %d: %s\n", current_line, m);
#ifdef TITUS_USES_ONCE
    once_abort();
#endif
    exit(1);
}
#define CHECKED(name, builtin)                                                                     \
    static inline long long name(long long a, long long b) {                                       \
        long long r;                                                                               \
        if (builtin(a, b, &r))                                                                     \
            fail("number too large");                                                              \
        return r;                                                                                  \
    }
CHECKED(add, __builtin_add_overflow)
CHECKED(sub, __builtin_sub_overflow)
CHECKED(mul, __builtin_mul_overflow)

/* Reference-counted objects. Record types cannot reference themselves. */
enum { TEXT, INTS, OBJS, RECORD, PRIVATE_KEY, COLUMNS };
typedef struct Obj Obj;
typedef union {
    long long i;
    Obj *o;
} Item;
struct Obj {
    long long refs, len, cap;
    int kind;
    char *bytes;
    Item *items;
    unsigned long long mask;
    void *opaque;
    void (*destroy)(void *);
#ifdef TITUS_FLOW
    size_t tracker;
#endif
};

static void *grow(void *p, size_t n) {
    p = realloc(p, n ? n : 1);
    if (!p)
        fail("out of memory");
    return p;
}
#ifdef TITUS_FLOW
static TT_LOCAL size_t spare_count,used_slots,slot_capacity;
static TT_LOCAL Obj *spare[128], **tracked, *local_tracking[32];
static void free_spares(void){while(spare_count)free(spare[--spare_count]);}
#endif
static Obj *new_obj(int kind) {
#ifdef TITUS_FLOW
    Obj *o=spare_count?spare[--spare_count]:grow(NULL, sizeof *o);
#else
    Obj *o = grow(NULL, sizeof *o);
#endif
    *o = (Obj){.refs = 1, .kind = kind};
#ifdef TITUS_FLOW
    if(guard_active){
        if(!tracked){tracked=local_tracking;slot_capacity=32;}
        if(used_slots==slot_capacity){
            if(slot_capacity>SIZE_MAX/(2*sizeof *tracked))fail("too many guarded objects");
            size_t next=slot_capacity*2;
            if(tracked==local_tracking){
                Obj **heap=grow(NULL,next*sizeof *tracked);
                memcpy(heap,tracked,used_slots*sizeof *heap);
                tracked=heap;
            }else tracked=grow(tracked,next*sizeof *tracked);
            slot_capacity=next;
        }
        tracked[used_slots++]=o;o->tracker=used_slots;
    }
#endif
    live_objects++;
    return o;
}
static Obj *retain(Obj *o) {
    if (o)
        o->refs++;
    return o;
}
static void release(Obj *o) {
    if (!o || --o->refs)
        return;
    if (o->destroy)
        o->destroy(o->opaque);
    live_objects--;
    if (o->kind == OBJS || o->kind == COLUMNS || o->kind == RECORD)
        for (long long i = 0; i < o->len; i++)
            if (o->kind != RECORD || (o->mask >> i & 1))
                release(o->items[i].o);
    free(o->bytes);
    free(o->items);
#ifdef TITUS_FLOW
    if(o->tracker)tracked[o->tracker-1]=NULL;
    if(spare_count<128){spare[spare_count++]=o;return;}
#endif
    free(o);
}
/* store an already owned reference / a borrowed one */
static void own(Obj **slot, Obj *o) {
    release(*slot);
    *slot = o;
}
static void share(Obj **slot, Obj *o) {
    retain(o);
    own(slot, o);
}

static Obj *text_new(const char *s, long long n) {
    Obj *o = new_obj(TEXT);
    if (n < 0 || (uint64_t)n >= SIZE_MAX)
        fail("text too large");
    o->bytes = grow(NULL, (size_t)n + 1);
    memcpy(o->bytes, s, n);
    o->bytes[n] = 0;
    o->len = n;
    return o;
}
static Obj *concat(Obj *a, Obj *b) {
    Obj *o = new_obj(TEXT);
    o->len = add(a->len, b->len);
    if ((uint64_t)o->len >= SIZE_MAX)
        fail("text too large");
    o->bytes = grow(NULL, (size_t)o->len + 1);
    memcpy(o->bytes, a->bytes, a->len);
    memcpy(o->bytes + a->len, b->bytes, b->len);
    o->bytes[o->len] = 0;
    return o;
}
static bool same(Obj *a, Obj *b) { return a->len == b->len && !memcmp(a->bytes, b->bytes, a->len); }
static long long length(Obj *o) {
    if (o->kind == COLUMNS) return o->items[0].o->len;
    if (o->kind != TEXT)
        return o->len;
    long long n = 0; /* count characters, not UTF-8 bytes */
    for (long long i = 0; i < o->len; i++)
        if (((unsigned char)o->bytes[i] & 0xC0) != 0x80)
            n++;
    return n;
}
static void push(Obj *l, Item x) {
    if (l->len == l->cap) {
        if ((uint64_t)l->cap > SIZE_MAX / (2 * sizeof(Item)))
            fail("list too large");
        l->cap = l->cap ? l->cap * 2 : 4;
        l->items = grow(l->items, l->cap * sizeof(Item));
    }
    l->items[l->len++] = x;
}
static void push_int(Obj *l, long long i) {
    if (l->len && l->kind != INTS)
        fail("inconsistent list items");
    l->kind = INTS;
    push(l, (Item){.i = i});
}
static void push_obj(Obj *l, Obj *t) {
    if (l->len && l->kind != OBJS)
        fail("inconsistent list items");
    l->kind = OBJS;
    push(l, (Item){.o = retain(t)});
}
static Item at(Obj *l, long long i) {
    if (i < 0 || i >= l->len)
        fail("index out of range");
    return l->items[i];
}

/* record fields */
static void add_int(Obj *r, long long i) {
    if (r->len >= 64)
        fail("too many fields");
    push(r, (Item){.i = i});
}
static void add_obj(Obj *r, Obj *o) {
    if (r->len >= 64)
        fail("too many fields");
    r->mask |= 1ULL << r->len;
    push(r, (Item){.o = retain(o)});
}
static void set_obj(Obj *r, int n, Obj *o) { share(&r->items[n].o, o); }

static Obj *to_text(long long i) {
    char b[32];
    int n = snprintf(b, sizeof b, "%lld", i);
    return text_new(b, n);
}
static Obj *bool_text(long long b) { return text_new(b ? "True" : "False", b ? 4 : 5); }
/* Build into one geometrically growing buffer. Concatenating the full
 * prefix on every iteration costs quadratic time for long lists. */
static void extend_text(Obj *out, const char *part, size_t n) {
    if (n > LLONG_MAX || (uint64_t)out->len + n >= SIZE_MAX)
        fail("text too large");
    long long next = add(out->len, (long long)n);
    if (next >= out->cap) {
        long long cap = out->cap ? out->cap : 64;
        while (cap <= next) {
            if (cap > LLONG_MAX / 2 || (uint64_t)cap > SIZE_MAX / 2)
                fail("text too large");
            cap *= 2;
        }
        out->bytes = grow(out->bytes, (size_t)cap);
        out->cap = cap;
    }
    memcpy(out->bytes + out->len, part, n);
    out->len = next;
    out->bytes[next] = 0;
}
static Obj *list_text(Obj *l) {
    Obj *out = new_obj(TEXT);
    extend_text(out, "[", 1);
    for (long long i = 0; i < l->len; i++) {
        if (i) extend_text(out, ", ", 2);
        if (l->kind == OBJS) {
            Obj *item = l->items[i].o;
            extend_text(out, item->bytes, (size_t)item->len);
        } else {
            char buffer[32];
            int n = snprintf(buffer, sizeof buffer, "%lld", l->items[i].i);
            if (n < 0 || (size_t)n >= sizeof buffer) fail("integer formatting failed");
            extend_text(out, buffer, (size_t)n);
        }
    }
    extend_text(out, "]", 1);
    return out;
}
static void write_text(Obj *t) {
    if (fwrite(t->bytes, 1, (size_t)t->len, stdout) != (size_t)t->len)
        fail("write failed");
}
static void print_text(Obj *t) {
    write_text(t);
    putchar('\n');
}
static long long sum_ints(Obj *items) {
    if (items->kind != INTS)
        fail("sum expects a list of integers");
    long long total = 0;
    for (long long i = 0; i < items->len; i++)
        total = add(total, items->items[i].i);
    return total;
}
