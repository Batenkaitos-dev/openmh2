/* The log's pipe (play.c): bytes left in the pipe after the reader has stopped are found in both sinks after the close.
 *   play_log_test FOLDER drain    the reader is stopped after its next read, one line is written after it, play_log_close drains: the log file and the
 *                                 old standard error (a file here) both hold the line, and the line saying that the reader stopped early comes first
 *   play_log_test FOLDER nodrain  the same with the final drain left out: the line is lost, so the checks fail and the program exits 1 (the control:
 *                                 the CMake test of this one is WILL_FAIL)
 *   play_log_test FOLDER console  (Windows) the program starts itself with a console of its own, as a double-click does, opens the log and lets the console go: a line of the host's
 *                                 and one of standard output written after it are in the log file
 *   play_log_test FOLDER consolecut  the same, and standard error's handle is closed with the console, as FreeConsole did: log_fds_again gives it back
 *   play_log_test FOLDER consolectl  that without log_fds_again: the host's line is lost, so the program exits 1 (the control: WILL_FAIL)
 *   play_log_test FOLDER busy     (Windows) as console, thirty times, while other threads of the program make handles all the time: no line is lost in any, and each ends
 *   play_log_test FOLDER busyctl  the same without log_numbers_protect: in one of them a line is lost or the program hangs on a thread whose handle is gone, so it exits 1 (the control: WILL_FAIL)
 *   play_log_test FOLDER held     the old standard error is a pipe that nobody reads: 5,000 lines are all in the log file, and the log closes within some seconds
 *   play_log_test FOLDER heldctl  the same with the log's reader writing there itself: it never ends, so it is ended after ten seconds and exits 1 (the control: WILL_FAIL)
 *   play_log_test FOLDER slow     that pipe is read, but slowly: everything that found room arrives, and what did not is counted in a line
 *   play_log_test FOLDER words    play_log_words: a line's paths cut to their last names, and the same lines left alone in a build that does not ask for it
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
#include <windows.h>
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

/* play_log_words: {the line, what a release's log gets} */
static int words(void)
{
    static const char *t[][2] = {
        {"paraLLEl-GS renderer loaded (D:\\Games\\Open MH2, the port\\mh2gs.dll)", "paraLLEl-GS renderer loaded (mh2gs.dll)"},
        {"mh2-core started (C:\\Users\\Some One\\AppData\\Roaming\\mh2-decomp\\mh2\\core\\mh2-core.exe, pid 31640)", "mh2-core started (mh2-core.exe, pid 31640)"},
        {"cards: C:\\Users\\Some One\\AppData\\Roaming\\mh2-decomp\\mh2\\cards", "cards: cards"},
        {"cards: copied C:\\Users\\a to b\\x\\Mcd001.ps2 to C:\\Users\\a to b\\cards\\Mcd001.ps2", "cards: copied Mcd001.ps2 to Mcd001.ps2"},
        {"save states: folder C:\\Users\\Some One\\states; Home saves, End loads", "save states: folder states; Home saves, End loads"},
        {"textures: dump off, packs on, folder D:/Some One/packs/ (graphics only)", "textures: dump off, packs on, folder packs (graphics only)"},
        {"translation pack: \\\\server\\Some One\\english\\", "translation pack: english"},
        {"game archive: E:\\", "game archive: E:"},
        {"mh2: 16x super-sampling, 4x-resolution picture", "mh2: 16x super-sampling, 4x-resolution picture"},
        {"see https://example.org/a and section 8: this", "see https://example.org/a and section 8: this"},
        {"cards: memcard1/memcard2 in the settings", "cards: memcard1/memcard2 in the settings"},
        {"", ""},
    };
    int bad = 0;
    char s[300];
    for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        snprintf(s, sizeof(s), "%s", t[i][0]);
        play_log_words(s);
        bad += strcmp(s, t[i][0]) != 0;   /* a build that does not ask for it: as it was */
    }
    play_log_test(4);
    for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        snprintf(s, sizeof(s), "%s", t[i][0]);
        play_log_words(s);
        if (strcmp(s, t[i][1])) {
            printf("play_log_test words: \"%s\" gave \"%s\"\n", t[i][0], s);
            bad++;
        }
    }
    printf("play_log_test words: %d wrong of %d\n", bad, 2 * (int)(sizeof(t) / sizeof(t[0])));
    return bad ? 1 : 0;
}

/* ---- the old standard error stands still, or is slow ---- */
enum { HELD_LINES = 5000 };
static SDL_AtomicInt sHeldDone;
static int sHeldPipe;

