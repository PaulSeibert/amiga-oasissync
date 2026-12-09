/* Test helper (never shipped): a SysMon-style task list for the idle proof (SPEC T18). Prints one line
 *   TASK <state> <priority> <name>
 * for the running task, every ready task and every waiting task (walked under Disable, copied, printed
 * after Enable). A daemon that sleeps in Wait() shows up as state WAIT and never as READY.
 * Kickstart 1.3 (V33) calls only. */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/tasks.h>
#include <exec/lists.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "util.h"

#define MAXT 40

static struct {
    char name[32];
    int pri;
    const char *state;
} t[MAXT];
static int n;

static void add(struct Task *k, const char *state)
{
    if (n < MAXT) {
        t[n].pri = k->tc_Node.ln_Pri;
        t[n].state = state;
        scopy(t[n].name, k->tc_Node.ln_Name ? k->tc_Node.ln_Name : "(no name)", sizeof(t[n].name));
        n++;
    }
}

int main(void)
{
    struct Node *nd;
    char b[100];
    int i;
    BPTR o = Output();

    Disable();
    add(SysBase->ThisTask, "RUN");
    for (nd = SysBase->TaskReady.lh_Head; nd->ln_Succ; nd = nd->ln_Succ)
        add((struct Task *)nd, "READY");
    for (nd = SysBase->TaskWait.lh_Head; nd->ln_Succ; nd = nd->ln_Succ)
        add((struct Task *)nd, "WAIT");
    Enable();
    for (i = 0; i < n && o; i++) {
        fmt(b, "TASK %s %ld %s\n", t[i].state, (LONG)t[i].pri, t[i].name);
        Write(o, b, slen(b));
    }
    return 0;
}
