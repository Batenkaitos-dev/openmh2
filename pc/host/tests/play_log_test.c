/* The log's pipe (play.c): bytes left in the pipe after the reader has stopped are found in both sinks after the close.
 *   play_log_test FOLDER drain    the reader is stopped after its next read, one line is written after it, play_log_close drains: the log file and the
 *                                 old standard error (a file here) both hold the line, and the line saying that the reader stopped early comes first
 *   play_log_test FOLDER nodrain  the same with the final drain left out: the line is lost, so the checks fail and the program exits 1 (the control:
 *                                 the CMake test of this one is WILL_FAIL)
 * A development build's test (the hooks are play_log_test in play.c). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <process.h>
#define GETPID _getpid
#else
#include <fcntl.h>
#include <unistd.h>
#define GETPID getpid
#endif
#include "mh2host.h"
#include "hostfs.h"

HostConfig g_cfg;

void host_log(const char *fmt, ...)
{
    va_list ap;
    fputs("mh2: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}
uint64_t gs_last_vblank(void) { return 0; }
int gs_request_shot(const char *path) { (void)path; return 0; }
int audio_save_recent(const char *path) { (void)path; return 0; }
void progress_mark(int n, unsigned long long vblank, const char *what) { (void)n; (void)vblank; (void)what; }

static char *slurp(const char *path)
{
    FILE *f = hfs_fopen(path, "rb");
    if (!f)
        return NULL;
    static char buf[1 << 16];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    return strdup(buf);
}

static int holds(const char *s, const char *w)
{
    return s && strstr(s, w) != NULL;
}

/* the words in the order given, each after the one before */
static int in_order(const char *s, const char **w, int n)
{
    const char *p = s;
    for (int i = 0; i < n && p; i++) {
        p = strstr(p, w[i]);
        if (p)
            p += strlen(w[i]);
        else
            return 0;
    }
    return p != NULL;
}

static void wait_for(const char *path, const char *word)
{
    for (int i = 0; i < 500; i++) {   /* up to 5 s */
        char *s = slurp(path);
        int ok = holds(s, word);
        free(s);
        if (ok)
            return;
        SDL_Delay(10);
    }
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: play_log_test FOLDER drain|nodrain\n");
        return 2;
    }
    int nodrain = !strcmp(argv[2], "nodrain");
    char logp[1100], errp[1100];
    snprintf(logp, sizeof(logp), "%s/play_log_%d.log", argv[1], (int)GETPID());
    snprintf(errp, sizeof(errp), "%s/play_err_%d.txt", argv[1], (int)GETPID());
    fflush(stderr);
#ifdef _WIN32
    int fd = _open(errp, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, 0644);
    if (fd < 0 || _dup2(fd, 2) < 0)
#else
    int fd = open(errp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0 || dup2(fd, 2) < 0)
#endif
        return 2;
    if (play_log_open(logp) != 0) {
        fprintf(stderr, "play_log_open failed\n");
        return 2;
    }
    if (nodrain)
        play_log_test(2);
    fputs("before\n", stderr);
    wait_for(logp, "before");
    play_log_test(1);   /* the reader stops after its next read */
    fputs("wake\n", stderr);
    wait_for(logp, "wake");
    SDL_Delay(100);
    fputs("tail\n", stderr);   /* nobody reads this */
    play_log_close();
    char *lg = slurp(logp), *er = slurp(errp);
    const char *order[] = {"before", "wake", "the reader stopped early", "tail"};
    int ok = in_order(lg, order, 4) && in_order(er, order, 4);
    printf("play_log_test %s: log file %s, old standard error %s\n", argv[2], in_order(lg, order, 4) ? "has the tail" : "lacks the tail",
           in_order(er, order, 4) ? "has the tail" : "lacks the tail");
    free(lg);
    free(er);
    return ok ? 0 : 1;
}