static int SDLCALL held_watch(void *arg)
{
    (void)arg;
    for (int i = 0; i < 1000; i++) {
        SDL_Delay(10);
        if (SDL_GetAtomicInt(&sHeldDone))
            return 0;
    }
    _exit(1);   /* (nothing can be said: standard output may be what everything waits for) */
}

static int SDLCALL slow_reader(void *arg)
{
    static char some[2048];
    FILE *f = hfs_fopen((const char *)arg, "wb");
    int n;
    SDL_Delay(300);
    while (f && (n = (int)read(sHeldPipe, some, sizeof(some))) > 0) {
        fwrite(some, 1, (size_t)n, f);
        fflush(f);
        SDL_Delay(1);
    }
    if (f)
        fclose(f);
    return 0;
}

static int held(const char *folder, const char *how)
{
    char logp[1100], errp[1100];
    const int slow = !strcmp(how, "slow");
    snprintf(logp, sizeof(logp), "%s/play_%s_%d.log", folder, how, (int)GETPID());
    snprintf(errp, sizeof(errp), "%s/play_%s_%d.err", folder, how, (int)GETPID());
    int fds[2];
    const int out = dup(1);   /* this test's own words come out of it at the end */
#ifdef _WIN32
    if (_pipe(fds, 4096, _O_BINARY) != 0 || dup2(fds[1], 1) < 0 || dup2(fds[1], 2) < 0)
#else
    if (pipe(fds) != 0 || dup2(fds[1], 1) < 0 || dup2(fds[1], 2) < 0)
#endif
        return 2;
    close(fds[1]);
    sHeldPipe = fds[0];
    if (play_log_open(logp) != 0)
        return 2;
    if (!strcmp(how, "heldctl"))
        play_log_test(6);
    SDL_DetachThread(SDL_CreateThread(held_watch, "watch", NULL));
    if (slow)
        SDL_DetachThread(SDL_CreateThread(slow_reader, "slow", errp));
    for (int i = 0; i < HELD_LINES; i++)
        host_log("line %d of the log, which nobody reads on the other side", i);
    const Uint64 t0 = SDL_GetTicks();
    play_log_close();
    const int ms = (int)(SDL_GetTicks() - t0);
    SDL_SetAtomicInt(&sHeldDone, 1);
    static char all[1 << 20];
    FILE *f = hfs_fopen(logp, "rb");
    const size_t n = f ? fread(all, 1, sizeof(all) - 1, f) : 0;
    if (f)
        fclose(f);
    all[n] = 0;
    int lines = 0;
    char want[80];
    for (const char *s = all; lines < HELD_LINES; lines++) {
        snprintf(want, sizeof(want), "line %d of the log,", lines);
        s = strstr(s, want);
        if (!s)
            break;
    }
    int ok = lines == HELD_LINES && ms < 5000;
    char say[300];
    int k = snprintf(say, sizeof(say), "play_log_test %s: %d of %d lines in the log file, closed in %d ms", how, lines, HELD_LINES, ms);
    if (slow) {   /* what was read on the other side and what is named as left out: together the whole log, by the byte */
        static char e[1 << 20];
        size_t got = 0, left = 0, gaps = 0;
        for (int i = 0; i < 500 && got + left != n; i++) {   /* (the reader is still at the pipe's last bytes: up to 5 s) */
            SDL_Delay(10);
            f = hfs_fopen(errp, "rb");
            size_t m = f ? fread(e, 1, sizeof(e) - 1, f) : 0;
            if (f)
                fclose(f);
            e[m] = 0;
            got = left = gaps = 0;
            const char *s = strchr(e, '\n');   /* (the first line, which names the log, is said before the log is open) */
            for (s = s ? s + 1 : e; *s; s++) {
                unsigned long long miss;
                int len = 0;
                if (*s == '\r')
                    continue;
                if (*s == '\n' && s[1] == 'm' && sscanf(s, "\nmh2: %llu bytes left out here: nobody read them in time. The log file has them.%n", &miss, &len) == 1 && len) {
                    left += (size_t)miss;
                    gaps++;
                    s += len + (s[len] == '\r');   /* (at its line's end) */
                    continue;
                }
                got++;
            }
        }
        ok = ok && got + left == n && got > 65536;
        k += snprintf(say + k, sizeof(say) - (size_t)k, "; read slowly on the other side: %d bytes, %d named as left out (%d times), %d in the log file", (int)got, (int)left, (int)gaps, (int)n);
    }
    say[k++] = '\n';
    if (write(out, say, (unsigned int)k) < 0)
        return 2;
    return ok ? 0 : 1;
}

