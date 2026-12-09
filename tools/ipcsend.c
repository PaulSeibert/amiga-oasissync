/* Test helper (never shipped): send one raw message to OasisSync.port (SPEC section 6, T16), with any
 * protocol and opcode number, so the daemon's answer to a message it does not know can be seen:
 *   ipcsend <protocol> <opcode> [<job> [<repeat>]]
 * prints "IPC <protocol> <opcode> result <n>" (and, for a STATUS answer, state and wakeups), or
 * "IPC no port". With <repeat> it sends that many messages and prints how many were answered: a reply
 * port that leaked its signal bit would run dry after about 20.
 * Kickstart 1.3 (V33) calls only. */
#include <exec/types.h>
#include <exec/ports.h>
#include <exec/nodes.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "util.h"
#include "ipc.h"

static void put(const char *s)
{
    BPTR o = Output();
    if (o)
        Write(o, (APTR)s, slen(s));
}

/* one raw message: the result, or -1 when there is no port, -2 when no signal bit is free */
static int send_raw(int protocol, int opcode, const char *job, struct OSyncStatus *st)
{
    static struct OSyncMsg m;
    static struct MsgPort rp;
    struct MsgPort *port;
    BYTE sb = AllocSignal(-1);
    char *z = (char *)&m;
    int i;

    if (sb < 0)
        return -2;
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
    m.protocol = (UBYTE)protocol;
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
    WaitPort(&rp);
    GetMsg(&rp);
    FreeSignal(sb);
    return m.result;
}

static LONG num(const char *s)
{
    LONG n = 0;
    while (*s >= '0' && *s <= '9')
        n = n * 10 + (*s++ - '0');
    return n;
}

int main(int argc, char **argv)
{
    static struct OSyncStatus st;
    char b[120];
    LONG p, o, rep = 1, i, ok = 0, r = 0;

    if (argc < 3) {
        put("usage: ipcsend <protocol> <opcode> [<job> [<repeat>]]\n");
        return 20;
    }
    p = num(argv[1]);
    o = num(argv[2]);
    if (argc > 4)
        rep = num(argv[4]);
    for (i = 0; i < rep; i++) {
        r = send_raw((int)p, (int)o, argc > 3 ? argv[3] : 0, &st);
        if (r >= 0)
            ok++;
        else
            break;
    }
    if (r == -1) {
        put("IPC no port\n");
        return 5;
    }
    if (rep > 1) {
        fmt(b, "IPC %ld %ld repeated %ld answered %ld last result %ld\n", p, o, rep, ok, (LONG)r);
        put(b);
        return ok == rep ? 0 : 10;
    }
    fmt(b, "IPC %ld %ld result %ld\n", p, o, (LONG)r);
    put(b);
    if (o == OSYNC_STATUS && r == 0) {
        fmt(b, "STATE %ld WAKEUPS %ld LAST %ld\n", (LONG)st.state, (LONG)st.wakeups, (LONG)st.last_result);
        put(b);
    }
    return r == 0 ? 0 : 10;
}
