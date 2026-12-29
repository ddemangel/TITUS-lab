/* Only a leaf primitive is unwound. A branch in the typed IR selects catch. */
static void guard_end(void){
    guard_active=false;
    for(size_t i=0;i<used_slots;i++)if(tracked[i])tracked[i]->tracker=0;
    if(tracked!=local_tracking)free(tracked);
    tracked=NULL;slot_capacity=used_slots=0;
}
static void discard_guard(void){
    guard_active=false;
    for(size_t i=0;i<used_slots;i++){
        Obj *o=tracked[i];if(!o)continue;
        if(o->destroy)o->destroy(o->opaque);
        free(o->items);free(o->bytes);free(o);tracked[i]=NULL;--live_objects;
    }
    guard_end();
}
/* Keep setjmp in the leaf's own frame. Never replace a live jump target. */
#define GUARDED(fallback) do { \
    if(guard_active)fail("nested runtime guard"); \
    if(setjmp(guard_target)){discard_guard();return fallback;} \
    guard_active=true; \
} while(0)
#define SAFE_O(call) GUARDED(rt_string(""));Obj *out=(call);guard_end();return out
#define SAFE_I(call) GUARDED(0);N out=(call);guard_end();return out
Obj *r_zSafeData(Obj *s){SAFE_O(r_zData(s));}
Obj *r_zSafePick(Obj *s,Obj *k){SAFE_O(r_zPick(s,k));}
N r_zSafeInt(Obj *s){SAFE_I(r_zAsInt(s));}
Obj *r_zSafeText(Obj *s){SAFE_O(r_zAsText(s));}
Obj *r_zSafeDecimal(N x,N y){SAFE_O(r_zDecimal(x,y));}
Obj *r_zSafeIndex(Obj *s,N i){SAFE_O(r_zIndex(s,i));}
N r_zSafeItemI(Obj *s,N i){SAFE_I(rt_get_i(s,i));}
Obj *r_zSafeItemO(Obj *s,N i){SAFE_O(rt_get_o(s,i));}
N r_zSafeMath(N x,N y,Obj *op){
    SAFE_I(op->bytes[0]=='+'?add(x,y):op->bytes[0]=='-'?sub(x,y):mul(x,y));
}
Obj *r_zSchemaRead(Obj *q){return r_zSchema(q,2);}
Obj *r_zShowRows(Obj *rows){
    Obj *out=rt_string("[");
    for(N i=0;i<rows->len;i++){
        Obj *row=rows->items[i].o;
        if(i)extend_text(out,", ",2);
        byte_add(out,'[');
        for(N j=0;j<row->len;j++){
            if(j)extend_text(out,", ",2);
            if(row->mask>>j&1)json_quoted(out,row->items[j].o);
            else {Obj *v=to_text(row->items[j].i);extend_text(out,v->bytes,v->len);release(v);}
        }
        byte_add(out,']');
    }
    byte_add(out,']');return out;
}
N r_zFailed(N recover){
    if(caught[0]&&!recover){current_line=caught_line;fail(caught);}
    return caught[0]!=0;
}
Obj *r_zError(void){
    char msg[1200];
    snprintf(msg,sizeof msg,"line %d: %s",caught_line,caught);
    caught[0]=0;return rt_string(msg);
}
N r_zAssert(N ok,Obj *reason){if(!ok)capture_fault(reason->len?reason->bytes:"assertion failed");return ok;}
N r_zDeny(Obj *reason){capture_fault(reason->bytes);return 0;}
N r_zGuardWrite(N on){guard_write=(int)on;return 1;}
N r_zTryBegin(N db,Obj *scope_name,Obj *key){
    if(guard_active)fail("nested runtime guard");
    if(setjmp(guard_target)){discard_guard();once_abort();digest=NULL;return 0;}
    guard_active=true; N ok=rt_begin(db,scope_name,key);guard_end();return ok;
}
Obj *r_zSqlAtom(Obj *o){
    if(o->bytes[0]=='"')return r_zSafeText(o);
    if(isdigit((unsigned char)o->bytes[0])||o->bytes[0]=='-'){
        N value=r_zSafeInt(o);return to_text(value);
    }
    capture_fault("expected text or integer for SQL binding");return rt_string("");
}

