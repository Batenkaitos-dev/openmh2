/*
 * What a play session keeps: the user data folder, the session's name and
 * its log (main.c: rotate_logs). The files are in the user data folder
 * instead of the working directory. Nothing here reaches the game: the
 * core gets the names of its own files only. In the table, DATA is the user
 * data folder and STAMP is the session's start, local time:
 * YYYYMMDD-HHMMSS.
 *
 *   DATA/mh2.ini                         the settings (settings.c), optional
 *   DATA/memcards/Mcd001.ps2             memory card 1 by default (main.c)
 *   DATA/mh2.log                         the log of the session that runs
 *   DATA/mh2.1.log ... mh2.5.log         the logs of the sessions before it
 *                                        (the last five kept): when a session
 *                                        starts, mh2.log becomes mh2.1.log,
 *                                        mh2.1.log becomes mh2.2.log, and so
 *                                        on; the oldest, mh2.5.log, is
 *                                        deleted
 *
 * The memory cards are chosen by name (cards.c has the rules); the core writes
 * CARD.journal, CARD.tmp and CARD.bak beside a card.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#include "mh2host.h"

#ifdef _WIN32
#define SEP "\\"
#else
#define SEP "/"
#endif

static struct {
    int have_data;
    char data[1100];     /* the user data folder, ending in its separator */
    char stamp[40];      /* session_YYYYMMDD-HHMMSS */
    void *log_handle;    /* Windows: the log file's handle, for the core's standard output */
    char log[1400];      /* the log file, when there is one */
} pl;

/* NULL in an automated run (the guard, main.c): SDL_GetPrefPath would make the folder. */
const char *play_data_dir(void)
{
#if !defined(MH2_RELEASE) || defined(MH2_FREECAM_TEST) || defined(MH2_RELTEST)
#if !defined(MH2_RELEASE) || defined(MH2_RELTEST)
    const char *dd = g_cfg.data_dir;   /* --data-dir: a test's own folder, whatever else the run is */
#else
    const char *dd = hfs_getenv("MH2_DATA_DIR");   /* the release test build (set by hand, never shipped): a start with no option, in a folder of its own */
#endif
    if (dd && dd[0]) {
        if (!pl.have_data) {
            snprintf(pl.data, sizeof(pl.data), "%s", dd);
            size_t n = strlen(pl.data);
            if (n && pl.data[n - 1] != '/' && pl.data[n - 1] != '\\' && n + 2 < sizeof(pl.data))
                snprintf(pl.data + n, sizeof(pl.data) - n, "%s", SEP);
            SDL_CreateDirectory(pl.data);
            pl.have_data = 1;
        }
        return pl.data;
    }
#endif
    if (g_cfg.automated)
        return NULL;
    if (!pl.have_data) {
        pl.have_data = -1;
        char *pref = SDL_GetPrefPath("mh2-decomp", "mh2");
        if (pref) {
            snprintf(pl.data, sizeof(pl.data), "%s", pref);
            SDL_free(pref);
            pl.have_data = 1;
        }
    }
    return pl.have_data > 0 ? pl.data : NULL;
}

const char *play_stamp(void)
{
    if (!pl.stamp[0]) {
        time_t t = time(NULL);
        struct tm tm;
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        strftime(pl.stamp, sizeof(pl.stamp), "session_%Y%m%d-%H%M%S", &tm);
    }
    return pl.stamp;
}


/* Keep the logs of the last five sessions: mh2.log becomes mh2.1.log, and so on. */
static void rotate(const char *dir)
{
    char from[1200], to[1200];
    snprintf(to, sizeof(to), "%smh2.5.log", dir);
    hfs_remove(to);
    for (int i = 4; i >= 1; i--) {
        snprintf(from, sizeof(from), "%smh2.%d.log", dir, i);
        snprintf(to, sizeof(to), "%smh2.%d.log", dir, i + 1);
        hfs_rename(from, to);
    }
    snprintf(from, sizeof(from), "%smh2.log", dir);
    snprintf(to, sizeof(to), "%smh2.1.log", dir);
    hfs_rename(from, to);
}

/* The log's file: PATH if given, else DATA/mh2.log after rotating the older logs (an
 * explicit PATH is used as it is, and nothing is rotated). */
static int log_path(const char *path, char *out, size_t cap)
{
    if (path) {
        snprintf(out, cap, "%s", path);
        return 0;
    }
    const char *d = play_data_dir();
    if (!d)
        return -1;
    rotate(d);
    snprintf(out, cap, "%smh2.log", d);
    return 0;
}

