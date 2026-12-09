/* OasisSync - the sync engine (SPEC section 4). Written by Paul Seibert, (c) 2026 Desert Palms Software.
 *
 * The walker is iterative: a fixed stack of OS_MAXDEPTH frames, each with its own source lock and a
 * longword-aligned FileInfoBlock, allocated once with AllocMem together with the copy buffer
 * (nothing is allocated per file by this module; 1.3 CLI stacks are only 4 KB). Source and target
 * paths live in two static buffers that every level extends and cuts back. The SOURCE is only
 * locked SHARED, examined and read. Only Kickstart 1.3 (V33) calls. */
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "util.h"
#include "match.h"
#include "dos13.h"
#include "decide.h"
#include "errtab.h"
#include "copy.h"
#include "engine.h"

#define TMPNAME "~osync.tmp"
#define OLDNAME "~osync.old"
#define OLDPARK "~osync.o2"      /* a pending old file moved aside so ~osync.old is free again */
#define NAMEMAX 30               /* longest name an Amiga file system holds */

struct Frame {
    struct FileInfoBlock fib;    /* the drawer being walked (Examine / ExNext) */
    struct DateStamp ddate;      /* the drawer's own date, kept because ExNext overwrites the fib */
    BPTR lock;
    LONG slen, dlen;             /* lengths of sp and dp for this drawer */
    const char *oldname;         /* the pending leftover: OLDNAME or OLDPARK */
    UBYTE tmissing;              /* target drawer does not exist (DRY only) */
    UBYTE oldpending;            /* a leftover ~osync.old waits for its file */
    UBYTE changed;               /* something was written in this target drawer */
    UBYTE orphan;                /* prune: this target drawer is not on the source, all of it goes */
    UBYTE phase;                 /* prune: 0 candidate files, 1 candidate drawers, 2 drawers that stay */
    UBYTE rescan;                /* prune: scan this drawer again (after a removal) */
    UBYTE kept;                  /* prune: something in this candidate drawer stays, so the drawer stays */
};

struct Work {
    struct FileInfoBlock tfib;   /* target examine / size check */
    struct Frame fr[OS_MAXDEPTH];
};

static const struct SyncOpts *O;
static struct SyncStats *S;
static struct Work *W;
static UBYTE *buf;
static ULONG bufsize;
static ULONG mem0;
static int stop;                 /* the whole run stops: disk full, volume gone, CTRL-C */
static int dstroot;              /* length of the target root path, for names in messages */
static char sp[PATHMAX], dp[PATHMAX], tmp[PATHMAX], old[PATHMAX], bak[PATHMAX];
static char line[PATHMAX + 96];
#ifdef OSYNC_COUNT_ALLOC
ULONG os_nalloc;                 /* test build only: AllocMem calls of this program (tools/countalloc.h) */
#endif

/* ---- output ------------------------------------------------------------------------------ */

void (*sync_sink)(const char *line);

static void say(const char *s)
{
    BPTR o;
    if (sync_sink) {
        sync_sink(s);
        return;
    }
    o = Output();
    if (o)
        Write(o, (APTR)s, slen(s));
}

/* does an EXCLUDE pattern of the job match this name? (SPEC 4.11: the whole name, no case, AmigaDOS wildcards) */
static BOOL excluded(const char *name)
{
    int i;
    for (i = 0; i < O->nexcl; i++)
        if (match(O->excl[i], name))
            return TRUE;
    return FALSE;
}

static const char *relname(void)
{
    const char *r = dp + (slen(dp) > dstroot ? dstroot : slen(dp));
    return *r == '/' ? r + 1 : r;
}

static void report_error(LONG err, const char *rel)
{
    const char *nm = os_errname(err);
    S->errors++;
    if (nm)
        fmt(line, "ERROR %ld %s %s\n", err, nm, rel);
    else
        fmt(line, "ERROR %ld %s %s\n", err, dos_errstr(err), rel);
    say(line);
    if (os_erraction(err) == ES_STOPJOB || os_erraction(err) == ES_SKIPJOB) {
        stop = 1;
        say("STOP the target cannot be used any more\n");
    }
}

/* ---- paths and locks ---------------------------------------------------------------------- */

static BOOL extend(char *path, const char *name)
{
    if (slen(path) + slen(name) + 2 > PATHMAX)
        return FALSE;
    path_add(path, name);
    return TRUE;
}

