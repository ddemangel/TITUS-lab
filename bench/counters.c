/* GNU ld counters for calls from TITUS. Shared-library internals are excluded. */
#include <stdio.h>
#include <stdlib.h>
typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
typedef int (*callback)(void *, int, char **, char **);
static unsigned long allocations, resizes, prepares, execs, steps;
void *__real_malloc(size_t);
void *__real_calloc(size_t,size_t);
void *__real_realloc(void *,size_t);
int __real_sqlite3_prepare_v2(sqlite3*,const char*,int,sqlite3_stmt**,const char**);
int __real_sqlite3_exec(sqlite3*,const char*,callback,void*,char**);
int __real_sqlite3_step(sqlite3_stmt*);
void *__wrap_malloc(size_t n){allocations++;return __real_malloc(n);}
void *__wrap_calloc(size_t n,size_t size){allocations++;return __real_calloc(n,size);}
void *__wrap_realloc(void *ptr,size_t n){
    if(ptr)resizes++;else allocations++;
    return __real_realloc(ptr,n);
}
int __wrap_sqlite3_prepare_v2(sqlite3 *db,const char *sql,int n,sqlite3_stmt **out,const char **end){
    prepares++;return __real_sqlite3_prepare_v2(db,sql,n,out,end);
}
int __wrap_sqlite3_exec(sqlite3 *db,const char *sql,callback cb,void *arg,char **msg){
    execs++;return __real_sqlite3_exec(db,sql,cb,arg,msg);
}
int __wrap_sqlite3_step(sqlite3_stmt *st){steps++;return __real_sqlite3_step(st);}
__attribute__((destructor)) static void report(void){
    fprintf(stderr,"%lu\t%lu\t%lu\t%lu\t%lu\n",allocations,resizes,prepares,execs,steps);
}
