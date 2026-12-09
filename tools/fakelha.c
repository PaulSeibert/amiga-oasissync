/* Test helper (never shipped): a stand-in for LhA, so the snapshot tests need no real LhA (which is
 * shareware and never bundled). It is called as LhA is: <program> -r a <archive> #?   with the target as
 * the current drawer. It writes a small text file in place of the archive:
 *     FAKELHA
 *     ARGS <argv[1]>|<argv[2]>|...        the arguments it got (quotes already removed by the shell)
 *     ENTRY <name>                        one line for every entry of the current drawer
 * Three builds from this one file:
 *     fakelha        MODE 0: writes the archive and returns 0
 *     fakelhafail    MODE 1: writes half of it and returns 20 (a failing LhA that leaves a partial file)
 *     fakelhaslow    MODE 2: waits SLOWSECS seconds, then as MODE 0 (a STOP arrives while LhA runs)
 * Kickstart 1.3 (V33) calls only. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>

#ifndef MODE
#define MODE 0
#endif
#ifndef SLOWSECS
#define SLOWSECS 20
#endif

static BPTR out;

static void put(const char *s)
{
    LONG n = 0;
    while (s[n])
        n++;
    Write(out, (APTR)s, n);
}

int main(int argc, char **argv)
{
    int i;
    struct FileInfoBlock *fib;
    BPTR dir;
    char *archive = 0;

    for (i = 1; i + 1 < argc; i++)                      /* the archive is the word after the command letter "a" */
        if (argv[i][0] == 'a' && !argv[i][1]) {
            archive = argv[i + 1];
            break;
        }
    if (!archive)
        return 20;
#if MODE == 2
    Delay(50L * SLOWSECS);
#endif
    out = Open((STRPTR)archive, MODE_NEWFILE);
    if (!out)
        return 20;
    put("FAKELHA\n");
    put("ARGS ");
    for (i = 1; i < argc; i++) {
        if (i > 1)
            put("|");
        put(argv[i]);
    }
    put("\n");
#if MODE == 1
    Close(out);                                          /* half an archive, then a failure */
    return 20;
#endif
    fib = AllocMem(sizeof(*fib), MEMF_PUBLIC | MEMF_CLEAR);
    dir = Lock((STRPTR) "", SHARED_LOCK);                /* the current drawer */
    if (fib && dir && Examine(dir, fib))
        while (ExNext(dir, fib)) {
            put("ENTRY ");
            put((const char *)fib->fib_FileName);
            put("\n");
        }
    if (dir)
        UnLock(dir);
    if (fib)
        FreeMem(fib, sizeof(*fib));
    Close(out);
    return 0;
}
