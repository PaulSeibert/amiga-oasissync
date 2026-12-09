/* Host test: the IPC message validation (SPEC section 6, T16), the command words of the command line
 * and the schedule arithmetic (SPEC section 5: a 60 s wakeup count, EVERY n minutes, T18).
 * Compile: gcc -Isrc tests/test_proto.c src/proto.c src/sched.c */
#include <stdio.h>
#include <string.h>
#include "proto.h"
#include "sched.h"

static int fails, checks;

static void ok(int cond, const char *what)
{
    checks++;
    if (!cond) {
        printf("FAIL %s\n", what);
        fails++;
    }
}

int main(void)
{
    int op, p;
    char d[120];

    /* SPEC section 6: the opcodes are 1..7 and the protocol is 1; anything else is answered with result 1 */
    ok(OSYNC_PROTOCOL == 1, "protocol is 1");
    ok(OSYNC_NOW == 1 && OSYNC_ABORT == 2 && OSYNC_STATUS == 3 && OSYNC_STOP == 4 && OSYNC_PAUSE == 5 &&
       OSYNC_RESUME == 6 && OSYNC_RELOAD == 7, "opcode numbers as in SPEC 6");
    for (op = 1; op <= 7; op++) {
        sprintf(d, "opcode %d with protocol 1 is accepted", op);
        ok(proto_check(1, op) == 0, d);
    }
    for (op = 0; op < 256; op++) {
        if (op >= 1 && op <= 7)
            continue;
        sprintf(d, "unknown opcode %d is refused with result 1 (never ignored)", op);
        ok(proto_check(1, op) == 1, d);
    }
    for (p = 0; p < 256; p++) {
        if (p == 1)
            continue;
        sprintf(d, "unknown protocol %d is refused with result 1", p);
        ok(proto_check(p, OSYNC_STATUS) == 1, d);
    }
    ok(proto_check(0, 0) == 1 && proto_check(255, 255) == 1, "both wrong is refused");
    /* the command words */
    ok(proto_opcode("NOW") == OSYNC_NOW && proto_opcode("now") == OSYNC_NOW && proto_opcode("Now") == OSYNC_NOW, "NOW any case");
    ok(proto_opcode("ABORT") == OSYNC_ABORT, "ABORT");
    ok(proto_opcode("status") == OSYNC_STATUS, "STATUS");
    ok(proto_opcode("StOp") == OSYNC_STOP, "STOP");
    ok(proto_opcode("PAUSE") == OSYNC_PAUSE, "PAUSE");
    ok(proto_opcode("resume") == OSYNC_RESUME, "RESUME");
    ok(proto_opcode("RELOAD") == OSYNC_RELOAD, "RELOAD");
    ok(proto_opcode("START") == 0 && proto_opcode("ABOUT") == 0 && proto_opcode("") == 0 && proto_opcode("NOWX") == 0 &&
       proto_opcode("NO") == 0 && proto_opcode("STATU") == 0 && proto_opcode("STATUSS") == 0, "words that are not messages give 0");
    ok(proto_opname(OSYNC_STOP) != 0 && !strcmp(proto_opname(OSYNC_STOP), "STOP") && proto_opname(0) == 0 && proto_opname(8) == 0,
       "opcode names");
    /* result codes */
    ok(OSR_OK == 0 && OSR_BADMSG == 1, "result 0 ok, 1 bad message (SPEC 6)");

    /* the schedule: wake counts minutes, EVERY n is n wakeups after the last run or the start */
    ok(sched_next(0, 30) == 30 && sched_next(5, 1) == 6, "next = wake + every");
    ok(sched_every_ok(0) && sched_every_ok(1) && sched_every_ok(SCHED_EVERY_MAX) && !sched_every_ok(SCHED_EVERY_MAX + 1), "EVERY range");
    ok(!sched_due(0, 1, 1) && sched_due(1, 1, 1) && sched_due(2, 1, 1), "due when wake >= next");
    ok(!sched_due(99, 100, 1) && sched_due(100, 100, 1), "due exactly at next, not before");
    ok(!sched_due(1000, 1, 0) && !sched_due(0, 0, 0), "a job with every 0 is never due");
    /* the wake counter wraps after 2^32 wakeups; the arithmetic must still be right */
    ok(sched_next(0xFFFFFFFFUL, 2) == 1, "next wraps");
    ok(!sched_due(0xFFFFFFFFUL, 1, 1) && !sched_due(0, 1, 1) && sched_due(1, 1, 1), "due across the wrap");
    ok(sched_due(2, 0xFFFFFFFEUL, 1), "late by 4 across the wrap is due");
    ok(!sched_due(0xFFFFFFFEUL, 5, 1), "a next 7 ahead of wake across the wrap is not due");
    /* N idle minutes = N wakeups: a job EVERY 3 is due on the 3rd, then (re-armed at that wake) the 6th */
    {
        unsigned long wake = 0, next = sched_next(0, 3), runs = 0;
        int m;
        for (m = 1; m <= 12; m++) {
            wake++;
            if (sched_due(wake, next, 3)) {
                runs++;
                next = sched_next(wake, 3);
            }
        }
        sprintf(d, "12 wakeups, EVERY 3: 4 runs (got %lu)", runs);
        ok(runs == 4, d);
    }
    /* after a run the job is re-armed for a later wake, not the same one */
    {
        unsigned long next = sched_next(10, 1);
        ok(sched_due(11, next, 1) && !sched_due(11, sched_next(11, 1), 1), "after a run the job is re-armed for a later wake");
    }
    if (fails) {
        printf("%d of %d protocol and schedule checks FAILED\n", fails, checks);
        return 1;
    }
    printf("PASS all %d protocol and schedule checks\n", checks);
    return 0;
}
