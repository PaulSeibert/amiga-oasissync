/* OasisSync - the pure decision function. No OS calls, no includes beyond decide.h. */
#include "decide.h"

#define TICKS_PER_MIN 3000L
#define TICKS_PER_DAY 4320000L
#define SATURATE 2000000000L

long os_stamp_diff(const struct OsStamp *a, const struct OsStamp *b)
{
    long d = a->days - b->days;
    if (d > 400)
        return SATURATE;
    if (d < -400)
        return -SATURATE;
    /* |d| <= 400 days = 1.73e9 ticks; the minute and tick terms add at most 4.4e6: fits 32 bits */
    return d * TICKS_PER_DAY + (a->minute - b->minute) * TICKS_PER_MIN + (a->tick - b->tick);
}

int os_decide(int have_target, const struct OsStamp *src, long srcsize, const struct OsStamp *tgt, long tgtsize,
              long tol_secs)
{
    long d, lim;
    if (!have_target)
        return DEC_COPY;
    if (tol_secs < 0)
        tol_secs = 0;
    if (tol_secs > OS_TOLERANCE_MAX)
        tol_secs = OS_TOLERANCE_MAX;
    lim = tol_secs * OS_TICKS_PER_SEC;
    d = os_stamp_diff(src, tgt);
    if (d > lim)
        return DEC_REPLACE;
    if (d < -lim)
        return DEC_CONFLICT;
    if (srcsize == tgtsize)
        return DEC_SKIP;
    /* equal within the tolerance but the size differs: the source wins unless the target is newer */
    return d < 0 ? DEC_CONFLICT : DEC_REPLACE;
}

int os_prune_allowed(unsigned long cand, unsigned long total, unsigned long maxpct)
{
    if (cand == 0 || maxpct >= 100)
        return 1;
    return cand * 100UL <= maxpct * total;
}
