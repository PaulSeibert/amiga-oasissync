/* OasisSync - protocol checks (SPEC section 6). Plain C, no OS calls. Written by Paul Seibert,
 * (c) 2026 Desert Palms Software. */
#include "proto.h"

static const char *const names[] = { "NOW", "ABORT", "STATUS", "STOP", "PAUSE", "RESUME", "RELOAD" };

int proto_check(int protocol, int opcode)
{
    return protocol == OSYNC_PROTOCOL && opcode >= OSYNC_NOW && opcode <= OSYNC_RELOAD ? OSR_OK : OSR_BADMSG;
}

int proto_opcode(const char *word)
{
    int i;
    for (i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++) {
        const char *a = word, *b = names[i];
        while (*a && *b && (*a == *b || *a == *b + 32))     /* the names are upper case */
            a++, b++;
        if (!*a && !*b)
            return i + 1;
    }
    return 0;
}

const char *proto_opname(int opcode)
{
    return opcode >= OSYNC_NOW && opcode <= OSYNC_RELOAD ? names[opcode - 1] : 0;
}
