/* OasisSync - the background daemon (SPEC sections 3, 5, 6, 9). Written by Paul Seibert, (c) 2026 Desert
 * Palms Software.
 *
 * A normal Process (started by Run or from Workbench), never an AddTask Task. It sleeps in Wait() on
 * three signals: its public command port "OasisSync.port", the timer.device reply port and CTRL-C.
 * The timer is one UNIT_VBLANK request of 60 s, sent again at every wakeup; the wakeups are counted
 * and `EVERY n` is n wakeups (sched.c). Everything is hand-built for Kickstart 1.3: static ports and
 * request, AllocSignal, AddPort; no CreateMsgPort, CreateIORequest or GetSysTime. The only memory the
 * daemon itself takes is a transient buffer to read the prefs file; a run allocates its own work area
 * (engine) and frees it again, so an idle daemon holds only its program, its BSS and its stack.
 *
 * Commands are answered at once, also while a run is in progress: the engine calls os_pollhook()
 * between files and buffer blocks, which serves the command port (STATUS, NOW queues, PAUSE, ABORT)
 * and returns TRUE for ABORT and STOP, so a STOP in the middle of a copy deletes the temporary file
 * and ends the run cleanly (SPEC 4.9). */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <exec/io.h>
#include <exec/tasks.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#include <proto/exec.h>
#include <proto/dos.h>
#define IconBase OsIconBase                /* not libnix's name: its auto-open would insist on icon.library at start-up */
#include <proto/icon.h>
#include "util.h"
#include "dos13.h"
#include "prefs.h"
#include "sched.h"
#include "engine.h"
#include "copy.h"
#include "log.h"
#include "snap.h"
#include "ipc.h"
#include "version.h"
#include "daemon.h"

#define PREFS_MAX 16384UL
#define WAKE_SECS 60UL                 /* one timer wakeup a minute (SPEC 5) */
#define NPM 8                          /* prefs problems kept for the log */

struct Library *IconBase;

static struct MsgPort cport, tport;    /* the public command port, the timer's reply port */
static struct timerequest treq;
static BYTE csig = -1, tsig = -1;
static BOOL timer_open, timer_busy;

static struct Prefs P, NP;             /* the setup in use, and the one a RELOAD parses before it swaps */
static char prefs_used[PATHMAX];       /* where P came from (RELOAD reads it again) */
static ULONG wake;
static ULONG next[PF_MAXJOBS];
static UBYTE pending[PF_MAXJOBS];
static const char *exptr[PF_MAXEXCL];

static int running, paused, quit, abortreq;
static struct OSyncMsg *stopmsg;       /* the STOP that is answered when everything is released */
static struct SyncStats st;            /* the run in progress (live) or the last one */
static struct { ULONG seen, copied, skipped, conflicts, errors, bytes; } tot;
static UWORD last_result;
static char last_job[PF_NAME];

static char pm[NPM][112];              /* prefs problems, kept until the log is open */
static int npm, pmextra;
static BOOL to_log, log_ready, port_added;
static char dl[PATHMAX + 96];

/* Where a start-up error goes. With a console (CLI start) it is printed. Started from Workbench there is
 * no console (Output() is 0): the line goes to the log file named by the prefs (LOG), or RAM:OasisSync.log
 * when no prefs were read, so a failed icon start leaves a reason to read (the M3 lesson). Once the log is
 * open its callers log themselves. */
static void say(const char *s)
{
    BPTR o = Output();
    if (o)
        Write(o, (APTR)s, slen(s));
    else if (!log_ready && !(P.log[0] && log_once(P.log, s)))
        log_once("RAM:OasisSync.log", s);
}

/* a fatal start-up exit without a console: the prefs problems kept for the log go to the file too */
static void flush_fatal(void)
{
    int i;
    if (Output() || log_ready)
        return;
    for (i = 0; i < npm; i++)
        if (!(P.log[0] && log_once(P.log, pm[i])))
            log_once("RAM:OasisSync.log", pm[i]);
    npm = 0;
}

