#ifndef MH2_CORE_HOST_H
#define MH2_CORE_HOST_H

/*
 * The seam between the platform layer's game-facing files (the pal_ files and the api files:
 * compiled with the game's calling convention, regcall) and the host's C
 * library and operating system. Every function here uses the host's own
 * convention (cdecl), whatever the default is, and is implemented in
 * host_linux.c or host_windows.c, which include the system headers. A file that
 * includes game headers includes this and not <stdio.h> and the like: the
 * game's headers declare libc names of their own (include/libc.h), in the
 * game's convention. See pc/game_flags.txt.
 */
#define HOST __attribute__((cdecl))

/* Prints "mh2-core: MSG" to stderr and aborts (a failed rule, a stub). */
HOST void Host_Fatal(const char *msg) __attribute__((noreturn));
/* The run cannot start with what it was given (a text pack that can't be read, a save state made with another
 * pack): the message goes to the host to show, and the process exits with HOST_EXIT_REFUSED. It is no abort and leaves no
 * dump. Host_Refused() is 1 once this has been called (the end hooks read it). */
#define HOST_EXIT_REFUSED 2
HOST void Host_Refuse(const char *msg) __attribute__((noreturn));
HOST int Host_Refused(void);
/* The same for a stub: "mh2-core: library function NAME was called, and is not written yet". */
HOST void Host_StubFatal(const char *name) __attribute__((noreturn));
/* One line to stderr. */
HOST void Host_Log(const char *msg);
/* Zeroed memory from the host's allocator; not game-visible. NULL if out. */
HOST void *Host_Alloc(unsigned int size);
HOST void Host_Free(void *p);
/* Page protection over whole pages: Host_Protect(p, n, 0) = no access, 1 = read/write. 0 = done. */
HOST int Host_Protect(void *p, unsigned int size, int readWrite);
/* The executable image: its first byte and one past the last (code, data and .bss). */
HOST void Host_ImageRange(unsigned int *lo, unsigned int *hi);
/* An environment variable, or NULL. A value is UTF-8 (on Windows it is read as UTF-16 and converted: the value stays valid). */
HOST const char *Host_Getenv(const char *name);
/* The command line as UTF-8 (main.c, first). On Windows the C library's argv is in the ANSI code page and has already
 * lost every letter outside it, so the program's own UTF-16 command line is read and converted; on Linux nothing changes. */
HOST void Host_Args(int *argc, char ***argv);
/* The page size. */
HOST unsigned int Host_PageSize(void);
/* Zeroed read/write memory at exactly addr (size bytes, whole pages), or NULL
 * when that range is not free. */
HOST void *Host_LowMap(unsigned int addr, unsigned int size);





/* A thread of the process, running FN(ARG) (LOW: below the normal priority), and a counting semaphore to wake it by: for the second pass's threads
 * (gfx_pass_run.c). Host_ThreadStart returns 1 when the thread runs; Host_SemWait waits up to MS milliseconds and returns 1 when it took a count. */
typedef void (HOST *HostThreadFn)(void *arg);
HOST int Host_ThreadStart(HostThreadFn fn, void *arg, int low);
HOST void *Host_SemNew(void);
HOST void Host_SemPost(void *sem);
HOST int Host_SemWait(void *sem, unsigned int ms);
/* What the host's IPC is told at the end (main.c sets them: Ipc_Fatal and
 * Ipc_Exit, pc/core/ipc/core_ipc.h): Host_Fatal and Host_StubFatal call
 * fatal(msg) before aborting, and Host_ExitHook(code) calls onExit(code). NULL:
 * nothing (the tests). */
typedef void (HOST *HostFatalHook)(const char *msg);
typedef void (HOST *HostExitHook)(int code);
HOST void Host_SetEndHooks(HostFatalHook fatal, HostExitHook onExit);
HOST void Host_ExitHook(int code);

#endif
