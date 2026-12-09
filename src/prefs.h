/* OasisSync - the S:OasisSync.prefs parser (SPEC section 9). Plain C, no OS calls: it is compiled for
 * the PC too and tested by tests/test_prefs.c. The text is parsed line by line; a bad line is reported
 * with its number (and never stops the parse), the default stays in force. */
#ifndef PREFS_H
#define PREFS_H

#define PF_MAXJOBS   8
#define PF_MAXEXCL   16          /* EXCLUDE patterns over all jobs */
#define PF_NAME      32          /* job name incl. the NUL */
#define PF_PATH      128         /* path incl. the NUL */
#define PF_PAT       40          /* pattern incl. the NUL */
#define PF_LINEMAX   400         /* longest line the parser accepts */

struct PrefJob {
    char name[PF_NAME];
    char src[PF_PATH], dst[PF_PATH];
    unsigned long every;         /* minutes; 0 = only on request */
    int prune;
    unsigned long maxprune;      /* percent, default 10 */
    int excl0, nexcl;            /* this job's patterns are Prefs.excl[excl0 .. excl0 + nexcl - 1] */
    int line;                    /* where the JOB line is */
    char snap[PF_PATH];          /* SNAPSHOT archive (full path, ends in .lha); empty = none (SPEC 10) */
    int snap_dated;              /* SNAPSHOT ... DATED: -YYYYMMDD-HHMM before the .lha */
};

struct Prefs {
    int njobs;
    struct PrefJob job[PF_MAXJOBS];
    int nexcl;
    char excl[PF_MAXEXCL][PF_PAT];
    char log[PF_PATH];           /* default "RAM:OasisSync.log" */
    unsigned long buffer_kb;     /* 4..64, default 32 */
    long tolerance;              /* seconds, default 2 */
    int priority;                /* -10..0, default -5 */
    char lha[PF_PATH];           /* LHA program; empty = C:LhA */
};

typedef void (*PrefsErr)(int line, const char *msg, void *ud);

void prefs_defaults(struct Prefs *p);
/* Parse `len` bytes of text into p (which must hold the defaults). Every problem calls err(line, msg, ud)
 * and is counted; the number of problems is returned. Not re-entrant (static scratch). */
int prefs_parse(const char *text, unsigned long len, struct Prefs *p, PrefsErr err, void *ud);

#endif