/* ---- the prefs file ----------------------------------------------------------------------- */

static void prefs_problem(int line, const char *msg, void *ud)
{
    char t[112];
    fmt(t, "PREFS line %ld: %s\n", (LONG)line, msg);
    if (Output())
        say(t);
    if (log_ready)
        log_line(t);
    else if (to_log) {
        if (npm < NPM)
            scopy(pm[npm++], t, sizeof(pm[0]));
        else
            pmextra++;
    }
}

/* read and parse the prefs file into `out`: the number of problems, or -1 when it cannot be read */
static int load_prefs(const char *path, struct Prefs *out)
{
    BPTR f = 0;
    LONG size;
    char *text;
    int n;

    if (path)
        f = Open((STRPTR)path, MODE_OLDFILE);
    else if ((f = Open((STRPTR) "S:OasisSync.prefs", MODE_OLDFILE)))
        path = "S:OasisSync.prefs";
    else if ((f = Open((STRPTR) "OasisSync.prefs", MODE_OLDFILE)))
        path = "OasisSync.prefs";
    if (!f) {
        fmt(dl, "OasisSync: cannot open the prefs file %s\n", path ? path : "S:OasisSync.prefs");
        say(dl);
        return -1;
    }
    Seek(f, 0, OFFSET_END);
    size = Seek(f, 0, OFFSET_BEGINNING);                /* Seek returns the OLD position: the length */
    if (size < 0 || (ULONG)size > PREFS_MAX || !(text = AllocMem((ULONG)size + 1, MEMF_PUBLIC))) {
        Close(f);
        fmt(dl, "OasisSync: the prefs file %s is too big (max %ld bytes) or there is no memory\n", path, (LONG)PREFS_MAX);
        say(dl);
        return -1;
    }
    if (Read(f, text, size) != size) {
        Close(f);
        FreeMem(text, (ULONG)size + 1);
        fmt(dl, "OasisSync: cannot read the prefs file %s\n", path);
        say(dl);
        return -1;
    }
    Close(f);
    prefs_defaults(out);
    n = prefs_parse(text, (ULONG)size, out, prefs_problem, 0);
    FreeMem(text, (ULONG)size + 1);
    scopy(prefs_used, path, PATHMAX);
    return n;
}

/* ---- running one job ---------------------------------------------------------------------- */

static void dlogl(const char *s)
{
    log_line(s);
}

static void sink(const char *line)
{
    log_line(line);
}

static void fill_opts(struct SyncOpts *o, const struct PrefJob *j, int dry)
{
    int k;
    for (k = 0; k < j->nexcl; k++)
        exptr[k] = P.excl[j->excl0 + k];
    o->src = j->src;
    o->dst = j->dst;
    o->dry = dry;
    o->backup = 1;
    o->tolerance = P.tolerance;
    o->bufsize = P.buffer_kb * 1024UL;
    o->prune = j->prune;
    o->maxprune = j->maxprune;
    o->abortafter = 0;
    o->excl = exptr;
    o->nexcl = j->nexcl;
}

static void run_job(int i)
{
    const struct PrefJob *j = &P.job[i];
    struct SyncOpts o;
    struct DateStamp ds;
    char when[24];
    int rc, snaprc;

    fill_opts(&o, j, 0);
    log_trim();
    DateStamp(&ds);
    dos_datestr(when, &ds);
    fmt(dl, "JOB %s %s -> %s (%s)\n", j->name, j->src, j->dst, when);
    dlogl(dl);
    scopy(last_job, j->name, sizeof(last_job));
    abortreq = 0;
    running = 1;
    rc = sync_run(&o, &st);
    snaprc = 0;
    if (rc < 10 && !abortreq && !quit && j->snap[0])   /* SPEC 10: after a successful run, with the user's own LhA */
        snaprc = snap_run(j, P.lha, &st);
    running = 0;
    last_result = (UWORD)(snaprc > rc ? snaprc : rc);
    tot.seen += st.seen;
    tot.copied += st.copied + st.replaced;
    tot.skipped += st.skipped;
    tot.conflicts += st.conflicts;
    tot.errors += st.errors;
    tot.bytes += st.bytes;
    if (abortreq) {                                     /* ABORT: drop what was queued, the schedule goes on */
        int k;
        for (k = 0; k < PF_MAXJOBS; k++)
            pending[k] = 0;
    } else if (rc >= 10 && P.job[i].every)               /* an error or a missing volume: try again at the next wake */
        next[i] = sched_next(wake, 1);
}