/* The log has one writer: a thread of mh2's reads a pipe that is mh2's standard output and error
 * (its own lines, and the renderer's) and the core's (process.c hands the core the pipe), and writes
 * what comes into the log file and to the standard error mh2 had before. Lines from the two
 * processes never overwrite or split each other, even in a file on a network share. */
static struct {
    FILE *file;
    SDL_Thread *thread;
    int orig_out, orig_err;   /* mh2's standard output and error before (-1: none) */
#ifdef _WIN32
    HANDLE rd, wr;
    HANDLE con[2];   /* the numbers of the console's output and error, as they were at the start */
#else
    int rd, wr;
#endif
    volatile int closing;         /* play_log_close has begun: the reader's end is the pipe's end */
    volatile int ended_early;     /* the reader stopped before that (set by the reader) */
    volatile long end_n;          /* what the reader's last read said: 0 the end of the pipe, below 0 an error */
    volatile int end_errno;
} lg;   /* orig_out and orig_err set before use */
static int lg_names;   /* mh2's own lines name no folder from here on (play_log_words) */

/* The bytes of one read: to the old standard error and to the log file. */
static void log_put(const char *buf, size_t n)
{
#ifdef _WIN32
    if (lg.orig_err >= 0)
        _write(lg.orig_err, buf, (unsigned int)n);
#else
    if (lg.orig_err >= 0 && write(lg.orig_err, buf, n) < 0)
        lg.orig_err = -1;
#endif
    fwrite(buf, 1, n, lg.file);
    fflush(lg.file);
}

static int SDLCALL log_reader(void *unused)
{
    (void)unused;
    static char buf[16384];
    for (;;) {
#ifdef _WIN32
        DWORD n = 0;
        if (!ReadFile(lg.rd, buf, sizeof(buf), &n, NULL) || !n) {
            lg.end_n = n ? -1 : 0;
            lg.end_errno = (int)GetLastError();
            break;
        }
#else
        ssize_t n = read(lg.rd, buf, sizeof(buf));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            lg.end_n = (long)n;
            lg.end_errno = n < 0 ? errno : 0;
            break;
        }
#endif
        log_put(buf, (size_t)n);
    }
    lg.ended_early = !lg.closing;
    return 0;
}

/* After the reader has ended: what is still in the pipe (the bytes it did not read) goes to both sinks, the first line saying why the reader
 * stopped when it did so before the close. The write end is closed by now, so what is left is read until the pipe says there is no more. */
static void log_drain(void)
{
    static char buf[16384];
    char note[200];
    int n_note = 0;
    size_t got = 0;
    if (lg.ended_early) {
        n_note = snprintf(note, sizeof(note), "log: the reader stopped early (read gave %ld, errno %d); the rest of the pipe follows\n", lg.end_n, lg.end_errno);
        if (n_note > 0 && (size_t)n_note >= sizeof(note))
            n_note = (int)sizeof(note) - 1;
    }
#ifdef _WIN32
    for (;;) {
        DWORD avail = 0, n = 0;
        if (!PeekNamedPipe(lg.rd, NULL, 0, NULL, &avail, NULL) || !avail)
            break;
        if (!ReadFile(lg.rd, buf, avail < sizeof(buf) ? avail : (DWORD)sizeof(buf), &n, NULL) || !n)
            break;
        if (!got && n_note > 0)
            log_put(note, (size_t)n_note);
        got += n;
        log_put(buf, n);
    }
#else
    fcntl(lg.rd, F_SETFL, fcntl(lg.rd, F_GETFL) | O_NONBLOCK);
    for (;;) {
        ssize_t n = read(lg.rd, buf, sizeof(buf));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        if (!got && n_note > 0)
            log_put(note, (size_t)n_note);
        got += (size_t)n;
        log_put(buf, (size_t)n);
    }
#endif
    if (!got && n_note > 0)
        log_put(note, (size_t)n_note);   /* (stopped early, nothing left: the line says so) */
}


