/* POSIX wall time from process start through checked exit. No shell in the timed path. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static void error(const char *s) { perror(s); exit(EXIT_FAILURE); }
static int64_t now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) error("clock_gettime");
    return (int64_t)t.tv_sec * INT64_C(1000000000) + t.tv_nsec;
}
static uint32_t state = 1101;
static uint32_t next(void) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}
static int64_t run(const char *path, const char *expected) {
    int fd[2], status;
    char data[256];
    size_t n = 0;
    if (pipe(fd) < 0) error("pipe");
    int64_t start = now();
    pid_t pid = fork();
    if (pid < 0) error("fork");
    if (pid == 0) {
        close(fd[0]);
        if (dup2(fd[1], STDOUT_FILENO) < 0) _exit(126);
        close(fd[1]);
        execl(path, path, (char *)0);
        _exit(127);
    }
    close(fd[1]);
    while (n < sizeof data) {
        ssize_t got = read(fd[0], data+n, sizeof data-n);
        if (got < 0 && errno == EINTR) continue;
        if (got < 0) error("read");
        if (!got) break;
        n += (size_t)got;
    }
    close(fd[0]);
    while (waitpid(pid, &status, 0) < 0) if (errno != EINTR) error("waitpid");
    int64_t elapsed = now() - start;
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 ||
        n != strlen(expected) || memcmp(data, expected, n)) {
        fprintf(stderr, "Unexpected output or exit status for %s\n",path);
        exit(EXIT_FAILURE);
    }
    return elapsed;
}
int main(int argc, char **argv) {
    const char *cases[] = {"numeric", "wide", "orders", "find","shop","dot","range","columns","frames","sum"};
    const char *values[] = {"750599939293184\n", "27418815847464960\n",
                             "REFUS | 42 | 20 carnets\n1\n42 | 2 carnets\n", "32500000\n",
                             "5000\n5000\n0\n5000\n6500000\n","375282789777408\n","-2097152\n",
                             "9245122560\n","140000700000\n","-4194304\n"};
    if (argc < 3 || argc > 9) return 2;
    const char *seed = getenv("TITUS_BENCH_SEED");
    if (seed) {
        char *end;
        errno = 0;
        unsigned long parsed = strtoul(seed, &end, 10);
        if (errno || *end || !parsed || parsed > UINT32_MAX) return 2;
        state = (uint32_t)parsed;
    }
    int count = argc-1;
    puts("case\ttrial\tposition\tbuild\telapsed_ns");
    const char *only=getenv("TITUS_BENCH_CASE");
    for (size_t c=0; c<sizeof cases/sizeof *cases; ++c) {
        if(only&&strcmp(only,cases[c]))continue;
        for (int t=-1; t<=31; ++t) {
            int order[8];
            for (int i=0; i<count; ++i) order[i]=i+1;
            for (int i=count-1; i>0; --i) {
                int j = (int)(next() % (uint32_t)(i+1));
                int tmp=order[i]; order[i]=order[j]; order[j]=tmp;
            }
            for (int i=0; i<count; ++i) {
                char path[256];
                int n=snprintf(path,sizeof path,"./%s-%s",argv[order[i]],cases[c]);
                if (n<0 || (size_t)n>=sizeof path) return 2;
                int64_t ns=run(path,values[c]);
                if (t>0) printf("%s\t%d\t%d\t%s\t%" PRId64 "\n",cases[c],t,i+1,argv[order[i]],ns);
            }
            fflush(stdout);
        }
    }
    return ferror(stdout) != 0;
}
