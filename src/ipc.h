/* OasisSync - the message structures of the command port (SPEC section 6) and the client call.
 * The numbers and the pure checks are in proto.h. */
#ifndef IPC_H
#define IPC_H
#include <exec/types.h>
#include <exec/ports.h>
#include "proto.h"

struct OSyncStatus {
    UBYTE  state;         /* 0 idle, 1 scanning, 2 copying, 3 pruning, 4 paused (the engine reports 2 for a whole run) */
    UBYTE  protocol;      /* OSYNC_PROTOCOL                                */
    UWORD  last_result;   /* exit code of the last run (0/5/10)            */
    ULONG  files_seen, files_copied, files_skipped, conflicts, errors;
    ULONG  bytes_copied;
    ULONG  wakeups;       /* timer wakeups since start (idle proof)        */
    char   job[32];       /* current or last job                           */
};

struct OSyncMsg {
    struct Message      msg;      /* mn_ReplyPort = the client's own port  */
    UBYTE               protocol; /* client's OSYNC_PROTOCOL               */
    UBYTE               opcode;
    UWORD               result;   /* set by the daemon: OSR_OK, else a code */
    char                job[32];
    struct OSyncStatus *status;   /* may be NULL                           */
};

/* Send one command to the daemon and wait for its answer. Returns the daemon's result (OSR_...), or -1
 * when no daemon is running. `job` may be NULL; `st` may be NULL. The daemon answers at once, also
 * while a run is in progress; it never keeps a pointer after the reply. */
int ipc_send(int opcode, const char *job, struct OSyncStatus *st);

#endif
