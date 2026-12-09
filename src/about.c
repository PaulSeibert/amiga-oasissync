/* OasisSync - ABOUT and the hidden PALMS (SPEC section 3). Written by Paul Seibert, (c) 2026 Desert
 * Palms Software. Text and code together are meant to stay near 1 KB; neither touches the sync engine.
 * Every line is at most 78 columns. */
#include <exec/types.h>
#include <dos/dos.h>
#include <proto/dos.h>
#include "version.h"
#include "about.h"

static void put(const char *s)
{
    BPTR o = Output();
    LONG n = 0;
    while (s[n])
        n++;
    if (o)
        Write(o, (APTR)s, n);
}

void about_show(void)
{
    put("OasisSync " OSYNC_VER " (" OSYNC_DATE ") - a quiet one-way folder mirror.\n" OSYNC_COPY "\n\n"
        "More from Desert Palms Software (Aminet paths):\n"
        "  Oasis       util/dir/oasisfm       file manager\n"
        "  SysMon      util/moni/sysmon-dps   system monitor\n"
        "  Dowser      disk/salv/dowser       disk salvage\n"
        "  Rubiksaver  util/blank/rubiksaver  screen blanker\n"
        "  Saddle      demo/misc/saddle       wireframe demo\n");
}

void palms_show(void)
{
    put("      \\|/               \\|/\n"
        "     --\\|/--           --\\|/--\n"
        "        |      .-~~~-.     |\n"
        "        |    .'  ~ ~  '.   |\n"
        "   _____|___/  ~  ~  ~   \\__|_____\n"
        "  ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~\n"
        "   Thank you for using OasisSync!\n");
}
