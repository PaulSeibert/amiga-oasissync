/* OasisSync - schedule arithmetic. Plain C, no OS calls. Written by Paul Seibert,
 * (c) 2026 Desert Palms Software. */
#include "sched.h"

unsigned long sched_next(unsigned long wake, unsigned long every)
{
    return (wake + every) & 0xFFFFFFFFUL;
}

int sched_due(unsigned long wake, unsigned long next, unsigned long every)
{
    return every != 0 && (((wake - next) & 0xFFFFFFFFUL) < 0x80000000UL);
}

int sched_every_ok(unsigned long every)
{
    return every <= SCHED_EVERY_MAX;
}
