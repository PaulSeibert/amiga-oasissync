/* OasisSync - the schedule arithmetic (SPEC section 5): the daemon wakes once a minute and counts the
 * wakeups; `EVERY n` means n wakeups after the last run (or after the start). Plain C, no OS calls,
 * tested by tests/test_proto.c. The counter is unsigned 32 bit and may wrap: all compares are
 * differences. */
#ifndef SCHED_H
#define SCHED_H

#define SCHED_EVERY_MAX 100000UL    /* minutes (about 70 days) */

/* the wake count at which a job that ran at `wake` is due again */
unsigned long sched_next(unsigned long wake, unsigned long every);
/* is a job due? `every` 0 = on request only, never due */
int sched_due(unsigned long wake, unsigned long next, unsigned long every);
int sched_every_ok(unsigned long every);

#endif
