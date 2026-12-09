/* OasisSync - the optional LhA snapshot (SPEC section 10). Written by Paul Seibert, (c) 2026 Desert Palms
 * Software.
 *
 * The user's own LhA does the packing, started with Execute() from inside the target drawer, exactly as
 * Oasis's LHAPACK does (1.3 needs C:Run for it; lines are limited to 255 characters). The archive is built
 * under a temporary name beside its final place and only renamed into place when LhA produced a file and
 * no STOP or ABORT arrived meanwhile, so an old archive is never damaged and no half archive stays.
 * While LhA runs this process is inside Execute(): commands to the daemon wait for it (SPEC 10). The
 * source is not touched: only the TARGET is read, by LhA. Kickstart 1.3 (V33) calls only. */
#include <exec/types.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "util.h"
#include "dos13.h"
#include "copy.h"
#include "snapname.h"
#include "snap.h"

static char arch[PATHMAX], tmpn[PATHMAX], oldn[PATHMAX], drawer[PATHMAX], cmd[SNAP_CMDMAX + 2], msg[PATHMAX + 120];
static char scrn[PATHMAX], okn[PATHMAX], runcmd[PATHMAX + 24], okline[PATHMAX + 24];

/* name a helper file next to the temporary archive: "DH0:Backups/" + leaf */
static void beside_tmp(char *out, const char *leaf)
{
    scopy(out, tmpn, PATHMAX);
    scopy(out + (snap_leaf(tmpn) - tmpn), leaf, 16);
}

static void say(const char *s)
{
    if (sync_sink)
        sync_sink(s);
    else {
        BPTR o = Output();
        if (o)
            Write(o, (APTR)s, slen(s));
    }
}

static BOOL same_lock(BPTR a, BPTR b)
{
    struct FileLock *x = BADDR(a), *y = BADDR(b);
    return x->fl_Key == y->fl_Key && x->fl_Volume == y->fl_Volume && x->fl_Task == y->fl_Task;
}

/* is the drawer `d` (a lock, consumed) the target drawer `t` or below it? */
static BOOL below(BPTR d, BPTR t)
{
    BPTR up;
    while (d) {
        if (same_lock(d, t)) {
            UnLock(d);
            return TRUE;
        }
        up = ParentDir(d);
        UnLock(d);
        d = up;
    }
    return FALSE;
}

/* size of a file, -1 when it is not there */
static LONG file_size(const char *path)
{
    BPTR f = Open((STRPTR)path, MODE_OLDFILE);
    LONG n;
    if (!f)
        return -1;
    Seek(f, 0, OFFSET_END);
    n = Seek(f, 0, OFFSET_BEGINNING);                   /* Seek returns the OLD position: the length */
    Close(f);
    return n;
}

static int fail(const char *what, const char *detail)
{
    fmt(msg, "SNAPSHOT FAILED: %s%s\n", what, detail);
    say(msg);
    return SNAP_FAILED;
}