int play_log_open(const char *path)
{
    char p[1400];
    if (log_path(path, p, sizeof(p)) != 0)
        return -1;
    lg.file = hfs_fopen(p, "wb");
    if (!lg.file) {
        host_log("cannot write the log %s", p);
        return -1;
    }
    fprintf(stderr, "mh2: the log is %s\n", p);
    fflush(stdout);
    fflush(stderr);
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    if (!CreatePipe(&lg.rd, &lg.wr, &sa, 1 << 16)) {
        fclose(lg.file);
        lg.file = NULL;
        return -1;
    }
    SetHandleInformation(lg.rd, HANDLE_FLAG_INHERIT, 0);
    lg.con[0] = GetStdHandle(STD_OUTPUT_HANDLE);   /* (before the two are closed: play_console_detach) */
    lg.con[1] = GetStdHandle(STD_ERROR_HANDLE);
    lg.orig_out = _dup(1);
    lg.orig_err = _dup(2);
    HANDLE dup = NULL;
    DuplicateHandle(GetCurrentProcess(), lg.wr, GetCurrentProcess(), &dup, 0, FALSE, DUPLICATE_SAME_ACCESS);
    int fd = dup ? _open_osfhandle((intptr_t)dup, _O_BINARY) : -1;
    if (fd >= 0) {
        _dup2(fd, 1);
        _dup2(fd, 2);
        _close(fd);
    }
    SetStdHandle(STD_OUTPUT_HANDLE, lg.wr);
    SetStdHandle(STD_ERROR_HANDLE, lg.wr);
    pl.log_handle = lg.wr;
#else
    int fds[2];
    if (pipe(fds) != 0) {
        fclose(lg.file);
        lg.file = NULL;
        return -1;
    }
    lg.rd = fds[0];
    lg.wr = fds[1];
    fcntl(lg.rd, F_SETFD, FD_CLOEXEC);
    fcntl(lg.wr, F_SETFD, FD_CLOEXEC);   /* the core gets it as its fds 1 and 2 */
    lg.orig_out = dup(1);
    lg.orig_err = dup(2);
    if (lg.orig_out >= 0)
        fcntl(lg.orig_out, F_SETFD, FD_CLOEXEC);
    if (lg.orig_err >= 0)
        fcntl(lg.orig_err, F_SETFD, FD_CLOEXEC);
    dup2(lg.wr, 1);
    dup2(lg.wr, 2);
#endif
    setvbuf(stdout, NULL, _IONBF, 0);
    lg.thread = SDL_CreateThread(log_reader, "mh2-log", NULL);
    snprintf(pl.log, sizeof(pl.log), "%s", p);
    host_log("log: %s", p);
    return 0;
}

/* The start of a path in a line: a drive with its separator, or a share. */
static int path_at(const char *line, const char *s)
{
    if (s[0] == '\\' && s[1] == '\\')
        return 1;
    int c = s[0] | 32, before = s == line ? ' ' : s[-1] | 32;
    return c >= 'a' && c <= 'z' && s[1] == ':' && (s[2] == '\\' || s[2] == '/') && !(before >= 'a' && before <= 'z');
}

/* A line of mh2's own for the log, once a release has let go of its console (Windows): each path is cut to its last name. Those lines did not reach the log before, and
 * the player's account and folders are in it only where the core's lines have always named them. A path ends before the next one, at the last separator
 * of what is between: words after it stay, and no blank or comma in a folder's name leaves a piece of it behind. */
void play_log_words(char *line)
{
    if (!lg_names)
        return;
    char *r = line, *w = line;
    while (*r) {
        if (!path_at(line, r)) {
            *w++ = *r++;
            continue;
        }
        char *e = r + 2;
        while (*e && !path_at(r, e))
            e++;
        char *last = e;   /* one past the last separator */
        while (last[-1] != '\\' && last[-1] != '/')
            last--;
        if (last == e || strchr(" ),;:\"'", *last)) {   /* the path ends with its separator: the name before it */
            char *p = last - 1;
            while (p > r && (p[-1] == '\\' || p[-1] == '/'))
                p--;
            char *q = p;
            while (q > r && q[-1] != '\\' && q[-1] != '/')
                q--;
            memmove(w, q, (size_t)(p - q));
            w += p - q;
        }
        r = last;
        while (r < e)
            *w++ = *r++;
    }
    *w = 0;
}

#ifdef _WIN32
/* FreeConsole closes the console's output and error handles by the numbers they had at the start. play_log_open has closed those two since, so by now something else of mh2's stands
 * there: the log's pipe, a thread, an event, whatever was made next. While the two numbers are protected FreeConsole can close neither. A number that is free is taken first (by
 * one more handle of the pipe, in mine), so that no other thread gets it in between. */
