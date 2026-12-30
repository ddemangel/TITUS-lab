/* A snapshot is loaded once, as data. Never open the application's live
   database or execute application queries. Reject WAL-format snapshots. */
#ifndef SQLITE_DESERIALIZE_READONLY
#define SQLITE_DESERIALIZE_READONLY 4
int sqlite3_deserialize(sqlite3 *,const char *,unsigned char *,long long,long long,unsigned);
#endif
static int columns_match(sqlite3 *db,const char *name){
    const char *sql="SELECT name,upper(type),\"notnull\",pk,hidden "
                    "FROM pragma_table_xinfo(?1) ORDER BY cid";
    sqlite3_stmt *a=NULL,*b=NULL;
    int rows=0,ok=sqlite3_prepare_v2(schema,sql,-1,&a,NULL)==SQLITE_OK &&
        sqlite3_prepare_v2(db,sql,-1,&b,NULL)==SQLITE_OK &&
        sqlite3_bind_text(a,1,name,-1,SQLITE_TRANSIENT)==SQLITE_OK &&
        sqlite3_bind_text(b,1,name,-1,SQLITE_TRANSIENT)==SQLITE_OK;
    while(ok){
        int x=sqlite3_step(a),y=sqlite3_step(b);
        if(x==SQLITE_DONE&&y==SQLITE_DONE)break;
        if(x!=SQLITE_ROW||y!=SQLITE_ROW){ok=0;break;}
        ++rows;
        for(int i=0;i<5;i++){
            const unsigned char *l=sqlite3_column_text(a,i),*r=sqlite3_column_text(b,i);
            if(!l||!r||strcmp((const char *)l,(const char *)r)){ok=0;break;}
        }
    }
    sqlite3_finalize(a);sqlite3_finalize(b);
    return ok&&rows;
}
N r_zAgainst(Obj *path){
    if(!schema)fail("SQL snapshot requires a CREATE TABLE declaration");
    Obj *image=file_data(path,48*1024*1024);
    sqlite3 *db=NULL;
    sqlite3_stmt *tables=NULL;
    int seen=0;
    int ok=image->len>=100&&!memcmp(image->bytes,"SQLite format 3",16)&&
        image->bytes[18]==1&&image->bytes[19]==1&&
        sqlite3_open_v2(":memory:",&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,NULL)==SQLITE_OK&&
        sqlite3_deserialize(db,"main",(unsigned char *)image->bytes,image->len,image->len,
                            SQLITE_DESERIALIZE_READONLY)==SQLITE_OK&&
        sqlite3_exec(db,"PRAGMA trusted_schema=OFF; PRAGMA query_only=ON",NULL,NULL,NULL)==SQLITE_OK&&
        sqlite3_set_authorizer(db,restrict_sql,NULL)==SQLITE_OK&&
        sqlite3_prepare_v2(schema,"SELECT name FROM sqlite_schema WHERE type='table' AND "
            "name NOT GLOB 'sqlite_*' ORDER BY name",-1,&tables,NULL)==SQLITE_OK;
    while(ok){
        int rc=sqlite3_step(tables);
        if(rc==SQLITE_DONE)break;
        if(rc!=SQLITE_ROW){ok=0;break;}
        const char *name=(const char *)sqlite3_column_text(tables,0);
        ok=name&&columns_match(db,name);
        ++seen;
    }
    sqlite3_finalize(tables);
    if(db&&sqlite3_close(db)!=SQLITE_OK)ok=0;
    release(image);
    if(!ok||!seen)fail("SQL snapshot requires matching table columns in a closed non-WAL backup");
    return 1;
}
