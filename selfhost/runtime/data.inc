/* UTF-8 data values use compact JSON text. Keep numeric tokens intact instead
   of round-tripping them through a binary floating-point representation. */
typedef struct { const char *s; size_t n,i; } Reader;
static int peek_c(Reader *r){return r->i==r->n ? -1 : (unsigned char)r->s[r->i];}
static void blanks(Reader *r){
    while(r->i<r->n && strchr(" \t\r\n",r->s[r->i])) ++r->i;
}
static int eat(Reader *r,int c){
    if(peek_c(r)!=c) return 0;
    ++r->i;return 1;
}
static void need(Reader *r,int c){ if(!eat(r,c)) fail("invalid structured input"); }
static void byte_add(Obj *o,unsigned char c){extend_text(o,(const char*)&c,1);}
static unsigned escaped_code(Reader *r){
    unsigned v=0;
    for(int i=0;i<4;i++){
        int c=peek_c(r);
        if(c<0 || !isxdigit(c)) fail("invalid Unicode escape");
        v=v*16+(c<='9'?c-'0':tolower(c)-'a'+10);
        ++r->i;
    }
    return v;
}
static void unicode_add(Obj *o,unsigned cp){
    if(!cp || (cp>=0xd800 && cp<0xe000) || cp>0x10ffff) fail("invalid Unicode value");
    if(cp<0x80) byte_add(o,cp);
    else{
        if(cp>=0x10000) {byte_add(o,0xf0|(cp>>18));byte_add(o,0x80|((cp>>12)&63));}
        else if(cp>=0x800) byte_add(o,0xe0|(cp>>12));
        if(cp>=0x800) byte_add(o,0x80|((cp>>6)&63));
        else byte_add(o,0xc0|(cp>>6));
        byte_add(o,0x80|(cp&63));
    }
}
static Obj *json_read_string(Reader *r){
    need(r,'"');
    Obj *s=rt_string("");
    for(;;){
        size_t end=json_plain_end(r->s,r->i,r->n);
        if(end>r->i) extend_text(s,r->s+r->i,end-r->i);
        r->i=end;
        if(eat(r,'"'))break;
        if(!eat(r,'\\'))fail("invalid JSON string");
        int c=peek_c(r);
        if(c<0) fail("invalid JSON escape");
        r->i++;
        if(c=='u'){
            unsigned cp=escaped_code(r);
            if(cp>=0xd800 && cp<=0xdbff){
                need(r,'\\');need(r,'u');
                unsigned low=escaped_code(r);
                if(low<0xdc00 || low>=0xe000) fail("invalid surrogate pair");
                cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
            }
            unicode_add(s,cp);
        } else {
            const char *seq="\"\\/bfnrt", *at=strchr(seq,c);
            if(!at) fail("invalid JSON escape");
            byte_add(s,"\"\\/\b\f\n\r\t"[at-seq]);
        }
    }
    return s;
}
static void json_quoted(Obj *to,Obj *s){
    Obj *encoded=r_zJsonEscape(s);
    extend_text(to,encoded->bytes,encoded->len);
    release(encoded);
}
static void digits_required(Reader *r){
    if(!isdigit(peek_c(r))) fail("expected decimal digits");
    do ++r->i;while(isdigit(peek_c(r)));
}
static void json_number(Reader *r){
    eat(r,'-');
    if(!eat(r,'0')) digits_required(r);
    if(eat(r,'.')) digits_required(r);
    if(eat(r,'E')||eat(r,'e')){
        if(!eat(r,'+')) eat(r,'-');
        digits_required(r);
    }
}
static void unique_name(Obj *keys,Obj *key){
    if(keys->len>=1024) fail("too many fields");
    for(N k=0;k<keys->len;k++) if(same(key,keys->items[k].o)) fail("duplicate field");
    push_obj(keys,key);
}
static void json_value(Reader *r,Obj *out,int level,Obj *want,Obj **hit){
    if(level>128) fail("JSON nesting limit exceeded");
    blanks(r);
    int c=peek_c(r);
    if(c=='"'){
        /* A complete unescaped string is already in canonical form.
           Escaped and malformed strings still pass through the decoder. */
        size_t end=json_plain_end(r->s,r->i+1,r->n);
        if(end<r->n && r->s[end]=='"'){
            extend_text(out,r->s+r->i,end+1-r->i);
            r->i=end+1;
        }else{
            Obj *s=json_read_string(r); json_quoted(out,s); release(s);
        }
    }else if(c=='{'||c=='['){
        ++r->i; byte_add(out,c);blanks(r);
        int end=c=='{'?'}':']';
        Obj *keys=rt_list();
        if(!eat(r,end)){
            for(;;){
                blanks(r);
                int found=0;
                if(c=='{'){
                    Obj *key=json_read_string(r);
                    unique_name(keys,key);
                    if(want && same(want,key)) found=1;
                    json_quoted(out,key);release(key);
                    blanks(r); need(r,':');byte_add(out,':');
                }
                N at=out->len;
                json_value(r,out,level+1,NULL,NULL);
                if(found) *hit=text_new(out->bytes+at,out->len-at);
                blanks(r);
                if(eat(r,end))break;
                need(r,',');byte_add(out,',');
            }
        }
        byte_add(out,end);release(keys);
    }else{
        size_t start=r->i;
        if(c=='n'||c=='t'||c=='f'){
            const char *token=c=='n'?"null":c=='t'?"true":"false";
            while(*token) need(r,*token++);
        }else json_number(r);
        extend_text(out,r->s+start,r->i-start);
    }
}
static Obj *decode_data(Obj *s,Obj *key){
    Reader r={s->bytes,(size_t)s->len,0};
    Obj *result=rt_string(""), *hit=NULL;
    json_value(&r,result,0,key,&hit);
    blanks(&r);
    if(r.i!=r.n) fail("trailing data after JSON");
    if(!key) return result;
    release(result);
    if(!hit) fail("missing JSON field");
    return hit;
}
Obj *r_zData(Obj *s){return decode_data(s,NULL);}
/* Store offsets in an immutable canonical JSON object. Build the map
   lazily and publish it only after the entire scan has succeeded. */
