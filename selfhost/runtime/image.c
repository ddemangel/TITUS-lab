/* Prelinked runtime for the direct backend. The entry and its relative
   branches are filled by the compiler before a new executable is created. */
#include "rt.h"
#include "image.h"
typedef void (*Service)(void);
#define SERVICE(fn) (Service)fn,
#ifdef TITUS_SMALL
#define FULL(fn) NULL,
#else
#define FULL(fn) SERVICE(fn)
#endif
static const Service api[] = {
#include "services.def"
};
#undef SERVICE
#if defined(__APPLE__)
#define ENTRY "_tt_entry"
#define BEFORE ".globl _tt_kit_head\n.no_dead_strip _tt_kit_head\n_tt_kit_head:\n"
#define ALT ".alt_entry _tt_entry\n"
#else
#define ENTRY "tt_entry"
#define BEFORE ""
#define ALT ""
#endif
__asm__(".text\n.balign 16\n" BEFORE ".ascii \"" IMAGE_MAGIC "\"\n.globl " ENTRY "\n"
        ALT ENTRY ":\n.zero " STR(IMAGE_LIMIT) "\n.ascii \"END-" IMAGE_MAGIC "\"\n");
#ifdef _WIN32
__attribute__((sysv_abi))
#endif
extern N tt_entry(const Service *api, const N *params);
int main(int argc, char **argv) {
    rt_start(argc,argv);
    tt_entry(api,NULL);
    rt_close();
    return 0;
}
