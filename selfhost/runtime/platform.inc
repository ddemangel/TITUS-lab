/* Native Windows file resources and process control. */
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <io.h>
#include <direct.h>
extern int win_module_dir(const char *);
extern int win_database(const char *);
extern int win_key(const char *,int);
extern int win_build(const char *,const char *,size_t,const char *);
extern int win_dispatch(const char *const *,int,int);
extern int win_read(const char *);
extern int win_standalone(const char *,const char *,size_t,const char *,size_t,size_t,size_t);
extern char *win_self(void);
static char *win_absolute(const char *p, char *unused){
    char *s=_fullpath(NULL,p,0);
    if(s) for(char *j=s;*j;j++) if(*j=='\\')*j='/';
    return s;
}
#define realpath win_absolute
#define mkdir(p,m) _mkdir(p)
#define fsync _commit