/* drawer path of frame f (the first f->dlen characters of dp) + name into out */
static void inframe(char *out, const struct Frame *f, const char *name)
{
    scopy(out, dp, PATHMAX);
    out[f->dlen] = 0;
    path_add(out, name);
}

/* 1 = drawer, 0 = file, -1 = missing (err 0) or unusable (err set) */
static int kind(const char *path, struct FileInfoBlock *fib, LONG *err)
{
    BPTR l = Lock((STRPTR)path, SHARED_LOCK);
    int k = -1;
    *err = 0;
    if (!l) {
        *err = IoErr();
        if (*err == ERROR_OBJECT_NOT_FOUND || *err == ERROR_DIR_NOT_FOUND)
            *err = 0;
        return -1;
    }
    if (Examine(l, fib))
        k = fib->fib_DirEntryType > 0;
    else
        *err = IoErr() ? IoErr() : ERROR_OBJECT_NOT_FOUND;
    UnLock(l);
    return k;
}

static BOOL samelock(BPTR a, BPTR b)
{
    struct FileLock *la = BADDR(a), *lb = BADDR(b);
    return la->fl_Key == lb->fl_Key && la->fl_Volume == lb->fl_Volume && la->fl_Task == lb->fl_Task;
}

/* is `inner` the drawer `outer` or somewhere below it? (both must exist) */
static BOOL inside(const char *inner, const char *outer)
{
    BPTR lo = Lock((STRPTR)outer, SHARED_LOCK), l = lo ? Lock((STRPTR)inner, SHARED_LOCK) : 0;
    BOOL in = FALSE;
    while (l && !in) {
        BPTR p;
        in = samelock(l, lo);
        p = ParentDir(l);
        UnLock(l);
        l = p;
    }
    if (l)
        UnLock(l);
    if (lo)
        UnLock(lo);
    return in;
}

static void stampof(struct OsStamp *s, const struct DateStamp *d)
{
    s->days = d->ds_Days;
    s->minute = d->ds_Minute;
    s->tick = d->ds_Tick;
}

/* ---- drawers ------------------------------------------------------------------------------ */

/* leftovers of a crashed run in the target drawer dp (SPEC 4.4): a temp file is deleted at once;
 * an old file waits until the walk finds the file it belonged to (a source file with no target) */
static void leftovers(struct Frame *f)
{
    scopy(tmp, dp, PATHMAX);
    path_add(tmp, TMPNAME);
    if (os_exists(tmp)) {
        S->cleaned++;
        if (!O->dry) {
            os_force_delete(tmp);
            f->changed = 1;
        }
        fmt(line, "CLEAN %s%s\n", O->dry ? "(dry) " : "", TMPNAME);
        say(line);
    }
    scopy(old, dp, PATHMAX);
    path_add(old, OLDNAME);
    if (os_exists(old))
        f->oldpending = 1;
}

/* open the source drawer sp for walking, find or make the target drawer dp */
static BOOL open_frame(struct Frame *f, struct Frame *parent)
{
    LONG err = 0;
    int k;

    f->lock = 0;
    f->oldname = OLDNAME;
    f->oldpending = f->changed = 0;
    f->tmissing = parent ? parent->tmissing : 0;
    S->drawers++;
    if (!(f->lock = Lock((STRPTR)sp, SHARED_LOCK)) || !Examine(f->lock, &f->fib) || f->fib.fib_DirEntryType <= 0) {
        err = IoErr() ? IoErr() : ERROR_OBJECT_WRONG_TYPE;
        goto fail;
    }
    f->ddate = f->fib.fib_Date;
    if (!f->tmissing) {
        k = kind(dp, &W->tfib, &err);
        if (k == 1)
            leftovers(f);
        else if (k == 0)
            err = ERROR_OBJECT_WRONG_TYPE;              /* a file where the drawer should be */
        else if (!err) {
            if (O->dry)
                f->tmissing = 1;
            else {
                BPTR l = CreateDir((STRPTR)dp);
                if (l) {
                    UnLock(l);
                    if (parent)
                        parent->changed = 1;
                } else
                    err = IoErr() ? IoErr() : ERROR_DISK_FULL;
            }
        }
    }
    if (!err)
        return TRUE;
fail:
    if (f->lock) {
        UnLock(f->lock);
        f->lock = 0;
    }
    S->drawers--;
    report_error(err, relname());
    return FALSE;
}