/* ---- the command port --------------------------------------------------------------------- */

static void fill_status(struct OSyncStatus *s)
{
    s->state = running ? 2 : paused ? 4 : 0;
    s->protocol = OSYNC_PROTOCOL;
    s->last_result = last_result;
    s->files_seen = tot.seen + (running ? st.seen : 0);
    s->files_copied = tot.copied + (running ? st.copied + st.replaced : 0);
    s->files_skipped = tot.skipped + (running ? st.skipped : 0);
    s->conflicts = tot.conflicts + (running ? st.conflicts : 0);
    s->errors = tot.errors + (running ? st.errors : 0);
    s->bytes_copied = tot.bytes + (running ? st.bytes : 0);
    s->wakeups = wake;
    scopy(s->job, last_job, sizeof(s->job));
}

static void note_start(void);

static int reload(void)
{
    int n = load_prefs(prefs_used, &NP);
    if (n < 0 || NP.njobs == 0) {
        dlogl("RELOAD refused: the prefs file cannot be read or has no valid job, the old setup stays\n");
        return OSR_BADPREFS;
    }
    P = NP;                                             /* a struct copy: the compiler calls memcpy */
    note_start();
    return OSR_OK;
}

static void handle(struct OSyncMsg *m)
{
    int res = proto_check(m->protocol, m->opcode), i;

    m->job[sizeof(m->job) - 1] = 0;
    if (res == OSR_OK) {
        if (m->opcode != OSYNC_STATUS) {                /* a status poll is not worth a log line */
            fmt(dl, "COMMAND %s%s%s\n", proto_opname(m->opcode), m->job[0] ? " " : "", m->job);
            dlogl(dl);
        }
        switch (m->opcode) {
        case OSYNC_NOW:
            if (paused) {
                res = OSR_BUSY;
                break;
            }
            res = m->job[0] ? OSR_NOJOB : OSR_OK;
            for (i = 0; i < P.njobs; i++)
                if (!m->job[0] || !nocase_cmp(m->job, P.job[i].name)) {
                    pending[i] = 1;
                    res = OSR_OK;
                }
            break;
        case OSYNC_ABORT:
            abortreq = running;
            if (!running)
                for (i = 0; i < PF_MAXJOBS; i++)
                    pending[i] = 0;
            break;
        case OSYNC_STATUS:
            if (m->status)
                fill_status(m->status);
            break;
        case OSYNC_STOP:
            quit = 1;
            if (!stopmsg) {
                stopmsg = m;                            /* answered last, when everything is released */
                return;
            }
            break;
        case OSYNC_PAUSE:
            paused = 1;
            break;
        case OSYNC_RESUME:
            paused = 0;
            break;
        case OSYNC_RELOAD:
            res = running ? OSR_BUSY : reload();
            break;
        }
    }
    m->result = (UWORD)res;
    ReplyMsg(&m->msg);
}

static void serve(void)
{
    struct OSyncMsg *m;
    while ((m = (struct OSyncMsg *)GetMsg(&cport)))
        handle(m);
}

/* called by the engine between files and buffer blocks */
static BOOL poll(void)
{
    serve();
    return (BOOL)(abortreq || quit);
}

/* ---- set-up and shut-down ----------------------------------------------------------------- */

