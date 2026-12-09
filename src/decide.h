/* OasisSync - the pure decision function (SPEC section 4.2). No OS calls: it is compiled for the
 * PC as well and tested table-driven by tests/test_decide.c. */
#ifndef DECIDE_H
#define DECIDE_H

/* the same three numbers as an AmigaDOS DateStamp: days since 1.1.1978, minutes since midnight,
 * ticks (1/50 s) since the minute */
struct OsStamp {
    long days;
    long minute;
    long tick;
};

#define OS_TICKS_PER_SEC 50L
#define OS_TOLERANCE_DEFAULT 2L     /* seconds; set higher for FAT (2 s rounding) */
#define OS_TOLERANCE_MAX 100000L    /* seconds; larger values are clamped (no 32-bit overflow) */

enum { DEC_COPY, DEC_REPLACE, DEC_SKIP, DEC_CONFLICT };

/* a - b in ticks. More than 400 days apart saturates at +-2000000000 so it fits 32 bits. */
long os_stamp_diff(const struct OsStamp *a, const struct OsStamp *b);

/* What to do with one source file:
 *   no target file                         DEC_COPY
 *   source newer than target by more than the tolerance      DEC_REPLACE
 *   target newer than source by more than the tolerance      DEC_CONFLICT (never overwritten)
 *   dates equal within the tolerance, same size              DEC_SKIP
 *   dates equal within the tolerance, size differs           DEC_REPLACE, unless the target is
 *                                                            strictly newer: then DEC_CONFLICT
 * tol_secs below 0 counts as 0. */
int os_decide(int have_target, const struct OsStamp *src, long srcsize, const struct OsStamp *tgt, long tgtsize,
              long tol_secs);

/* The prune safety brake (SPEC section 4.6): may a prune that removes `cand` of the target's `total`
 * files go ahead under MAXPRUNE `maxpct` percent? Allowed when nothing is removed, when the limit is
 * 100 or more, or when cand * 100 <= maxpct * total (so exactly the limit is allowed). */
int os_prune_allowed(unsigned long cand, unsigned long total, unsigned long maxpct);

#endif
