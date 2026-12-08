/* Host test for the pure decision function (SPEC section 4.2 and 11). Table driven.
 *   gcc -Wall -Isrc -o build/test_decide tests/test_decide.c src/decide.c && build/test_decide
 * decide.c has no OS calls, so it is compiled for the PC. Written first, red until decide.c exists. */
#include <stdio.h>
#include <string.h>
#include "decide.h"

#define SEC 50L                      /* DateStamp ticks per second */
#define DAY0 8000L                   /* an arbitrary day, 2000-ish */
#define MIN0 600L

static int fails, runs;

static struct OsStamp st(long d, long m, long t)
{
    struct OsStamp s;
    s.days = d;
    s.minute = m;
    s.tick = t;
    return s;
}

/* a time `ticks` after the base time (the base is mid-day, so +-1 day never leaves the table) */
static struct OsStamp at(long ticks)
{
    long total = MIN0 * 3000L + ticks;          /* ticks since midnight of DAY0 */
    long d = DAY0, m;
    while (total < 0) {
        total += 1440L * 3000L;
        d--;
    }
    while (total >= 1440L * 3000L) {
        total -= 1440L * 3000L;
        d++;
    }
    m = total / 3000L;
    return st(d, m, total % 3000L);
}

static const char *name(int d)
{
    static const char *const n[] = { "COPY", "REPLACE", "SKIP", "CONFLICT" };
    return d >= 0 && d < 4 ? n[d] : "?";
}

static void expect_decide(const char *what, int have, long sdelta, long ssz, long tdelta, long tsz, long tol, int want)
{
    struct OsStamp s = at(sdelta), t = at(tdelta);
    int got = os_decide(have, &s, ssz, &t, tsz, tol);
    runs++;
    if (got != want) {
        fails++;
        printf("FAIL %-58s got %s want %s\n", what, name(got), name(want));
    } else
        printf("PASS %s\n", what);
}

static void expect_diff(const char *what, struct OsStamp a, struct OsStamp b, long want)
{
    long got = os_stamp_diff(&a, &b);
    runs++;
    if (got != want) {
        fails++;
        printf("FAIL %-58s got %ld want %ld\n", what, got, want);
    } else
        printf("PASS %s\n", what);
}