static void log_numbers_protect(HANDLE mine[2])
{
    HANDLE more[32];
    int n = 0;
    for (int i = 0; i < 2; i++) {
        DWORD flags;
        mine[i] = NULL;
        while (lg.con[i] && !GetHandleInformation(lg.con[i], &flags) && n < 32) {
            HANDLE h = NULL;
            if (!DuplicateHandle(GetCurrentProcess(), lg.wr, GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS))
                break;
            if (h == lg.con[i])
                mine[i] = h;
            else
                more[n++] = h;
        }
        SetHandleInformation(lg.con[i], HANDLE_FLAG_PROTECT_FROM_CLOSE, HANDLE_FLAG_PROTECT_FROM_CLOSE);
    }
    while (n > 0)
        CloseHandle(more[--n]);
}

static void log_numbers_release(HANDLE mine[2])
{
    for (int i = 0; i < 2; i++) {
        SetHandleInformation(lg.con[i], HANDLE_FLAG_PROTECT_FROM_CLOSE, 0);
        if (mine[i])
            CloseHandle(mine[i]);
    }
}

/* FreeConsole closes the output and error handles that came with the console by their numbers, and the log's pipe stands under those by then (play_log_open closed them, and the next
 * handles made took the numbers): no line of mh2's own reached the log after it. The numbers just freed are given to the next handles made once more, so the
 * pipe's handle is made until file descriptors 1 and 2 have theirs back. (_dup2 would first close the number, which can be the new handle's own by then.) */
static void log_fds_again(void)
{
    HANDLE want[2], more[32];
    int have[2], n = 0;
    for (int i = 0; i < 2; i++) {
        want[i] = (HANDLE)_get_osfhandle(i + 1);
        have[i] = GetFileType(want[i]) == FILE_TYPE_PIPE;
    }
    while ((!have[0] || !have[1]) && n < 32) {
        HANDLE h = NULL;
        if (!DuplicateHandle(GetCurrentProcess(), lg.wr, GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS))
            break;
        if (!have[0] && h == want[0])
            have[0] = 1;
        else if (!have[1] && h == want[1])
            have[1] = 1;
        else
            more[n++] = h;
    }
    while (n > 0)
        CloseHandle(more[--n]);
    SetStdHandle(STD_OUTPUT_HANDLE, lg.wr);
    SetStdHandle(STD_ERROR_HANDLE, lg.wr);
    clearerr(stdout);
    clearerr(stderr);
}
#endif

/* Play, with the log open: a console that is mh2's alone (a double-click; Windows opens one for a
 * console program) holds nothing but the log's name, and closing it would stop mh2 and the core at
 * once, in mid-session. mh2 lets it go; the core then starts without one (process.c).
 * Started from a command prompt, mh2 shares that console and keeps it. */
void play_console_detach(void)
{
#ifdef _WIN32
    DWORD ids[2];
    if (!lg.file || GetConsoleProcessList(ids, 2) != 1)
        return;
    int protect = 1;
    HANDLE mine[2];
    if (protect)
        log_numbers_protect(mine);
    const BOOL gone = FreeConsole();
    if (protect)
        log_numbers_release(mine);
    if (gone) {
            log_fds_again();
        lg_names = 1;
        host_log("the console window is closed (the log has everything)");
    }
#endif
}

/* At the end (after the core): mh2's standard output and error back, the pipe drained, the file
 * closed. */
void play_log_close(void)
{
    if (!lg.file)
        return;
    fflush(stdout);
    fflush(stderr);
    lg.closing = 1;
#ifdef _WIN32
    if (lg.orig_out >= 0)
        _dup2(lg.orig_out, 1);
    if (lg.orig_err >= 0)
        _dup2(lg.orig_err, 2);
    CloseHandle(lg.wr);
#else
    if (lg.orig_out >= 0)
        dup2(lg.orig_out, 1);
    if (lg.orig_err >= 0)
        dup2(lg.orig_err, 2);
    close(lg.wr);
#endif
    if (lg.thread)
        SDL_WaitThread(lg.thread, NULL);   /* until every writer has closed the pipe */
    lg.thread = NULL;
    log_drain();   /* what the reader left in the pipe, if it stopped before the end */
    fclose(lg.file);
    lg.file = NULL;
}

const char *play_log_path(void)
{
    return pl.log[0] ? pl.log : NULL;
}

void *play_log_handle(void)
{
    return pl.log_handle;
}