/* A bounded sum of squares. Neither the items nor the backing store escape.
   Untrusted, full-width values always have a checked scalar path. */
#ifdef TITUS_LLVM_AVX2
extern N tt_squares_avx2(const Item *items, N count);
extern N tt_dot_avx2(const Item *left,const Item *right,N count);
_Static_assert(sizeof(Item)==8, "expected 64-bit list slots");
#endif
static N sum_squares(Obj *xs) {
    if(xs->kind!=INTS) fail("sum_squares expects a list of integers");
    const Item *items=xs->items;
    N len=xs->len, i=0, total=0;
#ifdef TITUS_LLVM_AVX2
    /* Every accepted operand lies in [-32768,32767]. In this range the
       sum of at most 2^33-1 squares, and every prefix, fits into int64. */
    if(len>=32 && len<=LLONG_MAX/1073741824LL && (uint64_t)items[0].i+32768u<65536u && __builtin_cpu_supports("avx2")){
        N count=len-len%4;
        N result=tt_squares_avx2(items,count);
        if(result>=0){total=result;i=count;}
    }
#endif
    for(;i<len;i++){
        N x=items[i].i;
        total=add(total,mul(x,x));
    }
    return total;
}
N r_zSafeSquares(Obj *xs){SAFE_I(sum_squares(xs));}

/* The exact dot operation rejects different lengths. A lowered range loop
   reads len(left) items. Evaluate its valid prefix in order before reporting
   a missing right element, so an earlier overflow still wins. */
static N checked_dot(Obj *left,Obj *right,bool exact){
    if(left->kind!=INTS||right->kind!=INTS)fail("dot expects two integer lists");
    if(exact&&left->len!=right->len)fail("dot needs lists of equal length");
    N len=left->len<right->len?left->len:right->len;
    const Item *x=left->items,*y=right->items;
    N total=0,i=0;
#ifdef TITUS_LLVM_AVX2
    /* Both operands must fit in signed 16 bits for the speculative result.
       Each absolute prefix sum is then < 2^63, including the scalar tail.
       LLONG_MIN cannot be a valid SIMD result under these bounds. */
    if(len>=32&&len<=LLONG_MAX/1073741824LL&&__builtin_cpu_supports("avx2")&&
       (uint64_t)x[0].i+32768u<65536u&&(uint64_t)y[0].i+32768u<65536u){
        N count=len-len%4;
        N result=tt_dot_avx2(x,y,count);
        if(result!=LLONG_MIN){total=result;i=count;}
    }
#endif
    for(;i<len;i++)total=add(total,mul(x[i].i,y[i].i));
    if(left->len>len)fail("index out of range");
    return total;
}
N r_zSafeDot(Obj *x,Obj *y){SAFE_I(checked_dot(x,y,true));}
N r_zSafePrefixDot(Obj *x,Obj *y){SAFE_I(checked_dot(x,y,false));}
static Obj *number_column(Obj *rows,N field){
    if(field<0||field>=rows->len||rows->items[field].o->kind!=INTS)fail("invalid numeric field");
    return rows->items[field].o;
}
Obj *r_zColumnI(Obj *rows,N field){
    /* Always return an independent snapshot. Mutating it must never change
       a query result or another projection. */
    if(rows->kind==COLUMNS){
        Obj *src=number_column(rows,field),*dst=int_buffer((uint64_t)src->len);
        if(src->len)memcpy(dst->items,src->items,(size_t)src->len*sizeof(Item));
        return dst;
    }
    if(rows->len&&rows->kind!=OBJS)fail("column expects records");
    Obj *xs=int_buffer((uint64_t)rows->len);
    for(N i=0;i<rows->len;i++)xs->items[i].i=rt_get_i(rows->items[i].o,field);
    return xs;
}
static N row_dot(Obj *rows,N a,N b){
    if(rows->kind==COLUMNS)
        return checked_dot(number_column(rows,a),number_column(rows,b),true);
    if(rows->len&&rows->kind!=OBJS)fail("expected records");
    N total=0;
    for(N i=0;i<rows->len;i++){
        Obj *row=rows->items[i].o;
        total=add(total,mul(rt_get_i(row,a),rt_get_i(row,b)));
    }
    return total;
}
N r_zSafeRowDot(Obj *rows,N a,N b){SAFE_I(row_dot(rows,a,b));}