int snap_run(const struct PrefJob *j, const char *lhaname, const struct SyncStats *st)
{
    const char *lha = lhaname && lhaname[0] ? lhaname : "C:LhA";
    struct DateStamp ds;
    BOOL changed = st->copied + st->replaced + st->pruned + st->prunedirs > 0, exists, ok;
    BPTR tl, dl, out, old;
    LONG size;
    int rc;

    if (!j->snap[0])
        return SNAP_OK;
    DateStamp(&ds);
    if (snap_name(arch, sizeof(arch), j->snap, j->snap_dated, (unsigned long)ds.ds_Days, (int)ds.ds_Minute) < 0 ||
        snap_tmpname(tmpn, sizeof(tmpn), j->snap) < 0 || snap_oldname(oldn, sizeof(oldn), j->snap) < 0)
        return fail("the archive name is not usable: ", j->snap);
    dos_quiet(TRUE);                                    /* no "insert volume" requester for any of the probes below */
    exists = os_exists(arch);
    if (!changed && (j->snap_dated || exists)) {        /* nothing new to keep */
        dos_quiet(FALSE);
        say("SNAPSHOT skipped: the run changed nothing, the last archive stands\n");
        return SNAP_OK;
    }
    if (j->snap_dated && exists) {
        dos_quiet(FALSE);
        fmt(msg, "SNAPSHOT skipped: %s exists already (one archive a minute)\n", arch);
        say(msg);
        return SNAP_OK;
    }
    if (!os_exists(lha)) {
        dos_quiet(FALSE);
        fmt(msg, "SNAPSHOT SKIPPED: LhA not found (%s); install it or name it with LHA in the prefs; the mirror itself is done\n", lha);
        say(msg);
        return SNAP_NOLHA;
    }
    if (snap_cmd(cmd, sizeof(cmd), lha, tmpn) < 0) {
        dos_quiet(FALSE);
        return fail("the command line is longer than 255 characters or holds a quote: ", tmpn);
    }
    scopy(drawer, arch, sizeof(drawer));
    drawer[snap_leaf(arch) - arch] = 0;                 /* the archive's drawer, with its trailing / or : */
    tl = Lock((STRPTR)j->dst, SHARED_LOCK);
    dl = Lock((STRPTR)drawer, SHARED_LOCK);
    if (!tl || !dl) {
        if (tl)
            UnLock(tl);
        if (dl)
            UnLock(dl);
        dos_quiet(FALSE);
        return fail(tl ? "the archive drawer does not exist: " : "the target drawer cannot be locked: ", tl ? drawer : j->dst);
    }
    if (below(dl, tl)) {                                /* the archive would be packed into itself */
        UnLock(tl);
        dos_quiet(FALSE);
        return fail("the archive drawer is inside the target: ", drawer);
    }
    os_force_delete(tmpn);                              /* a leftover from a crash */
    os_force_delete(oldn);
    out = Open((STRPTR) "NIL:", MODE_NEWFILE);
    old = CurrentDir(tl);
    /* Execute() only says whether the command could be started, never LhA's return code. So LhA runs from a two-line
     * script: the second line, which writes the marker file, is reached only when LhA ended below the script's
     * FAILAT level (10); a failed LhA aborts the script and leaves no marker (a half archive is then thrown away). */
    beside_tmp(scrn, "~osyncsn.run");
    beside_tmp(okn, "~osyncsn.ok");
    os_force_delete(scrn);
    os_force_delete(okn);
    ok = FALSE;
    if (out) {
        BPTR sf = Open((STRPTR)scrn, MODE_NEWFILE);
        if (sf) {
            fmt(okline, "Echo >\"%s\" ok\n", okn);
            Write(sf, cmd, (LONG)slen(cmd));
            Write(sf, okline, (LONG)slen(okline));
            Close(sf);
            fmt(runcmd, "Execute \"%s\"", scrn);
            Execute((STRPTR)runcmd, 0, out);
            ok = os_exists(okn);
        }
    }
    os_force_delete(scrn);
    os_force_delete(okn);
    CurrentDir(old);
    UnLock(tl);
    if (out)
        Close(out);
    if (os_aborted()) {                                 /* a STOP or ABORT came in while LhA ran (it is queued until now) */
        os_force_delete(tmpn);
        dos_quiet(FALSE);
        say("SNAPSHOT ABANDONED: STOP or ABORT arrived while LhA ran, the new archive was thrown away\n");
        return SNAP_ABANDON;
    }
    size = file_size(tmpn);
    if (!ok || size <= 0) {
        os_force_delete(tmpn);
        dos_quiet(FALSE);
        return fail(ok ? "LhA made no archive" : "LhA reported an error or could not be started", "; the old archive is untouched");
    }
    rc = SNAP_OK;
    if (exists) {                                       /* replace: old out of the way, new in, old deleted (SPEC 4.4) */
        if (!Rename((STRPTR)arch, (STRPTR)oldn)) {
            os_force_delete(tmpn);
            rc = fail("the old archive could not be moved aside: ", arch);
        } else if (!Rename((STRPTR)tmpn, (STRPTR)arch)) {
            Rename((STRPTR)oldn, (STRPTR)arch);
            os_force_delete(tmpn);
            rc = fail("the new archive could not be put in place: ", arch);
        } else
            os_force_delete(oldn);
    } else if (!Rename((STRPTR)tmpn, (STRPTR)arch)) {
        os_force_delete(tmpn);
        rc = fail("the new archive could not be put in place: ", arch);
    }
    dos_quiet(FALSE);
    if (rc == SNAP_OK) {
        fmt(msg, "SNAPSHOT %s (%ld bytes)\n", arch, size);
        say(msg);
    }
    return rc;
}
