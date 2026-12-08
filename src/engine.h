/* OasisSync - the sync engine: one mirror run from a source drawer to a target drawer
 * (SPEC section 4). Used by "OasisSync RUN" now, by the daemon's jobs later. */
#ifndef ENGINE_H
#define ENGINE_H
#include <exec/types.h>

#define OS_MAXDEPTH 32          /* drawer nesting the walker accepts (SPEC section 8) */
#define OS_BUFDEF 32768UL       /* default copy buffer; halves on failure down to OS_BUFMIN */
#define OS_BUFMIN 4096UL

struct SyncOpts {
    const char *src, *dst;
    int dry;                    /* count and report, change nothing */
    int backup;                 /* keep name.bak when a file is replaced (and the name fits 30) */
    long tolerance;             /* seconds */
    ULONG bufsize;
};

struct SyncStats {
    ULONG seen, copied, replaced, skipped, conflicts, badnames, errors, drawers, bytes;
    ULONG restored, cleaned, nobackup;
    ULONG bufsize, workarea;    /* what was really used */
    ULONG memdrop;              /* largest drop of AvailMem(MEMF_ANY) seen during the run */
    LONG ticks;                 /* elapsed, 1/50 s */
    int aborted;
};

/* Exit code: 0 all done, 5 warnings (conflicts, names skipped), 10 errors, 20 fatal (bad drawers,
 * no memory). Prints one line per event and a summary to the current output. */
int sync_run(const struct SyncOpts *o, struct SyncStats *st);

#endif