/* the drawer is done (done = TRUE) or the run stops (FALSE) */
static void close_frame(struct Frame *f, BOOL done)
{
    sp[f->slen] = 0;
    dp[f->dlen] = 0;
    if (done && !O->dry && !f->tmissing) {
        if (f->oldpending) {                            /* its file never turned up: it is stale */
            inframe(old, f, f->oldname);
            os_force_delete(old);
            f->changed = 1;
            S->cleaned++;
            fmt(line, "CLEAN %s\n", f->oldname);
            say(line);
        }
        if (f->changed)                                 /* the drawer carries the source drawer's date */
            dos_setdate(dp, &f->ddate);
    }
    if (f->lock)
        UnLock(f->lock);
    f->lock = 0;
}

/* ---- files -------------------------------------------------------------------------------- */

/* the pending ~osync.old makes room for a replace: park it under another name */
static void park_old(struct Frame *f)
{
    if (!f->oldpending || f->oldname != (const char *)OLDNAME)
        return;
    inframe(old, f, OLDNAME);
    inframe(bak, f, OLDPARK);
    if (os_exists(bak))
        os_force_delete(bak);
    if (Rename((STRPTR)old, (STRPTR)bak))
        f->oldname = OLDPARK;
    else {
        os_force_delete(old);
        f->oldpending = 0;
    }
}

static void do_copy(struct Frame *f, BOOL replace, const char *rel)
{
    struct FileInfoBlock *fib = &f->fib;
    const char *bakp = 0;
    ULONG n = 0, m;
    LONG err;

    f->changed = 1;
    inframe(tmp, f, TMPNAME);
    err = os_copy_to_temp(sp, tmp, fib, buf, bufsize, &W->tfib, &n);
    if (!err) {
        if (replace) {
            inframe(old, f, OLDNAME);
            park_old(f);
            if (O->backup) {
                if (slen((const char *)fib->fib_FileName) + 4 <= NAMEMAX && slen(dp) + 5 < PATHMAX) {
                    scopy(bak, dp, PATHMAX);
                    scat(bak, ".bak", PATHMAX);
                    bakp = bak;
                } else {
                    S->nobackup++;
                    fmt(line, "NOBACKUP %s (name too long for name.bak)\n", rel);
                    say(line);
                }
            }
            err = os_place_replace(tmp, dp, old, bakp);
        } else
            err = os_place_new(tmp, dp);
    }
    m = os_memlow;
    if (mem0 > m && mem0 - m > S->memdrop)
        S->memdrop = mem0 - m;
    if (err == OS_ABORTED) {
        S->aborted = 1;
        stop = 1;
        fmt(line, "ABORTED %s\n", rel);
        say(line);
    } else if (err == ERROR_OBJECT_NOT_FOUND && slen((const char *)fib->fib_FileName) >= NAMEMAX && !os_exists(sp)) {
        /* the handler cut a longer name to 30 characters: it cannot be opened again */
        S->badnames++;
        fmt(line, "BADNAME %s\n", rel);
        say(line);
    } else if (err)
        report_error(err, rel);
    else {
        S->bytes += n;
        if (replace)
            S->replaced++;
        else
            S->copied++;
        fmt(line, "%s %s\n", replace ? "REPLACE" : "COPY", rel);
        say(line);
    }
}

