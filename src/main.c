/* OasisSync: a quiet one-way folder mirror for AmigaOS 1.3 (V33) and later.
 * Written by Paul Seibert, (c) 2026 Desert Palms Software. Freeware.
 *
 * M0: prints its version so the boot disk has something to run. */
#include <exec/types.h>
#include <dos/dos.h>
#include <proto/dos.h>

static const char version[] __attribute__((used)) =
    "$VER: OasisSync 0.1 (8.12.2026) (c) 2026 Desert Palms Software, by Paul Seibert. Freeware.";

int main(int argc, char **argv)
{
    static const char msg[] = "OasisSync 0.1 - nothing is copied yet\n";
    Write(Output(), (APTR)msg, sizeof(msg) - 1);
    return 0;
}