#ifdef _WIN32
/* A thread that makes handles and keeps them, as the launcher's and the driver's do at any time: it takes a number that has just been closed. */
static SDL_AtomicInt sBusy;
static int SDLCALL busy_thread(void *arg)
{
    enum { KEPT = 4096 };
    static SDL_AtomicInt made;
    (void)arg;
    while (SDL_GetAtomicInt(&sBusy) && SDL_AddAtomicInt(&made, 1) < KEPT * 16)
        (void)CreateEventA(NULL, FALSE, FALSE, NULL);
    return 0;
}

enum { CHILD, CHILD_CUT, CHILD_CTL, CHILD_BUSY, CHILD_BUSYCTL };
static const char *const kChild[] = {"consolechild", "consolechildcut", "consolechildctl", "busychild", "busychildctl"};

/* In a console of its own: the log opened, the console let go, two lines after it. */
static int console_child(const char *logp, int how)
{
    if (play_log_open(logp) != 0)
        return 2;
    if (how == CHILD_CUT)
        play_log_test(7);
    if (how == CHILD_CTL)
        play_log_test(3);
    if (how == CHILD_BUSYCTL)
        play_log_test(5);
    SDL_Thread *t[4] = {0};
    if (how >= CHILD_BUSY) {
        SDL_SetAtomicInt(&sBusy, 1);
        for (int i = 0; i < 4; i++)
            t[i] = SDL_CreateThread(busy_thread, "busy", NULL);
        SDL_Delay(2);
    }
    play_console_detach();
    SDL_SetAtomicInt(&sBusy, 0);
    for (int i = 0; i < 4; i++)
        SDL_WaitThread(t[i], NULL);
    if (GetConsoleWindow())
        return 3;   /* it was not let go: nothing is shown by this run */
    host_log("a line of the host's after the console");
    fputs("a line of standard output after the console\n", stdout);
    play_log_close();
    return 0;
}

static int console(const char *me, const char *folder, int how)
{
    char logp[1100], cmd[2600];
    snprintf(logp, sizeof(logp), "%s/play_con%d_%d.log", folder, how, (int)GETPID());
    snprintf(cmd, sizeof(cmd), "\"%s\" \"%s\" %s", me, logp, kChild[how]);
    STARTUPINFOA si = {.cb = sizeof(si), .dwFlags = STARTF_USESHOWWINDOW, .wShowWindow = SW_HIDE};
    PROCESS_INFORMATION pi;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, NULL, &si, &pi))
        return 2;
    DWORD rc = 99;
    if (WaitForSingleObject(pi.hProcess, how == CHILD_BUSYCTL ? 5000 : 30000) != WAIT_OBJECT_0)
        TerminateProcess(pi.hProcess, 98);
    GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    char *s = slurp(logp);
    int a = holds(s, "a line of the host's after the console"), b = holds(s, "a line of standard output after the console");
    if (how < CHILD_BUSY || rc || !a || !b)
        printf("play_log_test %s: exit %lu; after the console's end the log has the host's line: %s, standard output's: %s\n", kChild[how], (unsigned long)rc, a ? "yes" : "no", b ? "yes" : "no");
    if (rc && how == CHILD_CTL)
        return 0;   /* the control must fail by the lines alone: anything else turns it over */
    free(s);
    return rc == 0 && a && b ? 0 : 1;
}

/* console() thirty times with busy threads beside it: the first loss ends it */
static int busy(const char *me, const char *folder, int how)
{
    enum { TIMES = 30 };
    int n = 0;
    while (n < TIMES && console(me, folder, how) == 0)
        n++;
    printf("play_log_test %s: %d of %d without a loss\n", kChild[how], n, TIMES);
    return n < TIMES;
}
#endif

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: play_log_test FOLDER drain|nodrain|held|heldctl|slow|console|consolecut|consolectl|busy|busyctl|words\n");
        return 2;
    }
    if (!strcmp(argv[2], "words"))
        return words();
    if (!strncmp(argv[2], "held", 4) || !strcmp(argv[2], "slow"))
        return held(argv[1], argv[2]);
#ifdef _WIN32
    for (int how = CHILD; how <= CHILD_BUSYCTL; how++)
        if (!strcmp(argv[2], kChild[how]))
            return console_child(argv[1], how);
    if (!strncmp(argv[2], "console", 7))
        return console(argv[0], argv[1], !argv[2][7] ? CHILD : !strcmp(argv[2], "consolecut") ? CHILD_CUT : CHILD_CTL);
    if (!strncmp(argv[2], "busy", 4))
        return busy(argv[0], argv[1], argv[2][4] ? CHILD_BUSYCTL : CHILD_BUSY);
#endif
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