static void do_file(struct Frame *f)
{
    struct FileInfoBlock *fib = &f->fib, *t = &W->tfib;
    const char *name = (const char *)fib->fib_FileName, *rel;
    struct OsStamp a, b;
    LONG err;
    int tk, act;

    if (!nocase_cmp(name, TMPNAME) || !nocase_cmp(name, OLDNAME) || !nocase_cmp(name, OLDPARK))
        return;                                         /* our own working names are never mirrored */
    S->seen++;
    rel = relname();
    if (slen(name) > NAMEMAX) {
        S->badnames++;
        fmt(line, "BADNAME %s\n", rel);
        say(line);
        return;
    }
    tk = f->tmissing ? -1 : kind(dp, t, &err);
    if (f->tmissing)
        err = 0;
    if (tk < 0 && err) {
        report_error(err, rel);
        return;
    }
    if (tk == 1) {                                      /* a drawer where a file belongs */
        report_error(ERROR_OBJECT_WRONG_TYPE, rel);
        return;
    }
    if (tk < 0 && f->oldpending && !O->dry) {           /* a crash took the final name away: put the old file back */
        inframe(old, f, f->oldname);
        if (Rename((STRPTR)old, (STRPTR)dp)) {
            f->oldpending = 0;
            f->changed = 1;
            S->restored++;
            fmt(line, "RESTORE %s\n", rel);
            say(line);
            tk = kind(dp, t, &err);
            if (tk != 0) {
                report_error(err ? err : ERROR_OBJECT_NOT_FOUND, rel);
                return;
            }
        }
    }
    stampof(&a, &fib->fib_Date);
    b = a;
    if (tk == 0)
        stampof(&b, &t->fib_Date);
    act = os_decide(tk == 0, &a, fib->fib_Size, &b, tk == 0 ? t->fib_Size : 0, O->tolerance);
    switch (act) {
    case DEC_SKIP:
        S->skipped++;
        break;
    case DEC_CONFLICT:
        S->conflicts++;
        fmt(line, "CONFLICT %s (the target is newer)\n", rel);
        say(line);
        break;
    default:
        if (O->dry) {
            if (act == DEC_COPY) {
                S->copied++;
                if (!ends_with_nocase(name, ".bak"))
                    S->dryadds++;                       /* the real run's target will have this file */
            } else
                S->replaced++;
            S->bytes += fib->fib_Size;
            fmt(line, "WOULD %s %s\n", act == DEC_COPY ? "COPY" : "REPLACE", rel);
            say(line);
        } else
            do_copy(f, act == DEC_REPLACE, rel);
    }
}

/* ---- the walk ----------------------------------------------------------------------------- */

static void walk(void)
{
    struct Frame *f, *nf;
    int top = 0;

    f = &W->fr[0];
    f->slen = slen(sp);
    f->dlen = slen(dp);
    if (!open_frame(f, 0))
        return;
    for (;;) {
        f = &W->fr[top];
        if (stop || os_aborted()) {
            int i;
            if (os_aborted() && !stop) {
                S->aborted = 1;
                stop = 1;
                say("ABORTED by CTRL-C\n");
            }
            for (i = top; i >= 0; i--)
                close_frame(&W->fr[i], FALSE);
            return;
        }
        if (!ExNext(f->lock, &f->fib)) {
            LONG e = IoErr();
            if (e != ERROR_NO_MORE_ENTRIES) {
                sp[f->slen] = 0;
                dp[f->dlen] = 0;
                report_error(e, relname());
            }
            close_frame(f, TRUE);
            if (top == 0)
                return;
            top--;
            continue;
        }
        sp[f->slen] = 0;
        dp[f->dlen] = 0;
        if (O->nexcl && excluded((const char *)f->fib.fib_FileName))
            continue;                                   /* EXCLUDE: not seen, not copied (a drawer is not entered) */
        if (!extend(sp, (const char *)f->fib.fib_FileName) || !extend(dp, (const char *)f->fib.fib_FileName)) {
            sp[f->slen] = 0;
            dp[f->dlen] = 0;
            report_error(ERROR_INVALID_COMPONENT_NAME, "(path too long)");
            continue;
        }
        if (f->fib.fib_DirEntryType > 0) {
            if (top + 1 >= OS_MAXDEPTH) {
                report_error(ERROR_TOO_MANY_LEVELS, relname());
                continue;
            }
            nf = &W->fr[top + 1];
            nf->slen = slen(sp);
            nf->dlen = slen(dp);
            if (open_frame(nf, f))
                top++;
        } else
            do_file(f);
    }
}

/* ---- prune (SPEC section 4.6) ------------------------------------------------------------- */

/* The target is walked a second time, after a copy phase without errors. Target entries that are not
 * on the source are the candidates. Pass 1 only counts (files in the target, candidate files and
 * drawers); the brake decides on those numbers; pass 2 removes (or, with DRY, only reports).
 * Removing while a drawer is being listed is not safe on every handler, so a drawer is scanned in
 * phases and scanned again after every removal: phase 0 removes the candidate files, phase 1 the
 * candidate drawers (their contents first), phase 2 only descends into the drawers that stay.
 * Names that are never pruned: our own working names and every file called *.bak (the backups of
 * SPEC 4.5: a drawer that holds one stays too). The frames and the copy buffer's work area are
 * reused; nothing is allocated. */

enum { PM_COUNT, PM_DELETE, PM_LIST };

