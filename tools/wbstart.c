/* Test helper (never shipped): start a program the way Workbench does (SPEC T20). Workbench loads the
 * program, makes a Process with CreateProc and sends it a WBStartup message on its pr_MsgPort; the
 * program's start-up code replies to that message when it ends. This helper does the same and then
 * waits for the reply, so run it with "Run >NIL: wbstart <drawer> <name>": it ends when the daemon ends.
 * The icon (<name>.info in <drawer>) is read by the program for its tool types.
 * Kickstart 1.3 (V33) calls only. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <exec/nodes.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>
#include <proto/exec.h>
#include <proto/dos.h>

static BPTR logfh;

static void say(const char *s)
{
    BPTR o = logfh ? logfh : Output();
    LONG n = 0;
    while (s[n])
        n++;
    if (o)
        Write(o, (APTR)s, n);
}

int main(int argc, char **argv)
{
    static struct MsgPort rp;
    struct WBStartup *wbs;
    struct WBArg *arg;
    struct MsgPort *child;
    char path[200];
    BPTR seg, lock;
    BYTE sb;
    int i, n = 0, k;

    if (argc < 3) {
        say("usage: wbstart <drawer> <program>\n");
        return 20;
    }
    if (argc > 3)                                       /* optional 3rd argument: a file for the messages */
        logfh = Open((STRPTR)argv[3], MODE_NEWFILE);
    say("wbstart: begin\n");
    for (i = 0; argv[1][i] && n < 150; i++)
        path[n++] = argv[1][i];
    if (n && path[n - 1] != ':' && path[n - 1] != '/')
        path[n++] = '/';
    for (k = 0; argv[2][k] && n < 198; k++)
        path[n++] = argv[2][k];
    path[n] = 0;
    seg = LoadSeg((STRPTR)path);
    lock = Lock((STRPTR)argv[1], SHARED_LOCK);
    if (!seg || !lock) {
        say("wbstart: cannot load the program or lock its drawer\n");
        return 20;
    }
    wbs = AllocMem(sizeof(*wbs) + sizeof(struct WBArg), MEMF_PUBLIC | MEMF_CLEAR);
    sb = AllocSignal(-1);
    if (!wbs || sb < 0)
        return 20;
    arg = (struct WBArg *)(wbs + 1);
    rp.mp_Node.ln_Type = NT_MSGPORT;
    rp.mp_Flags = PA_SIGNAL;
    rp.mp_SigBit = (UBYTE)sb;
    rp.mp_SigTask = FindTask(NULL);
    rp.mp_MsgList.lh_Head = (struct Node *)&rp.mp_MsgList.lh_Tail;
    rp.mp_MsgList.lh_Tail = NULL;
    rp.mp_MsgList.lh_TailPred = (struct Node *)&rp.mp_MsgList.lh_Head;
    arg->wa_Lock = lock;
    arg->wa_Name = (UBYTE *)argv[2];
    wbs->sm_Message.mn_Node.ln_Type = NT_MESSAGE;
    wbs->sm_Message.mn_Length = sizeof(*wbs);
    wbs->sm_Message.mn_ReplyPort = &rp;
    wbs->sm_NumArgs = 1;
    wbs->sm_ArgList = arg;
    wbs->sm_Segment = seg;
    child = CreateProc((STRPTR) "OasisSyncWB", 0, seg, 8192);
    if (!child) {
        say("wbstart: CreateProc failed\n");
        return 20;
    }
    wbs->sm_Process = child;
    say("wbstart: message sent\n");
    PutMsg(child, &wbs->sm_Message);
    WaitPort(&rp);                                      /* the program replies when it ends, as for Workbench */
    GetMsg(&rp);
    say("wbstart: reply received\n");
    FreeSignal(sb);
    if (logfh)
        Close(logfh);
    return 0;
}