int main(void)
{
    /* ---- the rules of section 4.2 */
    expect_decide("missing on the target -> copy", 0, 0, 100, 0, 0, 2, DEC_COPY);
    expect_decide("missing on the target, zero bytes -> copy", 0, 0, 0, 0, 0, 2, DEC_COPY);
    expect_decide("equal date, same size -> skip", 1, 0, 100, 0, 100, 2, DEC_SKIP);
    expect_decide("equal date, size differs -> replace", 1, 0, 100, 0, 99, 2, DEC_REPLACE);
    expect_decide("equal date, source empty, target not -> replace", 1, 0, 0, 0, 5, 2, DEC_REPLACE);
    expect_decide("source newer by 10 s -> replace", 1, 10 * SEC, 100, 0, 100, 2, DEC_REPLACE);
    expect_decide("source newer by 10 s, size differs -> replace", 1, 10 * SEC, 100, 0, 7, 2, DEC_REPLACE);
    expect_decide("target newer by 10 s -> conflict, never replace", 1, 0, 100, 10 * SEC, 100, 2, DEC_CONFLICT);
    expect_decide("target newer by 10 s, size differs -> conflict", 1, 0, 100, 10 * SEC, 7, 2, DEC_CONFLICT);

    /* ---- tolerance edges at 0, 2 and 3 seconds (default tolerance 2 s) */
    expect_decide("tol 2: source newer by 1 s, same size -> skip", 1, 1 * SEC, 5, 0, 5, 2, DEC_SKIP);
    expect_decide("tol 2: source newer by exactly 2 s -> skip", 1, 2 * SEC, 5, 0, 5, 2, DEC_SKIP);
    expect_decide("tol 2: source newer by 2 s + 1 tick -> replace", 1, 2 * SEC + 1, 5, 0, 5, 2, DEC_REPLACE);
    expect_decide("tol 2: source newer by 3 s -> replace", 1, 3 * SEC, 5, 0, 5, 2, DEC_REPLACE);
    expect_decide("tol 2: target newer by 1 s, same size -> skip", 1, 0, 5, 1 * SEC, 5, 2, DEC_SKIP);
    expect_decide("tol 2: target newer by exactly 2 s -> skip", 1, 0, 5, 2 * SEC, 5, 2, DEC_SKIP);
    expect_decide("tol 2: target newer by 2 s + 1 tick -> conflict", 1, 0, 5, 2 * SEC + 1, 5, 2, DEC_CONFLICT);
    expect_decide("tol 2: target newer by 3 s -> conflict", 1, 0, 5, 3 * SEC, 5, 2, DEC_CONFLICT);
    expect_decide("tol 0: equal -> skip", 1, 0, 5, 0, 5, 0, DEC_SKIP);
    expect_decide("tol 0: source newer by 1 tick -> replace", 1, 1, 5, 0, 5, 0, DEC_REPLACE);
    expect_decide("tol 0: target newer by 1 tick -> conflict", 1, 0, 5, 1, 5, 0, DEC_CONFLICT);
    expect_decide("tol 3: source newer by 3 s -> skip", 1, 3 * SEC, 5, 0, 5, 3, DEC_SKIP);
    expect_decide("tol 3: source newer by 3 s + 1 tick -> replace", 1, 3 * SEC + 1, 5, 0, 5, 3, DEC_REPLACE);
    expect_decide("tol 3: target newer by 3 s -> skip", 1, 0, 5, 3 * SEC, 5, 3, DEC_SKIP);
    expect_decide("tol 3: target newer by 4 s -> conflict", 1, 0, 5, 4 * SEC, 5, 3, DEC_CONFLICT);

    /* ---- inside the tolerance the size decides, and a newer target is never overwritten */
    expect_decide("tol 2: source newer by 1 s, size differs -> replace", 1, 1 * SEC, 5, 0, 6, 2, DEC_REPLACE);
    expect_decide("tol 2: target newer by 1 s, size differs -> conflict", 1, 0, 5, 1 * SEC, 6, 2, DEC_CONFLICT);
    expect_decide("tol 0: target newer by 1 tick, size differs -> conflict", 1, 0, 5, 1, 6, 0, DEC_CONFLICT);

    /* ---- big and odd tolerances: FAT (2 s rounding), a time zone off by an hour, nonsense values */
    expect_decide("tol 3600: source newer by 3599 s -> skip", 1, 3599 * SEC, 5, 0, 5, 3600, DEC_SKIP);
    expect_decide("tol 3600: source newer by 3601 s -> replace", 1, 3601 * SEC, 5, 0, 5, 3600, DEC_REPLACE);
    expect_decide("negative tolerance counts as 0", 1, 1, 5, 0, 5, -5, DEC_REPLACE);
    expect_decide("huge tolerance does not overflow (1 day apart -> skip)", 1, 86400L * SEC, 5, 0, 5, 2000000000L, DEC_SKIP);

    /* ---- DateStamp arithmetic: days, minutes, ticks */
    expect_diff("same stamp", st(8000, 600, 10), st(8000, 600, 10), 0);
    expect_diff("1 tick", st(8000, 600, 11), st(8000, 600, 10), 1);
    expect_diff("1 s = 50 ticks", st(8000, 600, 60), st(8000, 600, 10), 50);
    expect_diff("1 minute = 3000 ticks", st(8000, 601, 0), st(8000, 600, 0), 3000);
    expect_diff("minute and ticks together", st(8000, 601, 49), st(8000, 600, 0), 3049);
    expect_diff("1 day = 4320000 ticks", st(8001, 600, 0), st(8000, 600, 0), 4320000L);
    expect_diff("midnight roll: 00:00:00 vs 23:59:59 the day before = 50 ticks",
                st(8001, 0, 0), st(8000, 1439, 2950), 50);
    expect_diff("negative result", st(8000, 600, 0), st(8000, 601, 0), -3000);
    expect_diff("negative across midnight", st(8000, 1439, 2950), st(8001, 0, 0), -50);
    expect_diff("one year apart is exact", st(8365, 0, 0), st(8000, 0, 0), 365L * 4320000L);
    expect_diff("far apart saturates high", st(30000, 0, 0), st(8000, 0, 0), 2000000000L);
    expect_diff("far apart saturates low", st(8000, 0, 0), st(30000, 0, 0), -2000000000L);

    printf("%d of %d passed\n", runs - fails, runs);
    return fails ? 1 : 0;
}