static void newlist(struct List *l)
{
    l->lh_Head = (struct Node *)&l->lh_Tail;
    l->lh_Tail = NULL;
    l->lh_TailPred = (struct Node *)&l->lh_Head;
}

static BYTE initport(struct MsgPort *p, const char *name)
{
    BYTE sb = AllocSignal(-1);
    if (sb < 0)
        return sb;
    p->mp_Node.ln_Type = NT_MSGPORT;
    p->mp_Node.ln_Name = (char *)name;
    p->mp_Node.ln_Pri = 0;
    p->mp_Flags = PA_SIGNAL;
    p->mp_SigBit = (UBYTE)sb;
    p->mp_SigTask = FindTask(NULL);
    newlist(&p->mp_MsgList);
    return sb;
}

static void arm_timer(void)
{
    treq.tr_node.io_Command = TR_ADDREQUEST;
    treq.tr_time.tv_secs = WAKE_SECS;
    treq.tr_time.tv_micro = 0;
    SendIO((struct IORequest *)&treq);
    timer_busy = TRUE;
}

static void note_start(void)
{
    int i;
    for (i = 0; i < PF_MAXJOBS; i++) {
        pending[i] = 0;
        next[i] = i < P.njobs ? sched_next(wake, P.job[i].every) : 0;
    }
    fmt(dl, "SETUP %ld job(s) from %s, buffer %ld KB, tolerance %ld s\n", (LONG)P.njobs, prefs_used, (LONG)P.buffer_kb,
        (LONG)P.tolerance);
    dlogl(dl);
    for (i = 0; i < P.njobs; i++) {
        fmt(dl, "SETUP job %s: %s -> %s every %ld min%s\n", P.job[i].name, P.job[i].src, P.job[i].dst, (LONG)P.job[i].every,
            P.job[i].prune ? " PRUNE" : "");
        dlogl(dl);
    }
}

static void daemon_end(void)
{
    struct OSyncMsg *m;

    if (timer_busy) {
        AbortIO((struct IORequest *)&treq);
        WaitIO((struct IORequest *)&treq);
        timer_busy = FALSE;
    }
    if (timer_open) {
        CloseDevice((struct IORequest *)&treq);
        timer_open = FALSE;
    }
    if (port_added) {
        Forbid();
        RemPort(&cport);                                /* no client finds the port from here on */
        while ((m = (struct OSyncMsg *)GetMsg(&cport))) { /* a message that came in just before: answered, not ignored */
            m->result = OSR_BUSY;
            ReplyMsg(&m->msg);
        }
        Permit();
        port_added = FALSE;
        dlogl("STOP the daemon ends\n");
    }
#ifdef OSYNC_LEAK_TEST
    /* test builds only (OSYNC_CFLAGS=-DOSYNC_LEAK_TEST=32 ./build.sh): a deliberate leak of that many bytes per STOP, so the
       leak rule of tools/checkdaemon.py can be seen going red. Never part of a release build. */
    AllocMem(OSYNC_LEAK_TEST, MEMF_PUBLIC);
#endif
    sync_sink = 0;
    os_pollhook = 0;
    log_ready = FALSE;
    log_close();
    if (csig >= 0)
        FreeSignal(csig);
    if (tsig >= 0)
        FreeSignal(tsig);
    csig = tsig = -1;
    dos_quiet(FALSE);
    if (stopmsg) {                                      /* the very last thing: after this nothing of ours is held */
        stopmsg->result = OSR_OK;
        ReplyMsg(&stopmsg->msg);
        stopmsg = 0;
    }
}