/* 1 = the target entry (path dp, its twin sp on the source) is not on the source, 0 = it is, -1 = error */
static int absent(const struct Frame *f)
{
    LONG err;
    if (f->orphan)
        return 1;
    if (kind(sp, &W->tfib, &err) >= 0)
        return 0;
    if (err) {
        report_error(err, relname());
        return -1;
    }
    return 1;
}

/* the candidate drawer whose path is in dp is empty now (or only listed): remove it */
static void prune_drawer(struct Frame *f, int mode)
{
    const char *rel = relname();
    if (mode == PM_COUNT)
        S->pdirs++;
    else if (mode == PM_LIST) {
        S->prunedirs++;
        fmt(line, "WOULD PRUNE %s (drawer)\n", rel);
        say(line);
    } else if (DeleteFile((STRPTR)dp)) {
        S->prunedirs++;
        f->rescan = 1;
        fmt(line, "PRUNE %s (drawer)\n", rel);
        say(line);
    } else
        report_error(IoErr() ? IoErr() : ERROR_DIRECTORY_NOT_EMPTY, rel);
}

static void prune_walk(int mode)
{
    struct Frame *f, *nf;
    int top = 0, a, isdir, nor;
    const char *name;
    LONG e;

    scopy(sp, O->src, PATHMAX);
    scopy(dp, O->dst, PATHMAX);
    f = &W->fr[0];
    f->slen = slen(sp);
    f->dlen = slen(dp);
    f->orphan = f->kept = 0;
    f->phase = mode == PM_DELETE ? 0 : 2;
    f->rescan = 1;
    if (!(f->lock = Lock((STRPTR)dp, SHARED_LOCK)))
        return;                                         /* DRY: the target drawer is not there yet */
    for (;;) {
        f = &W->fr[top];
        if (!stop && os_aborted()) {
            S->aborted = 1;
            stop = 1;
            say("ABORTED by CTRL-C\n");
        }
        if (stop) {
            int i;
            for (i = top; i >= 0; i--) {
                UnLock(W->fr[i].lock);
                W->fr[i].lock = 0;
            }
            return;
        }
        if (f->rescan) {
            f->rescan = 0;
            if (!Examine(f->lock, &f->fib)) {
                sp[f->slen] = 0;
                dp[f->dlen] = 0;
                report_error(IoErr() ? IoErr() : ERROR_OBJECT_NOT_FOUND, relname());
                stop = 1;
                continue;
            }
        }
        sp[f->slen] = 0;
        dp[f->dlen] = 0;
        if (!ExNext(f->lock, &f->fib)) {
            e = IoErr();
            if (e != ERROR_NO_MORE_ENTRIES) {
                report_error(e, relname());
                stop = 1;
                continue;
            }
            if (f->phase < 2) {                         /* next phase: the same drawer once more */
                f->phase++;
                f->rescan = 1;
                continue;
            }
            UnLock(f->lock);                            /* the drawer is done */
            f->lock = 0;
            if (top == 0)
                return;
            top--;
            nf = f;
            f = &W->fr[top];
            sp[f->slen] = 0;
            dp[f->dlen] = 0;
            if (nf->orphan) {
                if (nf->kept) {
                    if (f->orphan)
                        f->kept = 1;
                } else if (extend(sp, (const char *)f->fib.fib_FileName) && extend(dp, (const char *)f->fib.fib_FileName)) {
                    prune_drawer(f, mode);
                    sp[f->slen] = 0;
                    dp[f->dlen] = 0;
                }
            }
            continue;
        }
        name = (const char *)f->fib.fib_FileName;
        isdir = f->fib.fib_DirEntryType > 0;
        if (!nocase_cmp(name, TMPNAME) || !nocase_cmp(name, OLDNAME) || !nocase_cmp(name, OLDPARK))
            continue;
        if ((!isdir && ends_with_nocase(name, ".bak")) || (O->nexcl && excluded(name))) {
            if (f->orphan)                              /* backups and excluded names are never pruned */
                f->kept = 1;
            continue;
        }
        if (!extend(sp, name) || !extend(dp, name)) {
            report_error(ERROR_INVALID_COMPONENT_NAME, "(path too long)");
            stop = 1;
            continue;
        }
        if ((a = absent(f)) < 0) {
            stop = 1;
            continue;
        }
        if (!isdir) {
            if (mode == PM_COUNT) {
                S->ptot++;
                if (a)
                    S->pcand++;
            } else if (a && (mode == PM_LIST || f->phase == 0)) {
                const char *rel = relname();
                if (mode == PM_LIST) {
                    S->pruned++;
                    fmt(line, "WOULD PRUNE %s\n", rel);
                    say(line);
                } else if (DeleteFile((STRPTR)dp)) {
                    S->pruned++;
                    f->rescan = 1;
                    fmt(line, "PRUNE %s\n", rel);
                    say(line);
                } else {
                    report_error(IoErr() ? IoErr() : ERROR_DELETE_PROTECTED, rel);
                    if (f->orphan)
                        f->kept = 1;
                }
            }
            continue;
        }
        nor = f->orphan || a;                           /* a drawer: does it go, or only its contents? */
        if (mode == PM_DELETE && (f->phase == 0 || (f->phase == 1) != nor))
            continue;
        if (top + 1 >= OS_MAXDEPTH) {
            report_error(ERROR_TOO_MANY_LEVELS, relname());
            stop = 1;
            continue;
        }
        nf = &W->fr[top + 1];
        nf->slen = slen(sp);
        nf->dlen = slen(dp);
        nf->orphan = nor;
        nf->kept = 0;
        nf->phase = mode == PM_DELETE ? 0 : 2;
        nf->rescan = 1;
        if (!(nf->lock = Lock((STRPTR)dp, SHARED_LOCK))) {
            report_error(IoErr() ? IoErr() : ERROR_OBJECT_NOT_FOUND, relname());
            stop = 1;
            continue;
        }
        top++;
    }
}

