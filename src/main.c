/* OasisSync: a quiet one-way folder mirror for AmigaOS 1.3 (V33) and later.
 * Written by Paul Seibert, (c) 2026 Desert Palms Software. Freeware.
 *
 * M1: "OasisSync RUN source target [DRY] [PRUNE]" runs one mirror without prefs or daemon (the
 * test and ad-hoc command, SPEC section 3). The daemon commands come with M3. */
#include <exec/types.h>
#include <dos/dos.h>
#include <proto/dos.h>
#include "util.h"
#include "engine.h"

static const char version[] __attribute__((used)) =
    "$VER: OasisSync 0.2 (8.12.2026) (c) 2026 Desert Palms Software, by Paul Seibert. Freeware.";

static void say(const char *s)
{
    BPTR o = Output();
    if (o)
        Write(o, (APTR)s, slen(s));
}

static const char usage[] =
    "OasisSync 0.2 - (c) 2026 Desert Palms Software, by Paul Seibert. Freeware.\n"
    "Usage: OasisSync RUN <source> <target> [DRY]\n"
    "  mirrors the source drawer into the target drawer once: copies what is missing or newer,\n"
    "  never overwrites a newer target file (CONFLICT), never writes to the source.\n"
    "  DRY reports what would happen and changes nothing. (PRUNE comes with a later version.)\n";

int main(int argc, char **argv)
{
    static struct SyncStats st;
    struct SyncOpts o;
    int i;

    if (argc >= 4 && !nocase_cmp(argv[1], "RUN")) {
        o.src = argv[2];
        o.dst = argv[3];
        o.dry = 0;
        o.backup = 1;
        o.tolerance = 2;
        o.bufsize = 0;
        for (i = 4; i < argc; i++) {
            if (!nocase_cmp(argv[i], "DRY"))
                o.dry = 1;
            else if (!nocase_cmp(argv[i], "PRUNE")) {
                say("OasisSync: PRUNE is not available in this version (nothing was run)\n");
                return 20;
            } else {
                say(usage);
                return 20;
            }
        }
        return sync_run(&o, &st);
    }
    say(usage);
    return argc > 1 && argv[1][0] != '?' ? 20 : 0;
}