int daemon_start(const char *prefs, int prio)
{
    struct Task *me = FindTask(NULL);
    ULONG sigs, cmask, tmask;
    int i, n;

    if (FindPort((STRPTR)OSYNC_PORT)) {
        say("OasisSync is already running.\n");
        return 0;
    }
    dos_quiet(TRUE);                                    /* pr_WindowPtr = -1 for the daemon's whole life */
    to_log = TRUE;
    n = load_prefs(prefs, &P);
    if (n < 0) {
        flush_fatal();
        dos_quiet(FALSE);
        return 20;
    }
    if (P.njobs == 0) {
        say("OasisSync: the prefs file has no valid JOB line, nothing to do\n");
        flush_fatal();
        dos_quiet(FALSE);
        return 20;
    }
    if ((csig = initport(&cport, OSYNC_PORT)) < 0 || (tsig = initport(&tport, 0)) < 0) {
        say("OasisSync: no free signal bits\n");
        flush_fatal();
        daemon_end();
        return 20;
    }
    treq.tr_node.io_Message.mn_ReplyPort = &tport;
    treq.tr_node.io_Message.mn_Length = sizeof(treq);
    if (OpenDevice((STRPTR)TIMERNAME, UNIT_VBLANK, (struct IORequest *)&treq, 0)) {
        say("OasisSync: cannot open timer.device\n");
        flush_fatal();
        daemon_end();
        return 20;
    }
    timer_open = TRUE;
    Forbid();                                           /* the check and the AddPort are one step */
    if (FindPort((STRPTR)OSYNC_PORT)) {
        Permit();
        say("OasisSync is already running.\n");
        daemon_end();
        return 0;
    }
    AddPort(&cport);
    port_added = TRUE;
    Permit();
    prio = prio != DM_NOPRIO ? prio : P.priority;
    SetTaskPri(me, prio);
    if (!log_open(P.log)) {
        fmt(dl, "OasisSync: cannot open the log file %s (no log)\n", P.log);
        say(dl);
    }
    sync_sink = sink;
    os_pollhook = poll;
    log_ready = TRUE;
    fmt(dl, "START OasisSync " OSYNC_VER " priority %ld\n", (LONG)prio);
    dlogl(dl);
    for (i = 0; i < npm; i++)
        dlogl(pm[i]);
    if (pmextra) {
        fmt(dl, "PREFS %ld more problems not listed\n", (LONG)pmextra);
        dlogl(dl);
    }
    to_log = FALSE;
    note_start();
    arm_timer();
    cmask = 1UL << csig;
    tmask = 1UL << tsig;
    while (!quit) {
        sigs = Wait(cmask | tmask | SIGBREAKF_CTRL_C);
        if (sigs & SIGBREAKF_CTRL_C) {
            dlogl("BREAK CTRL-C\n");
            quit = 1;
            break;
        }
        if (sigs & tmask) {
            while (GetMsg(&tport))
                timer_busy = FALSE;
            if (!timer_busy) {
                wake++;
                arm_timer();
                if (!paused)
                    for (i = 0; i < P.njobs; i++)
                        if (sched_due(wake, next[i], P.job[i].every)) {
                            pending[i] = 1;
                            next[i] = sched_next(wake, P.job[i].every);
                        }
            }
        }
        if (sigs & cmask)
            serve();
        for (i = 0; i < P.njobs && !quit; i++)
            if (pending[i]) {
                pending[i] = 0;
                run_job(i);
            }
    }
    daemon_end();
    return 0;
}

/* ---- the foreground ----------------------------------------------------------------------- */

int daemon_foreground(const char *prefs, const char *job, int dry)
{
    int i, rc = 0, ran = 0, r;
    struct SyncOpts o;
    static struct SyncStats fst;

    if (load_prefs(prefs, &P) < 0)
        return 20;
    for (i = 0; i < P.njobs; i++) {
        const struct PrefJob *j = &P.job[i];
        if (job && nocase_cmp(job, j->name))
            continue;
        ran++;
        fmt(dl, "JOB %s %s -> %s\n", j->name, j->src, j->dst);
        say(dl);
        fill_opts(&o, j, dry);
        r = sync_run(&o, &fst);
        if (!dry && r < 10 && j->snap[0]) {
            int sr = snap_run(j, P.lha, &fst);
            if (sr > r)
                r = sr;
        }
        if (r > rc)
            rc = r;
    }
    if (!ran) {
        if (job) {
            fmt(dl, "OasisSync: no job called %s\n", job);
            say(dl);
        } else
            say("OasisSync: no job in the prefs file\n");
        return 20;
    }
    return rc;
}