static void prune(void)
{
    ULONG total;
    int mode = O->dry ? PM_LIST : PM_DELETE;

    prune_walk(PM_COUNT);
    if (stop)
        return;
    total = S->ptot + S->dryadds;                       /* DRY: the files the copy phase would have added */
    if (!os_prune_allowed(S->pcand, total, O->maxprune)) {
        S->pskipped = 1;
        fmt(line, "Prune candidates %ld of %ld files, limit %ld percent: SKIPPED (over MAXPRUNE, nothing was removed)\n",
            S->pcand, total, O->maxprune);
        say(line);
        return;
    }
    if (S->pcand || S->pdirs)
        prune_walk(mode);
    fmt(line, "Prune candidates %ld of %ld files, limit %ld percent: %s %ld files, %ld drawers\n", S->pcand, total,
        O->maxprune, O->dry ? "would remove" : "removed", S->pruned, S->prunedirs);
    say(line);
}

/* ---- volumes ------------------------------------------------------------------------------ */

/* SPEC 4.7: probe the volume of a path with Lock before the job. A volume that is missing (stick
 * unplugged, no disk in the drive) skips the whole job; pr_WindowPtr is -1 (dos_quiet), so no
 * "please insert" requester can appear and freeze the caller. TRUE = go on. */
static BOOL probe(const char *path, const char *what)
{
    char root[PATHMAX];
    BPTR l;
    LONG err;
    int i;
    const char *nm;

    for (i = 0; path[i] && path[i] != ':'; i++)
        ;
    if (!path[i] || i + 2 > PATHMAX)
        return TRUE;                                    /* no volume part: the current drawer */
    scopy(root, path, i + 2);                           /* "DH0:" */
    if ((l = Lock((STRPTR)root, SHARED_LOCK))) {
        UnLock(l);
        return TRUE;
    }
    err = IoErr();
    if (os_erraction(err) != ES_SKIPJOB)
        return TRUE;                                    /* anything else is found by the walk */
    S->errors++;
    nm = os_errname(err);
    fmt(line, "ERROR %ld %s %s\n", err, nm ? nm : dos_errstr(err), root);
    say(line);
    fmt(line, "SKIPJOB the %s volume is not available, nothing was done (the next wake tries again)\n", what);
    say(line);
    return FALSE;
}

/* ---- one run ------------------------------------------------------------------------------ */

