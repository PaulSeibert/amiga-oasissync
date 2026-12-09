/* OasisSync - the client side of the command port (SPEC section 6). Written by Paul Seibert,
 * (c) 2026 Desert Palms Software. Kickstart 1.3 (V33) calls only: a hand-built reply port
 * (AllocSignal, no CreateMsgPort), the message is static, the wait is on the reply only. */
#include <exec/types.h>
#include <exec/ports.h>
#include <exec/nodes.h>
#include <proto/exec.h>
#include "util.h"
#include "ipc.h"

int ipc_send(int opcode, const char *job, struct OSyncStatus *st)
{
    static struct OSyncMsg m;
    static struct MsgPort rp;
    struct MsgPort *port;
    BYTE sb = AllocSignal(-1);
    char *z = (char *)&m;
    int i;

    if (sb < 0)
        return -1;
    for (i = 0; i < (int)sizeof(m); i++)
        z[i] = 0;
    rp.mp_Node.ln_Type = NT_MSGPORT;
    rp.mp_Flags = PA_SIGNAL;
    rp.mp_SigBit = (UBYTE)sb;
    rp.mp_SigTask = FindTask(NULL);
    rp.mp_MsgList.lh_Head = (struct Node *)&rp.mp_MsgList.lh_Tail;
    rp.mp_MsgList.lh_Tail = NULL;
    rp.mp_MsgList.lh_TailPred = (struct Node *)&rp.mp_MsgList.lh_Head;
    m.msg.mn_Node.ln_Type = NT_MESSAGE;
    m.msg.mn_Length = sizeof(m);
    m.msg.mn_ReplyPort = &rp;
    m.protocol = OSYNC_PROTOCOL;
    m.opcode = (UBYTE)opcode;
    if (job)
        scopy(m.job, job, sizeof(m.job));
    m.status = st;
    Forbid();
    port = FindPort((STRPTR)OSYNC_PORT);
    if (port)
        PutMsg(port, &m.msg);
    Permit();
    if (!port) {
        FreeSignal(sb);
        return -1;
    }
    WaitPort(&rp);                                      /* the daemon answers every message, also during a run */
    GetMsg(&rp);
    FreeSignal(sb);
    return m.result;
}