/* ---- control commands --------------------------------------------------------------------- */

int daemon_command(int opcode, const char *job)
{
    struct OSyncStatus s;
    int r = ipc_send(opcode, job, &s);

    if (r < 0) {
        say("OasisSync is not running (there is no OasisSync.port).\n");
        return 5;
    }
    if (r == OSR_BADMSG)
        say("OasisSync: the daemon did not understand the message (different version?)\n");
    else if (r == OSR_BUSY)
        say("OasisSync: refused, the daemon is paused or busy with a run\n");
    else if (r == OSR_NOJOB) {
        fmt(dl, "OasisSync: the daemon has no job called %s\n", job ? job : "");
        say(dl);
    } else if (r == OSR_BADPREFS)
        say("OasisSync: the prefs file cannot be read or has no valid job, the old setup stays\n");
    else if (opcode == OSYNC_STATUS) {
        static const char *const state[] = { "idle", "scanning", "copying", "pruning", "paused" };
        fmt(dl, "OasisSync %s: %s (protocol %ld, job %s)\n", OSYNC_VER, state[s.state > 4 ? 0 : s.state], (LONG)s.protocol,
            s.job[0] ? s.job : "none yet");
        say(dl);
        fmt(dl, "Last run result %ld, wakeups %ld\n", (LONG)s.last_result, (LONG)s.wakeups);
        say(dl);
        fmt(dl, "Files seen %ld copied %ld skipped %ld conflicts %ld errors %ld, bytes %ld\n", (LONG)s.files_seen,
            (LONG)s.files_copied, (LONG)s.files_skipped, (LONG)s.conflicts, (LONG)s.errors, (LONG)s.bytes_copied);
        say(dl);
    } else {
        fmt(dl, "OasisSync: %s done\n", proto_opname(opcode));
        say(dl);
    }
    return r == OSR_OK ? 0 : 10;
}

/* ---- Workbench ---------------------------------------------------------------------------- */

/* The icon starts the daemon. The start-up message on pr_MsgPort is received and replied to by the
 * program's start-up code (libnix); here only the icon's tool types PREFS= and PRIORITY= are read. */
int daemon_wb(void *wbstartup)
{
    struct WBStartup *wbs = wbstartup;
    char prefs[PATHMAX];
    int prio = DM_NOPRIO;
    struct DiskObject *dobj;
    char *v;

    prefs[0] = 0;
    if (wbs && wbs->sm_NumArgs >= 1 && (IconBase = OpenLibrary((STRPTR) "icon.library", 33))) {
        BPTR old = CurrentDir(wbs->sm_ArgList[0].wa_Lock);
        dobj = GetDiskObject((STRPTR)wbs->sm_ArgList[0].wa_Name);
        CurrentDir(old);
        if (dobj) {
            if (dobj->do_ToolTypes) {
                if ((v = (char *)FindToolType(dobj->do_ToolTypes, (STRPTR) "PREFS")))
                    scopy(prefs, v, sizeof(prefs));
                if ((v = (char *)FindToolType(dobj->do_ToolTypes, (STRPTR) "PRIORITY"))) {
                    LONG n = 0;
                    int neg = *v == '-';
                    if (*v == '-' || *v == '+')
                        v++;
                    for (; *v >= '0' && *v <= '9'; v++)
                        n = n * 10 + (*v - '0');
                    n = neg ? -n : n;
                    if (n >= -10 && n <= 0)
                        prio = (int)n;
                }
            }
            FreeDiskObject(dobj);
        }
        CloseLibrary(IconBase);
        IconBase = 0;
    }
    return daemon_start(prefs[0] ? prefs : 0, prio);
}