int sync_run(const struct SyncOpts *o, struct SyncStats *st)
{
    struct DateStamp t0, t1;
    struct OsStamp s0, s1;
    UBYTE *z = (UBYTE *)st;
    ULONG sz;
    LONG err;
    int rc = 0, k, i, ran = 0;

    O = o;
    S = st;
    stop = 0;
    for (i = 0; i < (int)sizeof(*st); i++)
        z[i] = 0;
    DateStamp(&t0);
    dos_quiet(TRUE);                                    /* pr_WindowPtr = -1: no requester can freeze us */
    os_abortafter = o->abortafter;
    os_blocks = 0;
    if (!probe(o->src, "source") || !probe(o->dst, "target")) {
        rc = 10;
        goto out;
    }
    mem0 = AvailMem(MEMF_ANY);
    bufsize = o->bufsize ? o->bufsize : OS_BUFDEF;
    if (bufsize < OS_BUFMIN)
        bufsize = OS_BUFMIN;
    if (bufsize > 65536UL)
        bufsize = 65536UL;
    for (;;) {                                          /* one work area: frames, scratch fib, copy buffer */
        sz = sizeof(struct Work) + bufsize;
        W = AllocMem(sz, MEMF_PUBLIC | MEMF_CLEAR);
        if (W || bufsize <= OS_BUFMIN)
            break;
        bufsize >>= 1;
    }
    if (!W) {
        say("OasisSync: not enough memory\n");
        rc = 20;
        goto out;
    }
    buf = (UBYTE *)W + sizeof(struct Work);
    S->bufsize = bufsize;
    S->workarea = sz;

    scopy(sp, o->src, PATHMAX);
    scopy(dp, o->dst, PATHMAX);
    dstroot = slen(dp);
    if (sp[0] && sp[slen(sp) - 1] == '/') {
        say("OasisSync: a drawer name must not end with /\n");
        rc = 20;
        goto out;
    }
    if (dp[0] && dp[dstroot - 1] == '/') {
        say("OasisSync: a drawer name must not end with /\n");
        rc = 20;
        goto out;
    }
    k = kind(sp, &W->tfib, &err);
    if (k != 1) {
        fmt(line, "OasisSync: the source is not a drawer: %s (%s)\n", sp, k < 0 ? dos_errstr(err ? err : ERROR_OBJECT_NOT_FOUND) : "a file");
        say(line);
        rc = 20;
        goto out;
    }
    /* the target must not be the source, inside it, or contain it (the walk would eat its own tail) */
    k = kind(dp, &W->tfib, &err);
    if (k == 1) {
        if (inside(dp, sp) || inside(sp, dp)) {
            say("OasisSync: source and target must be separate drawers\n");
            rc = 20;
            goto out;
        }
    } else if (k == 0) {
        say("OasisSync: the target is a file, not a drawer\n");
        rc = 20;
        goto out;
    } else if (!err) {
        scopy(bak, dp, PATHMAX);
        if (path_parent(bak) && os_exists(bak) && inside(bak, sp)) {
            say("OasisSync: the target would lie inside the source\n");
            rc = 20;
            goto out;
        }
    }
    walk();
    ran = 1;
    if (o->prune) {                                     /* only after a copy phase that finished without error */
        if (S->errors || S->aborted || stop)
            say("PRUNESKIP the copy phase did not finish without error, nothing was pruned\n");
        else
            prune();
    }
    if (S->conflicts || S->badnames || S->pskipped)
        rc = 5;
    if (S->errors || S->aborted)
        rc = 10;
out:
    if (W) {
        FreeMem(W, sz);
        W = 0;
    }
    dos_quiet(FALSE);
    if (o->abortafter)
        SetSignal(0L, SIGBREAKF_CTRL_C);                /* the test's own break must not stop the caller's script */
    DateStamp(&t1);
    stampof(&s0, &t0);
    stampof(&s1, &t1);
    S->ticks = os_stamp_diff(&s1, &s0);
    if (ran) {
        fmt(line, "Seen %ld copied %ld replaced %ld skipped %ld conflicts %ld badnames %ld errors %ld drawers %ld bytes %ld\n",
            S->seen, S->copied, S->replaced, S->skipped, S->conflicts, S->badnames, S->errors, S->drawers, S->bytes);
        say(line);
        fmt(line, "Restored %ld, cleaned %ld, without backup %ld%s\n", S->restored, S->cleaned, S->nobackup,
            o->dry ? " (DRY: nothing was changed)" : "");
        say(line);
        fmt(line, "Elapsed %ld ticks, buffer %ld, work area %ld, memory low-water %ld\n", S->ticks, S->bufsize,
            S->workarea, S->memdrop);
        say(line);
#ifdef OSYNC_COUNT_ALLOC
        fmt(line, "Allocs %ld\n", os_nalloc);
        say(line);
#endif
    }
    fmt(line, "Result %ld\n", rc);
    say(line);
    return rc;
}
