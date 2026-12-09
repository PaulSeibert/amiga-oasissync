/* OasisSync: a quiet one-way folder mirror for AmigaOS 1.3 (V33) and later.
 * Written by Paul Seibert, (c) 2026 Desert Palms Software. Freeware.
 *
 * Roles (SPEC section 3): START = the background daemon (also from the Workbench icon); NOW, DRY, STATUS,
 * PAUSE, RESUME, ABORT, RELOAD, STOP = control it; RUN = one ad-hoc mirror without prefs or daemon;
 * ABOUT and the hidden PALMS. */
#include <exec/types.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "util.h"
#include "engine.h"
#include "proto.h"
#include "version.h"
#include "about.h"
#include "daemon.h"

/* the AmigaOS version string (C:Version, Oasis). It must be referenced from code: --gc-sections drops an unused data
 * section even with __attribute__((used)), and M3 shipped without it (found by tests/check-release.sh). */
static const char version[] __attribute__((used)) =
    "$VER: OasisSync " OSYNC_VER " (" OSYNC_DATE ") " OSYNC_COPY;
static char first_version_char(void)
{
    const volatile char *p = version;               /* volatile: the compiler may not fold the test away */
    return p[0];
}

static void say(const char *s)
{
    BPTR o = Output();
    if (o)
        Write(o, (APTR)s, slen(s));
}

static const char usage[] =
    "OasisSync " OSYNC_VER " - " OSYNC_COPY "\n"
    "Usage: OasisSync START [PREFS <file>] [PRIORITY <n>]   the background daemon (Run >NIL: ...)\n"
    "       OasisSync NOW [<job>]     mirror now (every job, or one); works without the daemon too\n"
    "       OasisSync DRY [<job>]     report what a run would do, change nothing\n"
    "       OasisSync STATUS | PAUSE | RESUME | ABORT | RELOAD | STOP    control the daemon\n"
    "       OasisSync RUN <source> <target> [DRY] [PRUNE [MAXPRUNE <percent>]]\n"
    "       OasisSync ABOUT\n"
    "Jobs and options are read from S:OasisSync.prefs (see the readme).\n"
    "A mirror copies what is missing or newer, never overwrites a newer target file (CONFLICT),\n"
    "never writes to the source. PRUNE removes target files that are not on the source, only\n"
    "after a copy phase without errors and only if that is at most MAXPRUNE percent (default 10).\n";

/* a decimal number, at most `max`; no sign, no spaces */
static BOOL number(const char *s, ULONG max, ULONG *v)
{
    ULONG n = 0;
    if (!*s)
        return FALSE;
    for (; *s; s++) {
        if (*s < '0' || *s > '9')
            return FALSE;
        n = n * 10 + (ULONG)(*s - '0');
        if (n > max)
            return FALSE;
    }
    *v = n;
    return TRUE;
}

/* a priority -10..0 */
static BOOL priority(const char *s, int *v)
{
    ULONG n;
    BOOL neg = *s == '-';
    if (neg)
        s++;
    if (!number(s, 10, &n) || (!neg && n))
        return FALSE;
    *v = neg ? -(int)n : 0;
    return TRUE;
}

static int run_cmd(int argc, char **argv)
{
    static struct SyncStats st;
    struct SyncOpts o;
    int i;

    o.src = argv[2];
    o.dst = argv[3];
    o.dry = 0;
    o.backup = 1;
    o.tolerance = 2;
    o.bufsize = 0;
    o.prune = 0;
    o.maxprune = 10;
    o.abortafter = 0;
    o.excl = 0;
    o.nexcl = 0;
    for (i = 4; i < argc; i++) {
        if (!nocase_cmp(argv[i], "DRY"))
            o.dry = 1;
        else if (!nocase_cmp(argv[i], "PRUNE"))
            o.prune = 1;
        else if (!nocase_cmp(argv[i], "MAXPRUNE") && i + 1 < argc && number(argv[i + 1], 100, &o.maxprune))
            i++;
        else if (!nocase_cmp(argv[i], "ABORTAFTER") && i + 1 < argc && number(argv[i + 1], 1000000UL, &o.abortafter))
            i++;                                        /* test only: raise CTRL-C after n buffer blocks */
        else {
            say(usage);
            return 20;
        }
    }
    return sync_run(&o, &st);
}

int main(int argc, char **argv)
{
    const char *cmd, *prefs = 0, *job = 0;
    int i, op, prio = DM_NOPRIO;

    if (!first_version_char())
        return 20;
    if (argc == 0)                                      /* started from Workbench: argv is the WBStartup message */
        return daemon_wb(argv);
    if (argc < 2 || argv[1][0] == '?') {
        say(usage);
        return 0;
    }
    cmd = argv[1];
    if (!nocase_cmp(cmd, "ABOUT")) {
        about_show();
        return 0;
    }
    if (!nocase_cmp(cmd, "PALMS")) {
        palms_show();
        return 0;
    }
    if (argc >= 4 && !nocase_cmp(cmd, "RUN"))
        return run_cmd(argc, argv);
    op = proto_opcode(cmd);
    if (!op && nocase_cmp(cmd, "START") && nocase_cmp(cmd, "DRY")) {
        say(usage);
        return 20;
    }
    for (i = 2; i < argc; i++) {                        /* [PREFS file] [PRIORITY n] [job] */
        if (!nocase_cmp(argv[i], "PREFS") && i + 1 < argc)
            prefs = argv[++i];
        else if (!nocase_cmp(argv[i], "PRIORITY") && i + 1 < argc && priority(argv[i + 1], &prio))
            i++;
        else if (!job && argv[i][0])
            job = argv[i];
        else {
            say(usage);
            return 20;
        }
    }
    if (!nocase_cmp(cmd, "START"))
        return daemon_start(prefs, prio);
    if (!nocase_cmp(cmd, "DRY"))
        return daemon_foreground(prefs, job, 1);
    if (op == OSYNC_NOW && !FindPort((STRPTR)OSYNC_PORT))
        return daemon_foreground(prefs, job, 0);        /* no daemon: run it here, once (SPEC 3) */
    return daemon_command(op, job);
}