typedef struct { size_t key, value, end; } JsonField;
typedef struct { N count; JsonField fields[]; } JsonFields;
static void drop_fields(void *p){free(p);}
static JsonFields *json_fields(Obj *o){
    if(o->destroy==drop_fields)return o->opaque;
    if(o->opaque || o->len<2 || o->bytes[0]!='{')fail("expected JSON object");
    Reader r={o->bytes,(size_t)o->len,1};
    Obj *spans=rt_string(""),*scratch=rt_string("");
    N n=0;
    if(!eat(&r,'}')){
        do{
            if(n>=1024)fail("too many fields");
            JsonField part={r.i,0,0};
            Obj *key=json_read_string(&r);
            release(key);
            need(&r,':');
            part.value=r.i;
            scratch->len=0;
            json_value(&r,scratch,1,NULL,NULL);
            part.end=r.i;
            extend_text(spans,(const char*)&part,sizeof part);
            ++n;
        }while(eat(&r,','));
        need(&r,'}');
    }
    if(r.i!=r.n)fail("trailing data after JSON object");
    JsonFields *map=grow(NULL,sizeof(*map)+(size_t)spans->len);
    map->count=n;
    if(n)memcpy(map->fields,spans->bytes,(size_t)spans->len);
    release(spans);release(scratch);
    o->opaque=map;o->destroy=drop_fields;
    return map;
}
static N json_find(Obj *o,JsonFields *map,Obj *encoded){
    for(N i=0;i<map->count;++i){
        JsonField f=map->fields[i];
        if(f.value-f.key-1==(size_t)encoded->len &&
           !memcmp(o->bytes+f.key,encoded->bytes,encoded->len))return i;
    }
    return -1;
}
Obj *r_zPick(Obj *s,Obj *key){
    JsonFields *map=json_fields(s);
    Obj *name=r_zJsonEscape(key);
    N pos=json_find(s,map,name);
    release(name);
    if(pos<0)fail("missing JSON field");
    JsonField f=map->fields[pos];
    return text_new(s->bytes+f.value,f.end-f.value);
}
static Obj *json_edit(Obj *o,Obj *key,Obj *value){
    JsonFields *map=json_fields(o);
    Obj *encoded=r_zJsonEscape(key);
    N at=json_find(o,map,encoded);
    if(value && at<0 && map->count>=1024)fail("too many fields");
    Obj *out=rt_string("{");
    for(N i=0;i<map->count;++i){
        if(i==at && !value)continue;
        if(out->len>1)byte_add(out,',');
        JsonField f=map->fields[i];
        if(i==at){
            extend_text(out,o->bytes+f.key,f.value-f.key);
            extend_text(out,value->bytes,value->len);
        }else extend_text(out,o->bytes+f.key,f.end-f.key);
    }
    if(at<0 && value){
        if(out->len>1)byte_add(out,',');
        extend_text(out,encoded->bytes,encoded->len);byte_add(out,':');
        extend_text(out,value->bytes,value->len);
    }
    byte_add(out,'}');
    release(encoded);
    /* Recheck depth and the value contract of json_parse after insertion. */
    Obj *result=r_zData(out);
    release(out);
    return result;
}
static Obj *json_keys(Obj *o){
    JsonFields *map=json_fields(o);
    Obj *keys=rt_list();
    for(N i=0;i<map->count;++i){
        Reader r={o->bytes,(size_t)o->len,map->fields[i].key};
        Obj *k=json_read_string(&r);push_obj(keys,k);release(k);
    }
    return keys;
}
static N json_has(Obj *o,Obj *key){
    JsonFields *map=json_fields(o);
    Obj *encoded=r_zJsonEscape(key);
    N pos=json_find(o,map,encoded);
    release(encoded);return pos>=0;
}
Obj *r_zAsText(Obj *s){
    Reader r={s->bytes,(size_t)s->len,0};
    Obj *v=json_read_string(&r);
    if(r.i!=r.n)fail("expected JSON string");
    return v;
}
N r_zAsInt(Obj *s){return r_zNum(s);}
N r_zAsBool(Obj *s){
    if(!strcmp(s->bytes,"true"))return 1;
    if(strcmp(s->bytes,"false"))fail("expected boolean");
    return 0;
}
Obj *r_zDisplay(Obj *s){
    if(s->bytes[0]=='"') return r_zAsText(s);
    if(s->bytes[0]=='t'||s->bytes[0]=='f')return rt_bool(r_zAsBool(s));
    return retain(s);
}
Obj *r_zEncode(Obj *v){return retain(v);}
Obj *r_zFromInt(N n){return rt_number(n);}
Obj *r_zFloat(Obj *s){
    Reader r={s->bytes,(size_t)s->len,0};
    json_number(&r);
    if(r.i!=r.n)fail("expected a decimal");
    return retain(s);
}
Obj *r_zDecimal(N a,N b){
    if(!b) fail("division by zero");
    unsigned long long x=a<0?0ULL-(unsigned long long)a:(unsigned long long)a;
    unsigned long long y=b<0?0ULL-(unsigned long long)b:(unsigned long long)b;
    char buf[64];
    int n=snprintf(buf,sizeof buf,"%s%llu",a && ((a<0)!=(b<0))?"-":"",x/y);
    unsigned __int128 rem=x%y;
    if(rem)buf[n++]='.';
    for(int j=0;j<28 && rem;j++){
        rem*=10;
        buf[n++]=(char)('0'+rem/y);
        rem%=y;
    }
    if(rem)fail("division requires more than 28 decimal places");
    return text_new(buf,n);
}
typedef struct { int sign; N exp; const char *s; N n; } Dec;
static Dec decimal_view(Obj *s){
    Obj *check=r_zFloat(s); release(check);
    const char *p=s->bytes;
    int sign=1;
    if(*p=='-'){ ++p;sign=-1; }
    const char *first=NULL;
    N offset=0,len=0;
    int fraction=0;
    while(*p && *p!='e' && *p!='E'){
        if(*p=='.') fraction=1;
        else{
            if(!first && *p!='0')first=p;
            if(first)++len;
            if(fraction)--offset;
        }
        ++p;
    }
    if(!first) return (Dec){0,0,"",0};
    if(*p){
        char *end=NULL;
        errno=0;
        long e=strtol(p+1,&end,10);
        if(errno||*end||e< -100000||e>100000)fail("decimal exponent out of range");
        offset+=e;
    }
    return (Dec){sign,offset+len,first,len};
}
N r_zCmp(Obj *a,Obj *b){
    Dec x=decimal_view(a), y=decimal_view(b);
    if(x.sign!=y.sign)return x.sign<y.sign?-1:1;
    if(x.exp!=y.exp)return x.exp<y.exp?-x.sign:x.sign;
    for(N i=0;i<x.n||i<y.n;i++){
        if(*x.s=='.')++x.s;
        if(*y.s=='.')++y.s;
        int c=i<x.n?*x.s++:'0',d=i<y.n?*y.s++:'0';
        if(c!=d)return c<d?-x.sign:x.sign;
    }
    return 0;
}
static Obj *csv_field(Reader *r){
    Obj *s=rt_string("");
    if(eat(r,'"')){
        for(;;){
            if(eat(r,'"')){
                if(!eat(r,'"'))break;
                byte_add(s,'"');
            }else{
                if(r->i>=r->n)fail("unterminated CSV field");
                byte_add(s,r->s[r->i++]);
            }
        }
    }else{
        while(r->i<r->n&&!strchr(",\r\n",peek_c(r))){
            if(peek_c(r)=='"')fail("unexpected CSV quote");
            byte_add(s,r->s[r->i++]);
        }
    }
    return s;
}
Obj *r_zCsv(Obj *s){
    Reader r={s->bytes,(size_t)s->len,0};
    Obj *keys=rt_list(), *rows=rt_list();
    int header=1;
    while(r.i<r.n){
        Obj *row=rt_string("{");
        N i=0;
        do{
            Obj *v=csv_field(&r);
            if(header){
                if(!v->len)fail("empty CSV field name");
                unique_name(keys,v);
            }else{
                if(i>=keys->len)fail("CSV width mismatch");
                if(i)byte_add(row,',');
                json_quoted(row,keys->items[i].o);
                byte_add(row,':');
                json_quoted(row,v);
            }
            release(v);i++;
        }while(eat(&r,','));
        if(r.i<r.n){
            if(eat(&r,'\r'))eat(&r,'\n');else need(&r,'\n');
        }
        if(!header){
            if(i!=keys->len)fail("CSV width mismatch");
            byte_add(row,'}');
            push_obj(rows,row);
        }
        header=0;
        release(row);
    }
    release(keys);
    if(header) fail("missing CSV header");
    return rows;
}
static N array_get(Obj *source,N idx,Obj **hit){
    Reader r={source->bytes,(size_t)source->len,0};
    need(&r,'[');
    N n=0;
    if(!eat(&r,']')){
        do{
            Obj *item=rt_string("");
            json_value(&r,item,0,NULL,NULL);
            if(hit && idx==n)*hit=item;
            else release(item);
            ++n;
        }while(eat(&r,','));
        need(&r,']');
    }
    if(hit && (idx<0 || idx>=n))fail("index out of range");
    return n;
}
Obj *r_zIndex(Obj *source,N idx){
    Obj *item=NULL;
    array_get(source,idx,&item);
    return item;
}
N r_zDataLen(Obj *source){
    if(source->len && source->bytes[0]=='{')return json_fields(source)->count;
    return array_get(source,0,NULL);
}
Obj *r_zArray(Obj *items){
    Obj *s=rt_string("[");
    for(N i=0;i<items->len;i++){
        Obj *part=items->items[i].o;
        if(i)byte_add(s,',');
        extend_text(s,part->bytes,part->len);
    }
    byte_add(s,']');
    return s;
}
static void csv_write(Obj *line,Obj *cell){
    int quote=strpbrk(cell->bytes,",\n\r\"")!=NULL;
    if(quote)byte_add(line,'"');
    for(N i=0;i<cell->len;i++){
        char c=cell->bytes[i];
        if(c=='"')byte_add(line,'"');
        byte_add(line,c);
    }
    if(quote)byte_add(line,'"');
}
Obj *r_zCsvText(Obj *source){
    Reader r={source->bytes,(size_t)source->len,0};
    need(&r,'[');
    Obj *out=rt_string(""), *keys=rt_list();
    int first=1;
    do{
        need(&r,'{');
        Obj *cells=rt_list();
        N index=0;
        do{
            Obj *name=json_read_string(&r);
            if(!name->len)fail("expected CSV header");
            if(first){
                unique_name(keys,name);
                if(index)byte_add(out,',');
                csv_write(out,name);
            }
            if(index>=keys->len || !same(name,keys->items[index].o))fail("inconsistent CSV fields");
            ++index;
            release(name);
            need(&r,':');
            if(strchr("{[n",peek_c(&r))) fail("expected scalar CSV value");
            Obj *raw=rt_string("");
            json_value(&r,raw,0,NULL,NULL);
            Obj *v=r_zDisplay(raw);
            push_obj(cells,v);
            release(raw);release(v);
        }while(eat(&r,','));
        need(&r,'}');
        if(first)extend_text(out,"\r\n",2);
        if(cells->len!=keys->len)fail("CSV width mismatch");
        first=0;
        for(N i=0;i<cells->len;i++){
            if(i) byte_add(out,',');
            csv_write(out,cells->items[i].o);
        }
        release(cells);
        extend_text(out,"\r\n",2);
    }while(eat(&r,','));
    need(&r,']'); release(keys);
    return out;
}
/* Read only the local, locked module named by the source. */
Obj *r_zModule(Obj *base,Obj *name){
    if(name->len<1||name->len>64||strspn(name->bytes,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=(size_t)name->len)
        fail("invalid module name");
    Obj *path=rt_string(base->bytes);
    extend_text(path,"/modules",8);
#ifdef _WIN32
    if(!win_module_dir(path->bytes))fail("expected local modules directory");
#else
    struct stat info;
    if(lstat(path->bytes,&info)!=0||!S_ISDIR(info.st_mode))fail("expected local modules directory");
#endif
    extend_text(path,"/",1);
    extend_text(path,name->bytes,name->len);
    extend_text(path,".titus",6);
    Obj *raw=r_zLoad(path);
    release(path);
    if(raw->len>1048576)fail("module too large");
    return raw;
}

/* Bounded exact decimal arithmetic. Each cell represents 10^(i-SCALE).
   The extra carry digit is reserved for intermediate remainders only. */
enum { SCALE=28, DIGITS=38+SCALE };
typedef struct { int d[DIGITS+1]; } Fixed;
static int fixed_read(Fixed *x,Obj *input){
    Dec v=decimal_view(input);
    for(N j=0;j<v.n;++j){
        if(*v.s=='.')++v.s;
        int digit=*v.s++-'0';
        if(!digit)continue;
        N i=SCALE+v.exp-1-j;
        if(i<0||i>=DIGITS)fail("decimal outside 38 integer and 28 fractional digits");
        x->d[i]=digit;
    }
    return v.sign;
}
static int fixed_order(const Fixed *x,const Fixed *y){
    for(int i=DIGITS;i>=0;i--)if(x->d[i]!=y->d[i])return x->d[i]-y->d[i];
    return 0;
}
static void fixed_sub(Fixed *x,const Fixed *y){
    int borrow=0;
    for(int i=0;i<=DIGITS;i++){
        int n=x->d[i]-y->d[i]-borrow;
        borrow=n<0;
        x->d[i]=n+10*borrow;
    }
}
static Obj *decimal_calc(Obj *a,Obj *b,Obj *op){
    Fixed x={{0}},y={{0}},z={{0}};
    int sx=fixed_read(&x,a),sy=fixed_read(&y,b),sign=sx*sy;
    char c=op->bytes[0];
    if(c=='+'||c=='-'){
        if(c=='-')sy=-sy;
        if(sx==sy){
            int carry=0;
            for(int i=0;i<DIGITS;i++){
                int sum=x.d[i]+y.d[i]+carry;
                z.d[i]=sum%10;carry=sum/10;
            }
            if(carry)fail("decimal overflow");
            sign=sx;
        }else if(fixed_order(&x,&y)>=0){
            z=x;fixed_sub(&z,&y);sign=sx;
        }else{
            z=y;fixed_sub(&z,&x);sign=sy;
        }
    }else if(c=='*'){
        int p[DIGITS*2]={0};
        for(int i=0;i<DIGITS;i++)if(x.d[i])
            for(int j=0;j<DIGITS;j++)p[i+j]+=x.d[i]*y.d[j];
        for(int i=0;i<2*DIGITS;i++){
            if(i+1<2*DIGITS)p[i+1]+=p[i]/10;
            int k=p[i]%10;
            if(i<SCALE||i>=SCALE+DIGITS){
                if(k)fail("decimal product exceeds precision");
            }else z.d[i-SCALE]=k;
        }
    }else if(c=='/'){
        if(!sy)fail("division by zero");
        Fixed r={{0}},zero={{0}};
        for(int i=DIGITS+SCALE-1;i>=0;i--){
            for(int j=DIGITS;j>0;j--)r.d[j]=r.d[j-1];
            r.d[0]=i>=SCALE?x.d[i-SCALE]:0;
            int digit=0;
            while(fixed_order(&r,&y)>=0){fixed_sub(&r,&y);++digit;}
            if(i<DIGITS)z.d[i]=digit;
            else if(digit)fail("decimal overflow");
        }
        if(fixed_order(&r,&zero))fail("division requires more than 28 decimal places");
    }else fail("invalid decimal operator");
    int high=DIGITS-1,low=0;
    while(high>=0&&!z.d[high])--high;
    if(high<0)return rt_string("0");
    while(low<SCALE&&!z.d[low])++low;
    char text[DIGITS+3];int n=0;
    if(sign<0)text[n++]='-';
    for(int i=high>SCALE?high:SCALE;i>=low;i--){
        if(i==SCALE-1)text[n++]='.';
        text[n++]=(char)('0'+z.d[i]);
    }
    return text_new(text,n);
}
