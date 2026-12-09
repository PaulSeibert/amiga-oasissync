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
    int prune;                  /* after a clean copy phase remove target files that are not on the source */
    ULONG maxprune;             /* the brake: percent of the target's files a prune may remove (default 10) */
    ULONG abortafter;           /* test only: raise CTRL-C after this many buffer blocks (0 = off) */
    const char *const *excl;    /* EXCLUDE patterns (AmigaDOS wildcards, match.c): such names are neither copied nor pruned */
    int nexcl;
};

struct SyncStats {
    ULONG seen, copied, replaced, skipped, conflicts, badnames, errors, drawers, bytes;
    ULONG restored, cleaned, nobackup;
    ULONG pcand, ptot, pdirs;   /* prune: candidate files, files in the target, candidate drawers */
    ULONG pruned, prunedirs;    /* files and drawers removed (or, in DRY, that would be) */
    ULONG dryadds;              /* DRY: files the copy phase would add (the real run's target has them) */
    int pskipped;               /* the brake held the prune back */
    ULONG bufsize, workarea;    /* what was really used */
    ULONG memdrop;              /* largest drop of AvailMem(MEMF_ANY) seen during the run */
    LONG ticks;                 /* elapsed, 1/50 s */
    int aborted;
};

/* Exit code: 0 all done, 5 warnings (conflicts, names skipped, prune held back by the brake), 10 errors
 * (also: a volume is missing and the job was skipped, a disk is full, CTRL-C), 20 fatal (bad drawers,
 * no memory). Prints one line per event and a summary to the current output. */
int sync_run(const struct SyncOpts *o, struct SyncStats *st);

/* Where the lines go. NULL (the default) = the current output; the daemon sets a function that writes
 * them to its log. */
extern void (*sync_sink)(const char *line);

#endif
