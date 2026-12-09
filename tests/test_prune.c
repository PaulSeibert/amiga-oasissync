/* Host test: the prune safety brake (SPEC section 4.6). os_prune_allowed(cand, total, maxpct) says
 * whether a prune that would remove `cand` of the target's `total` files may go ahead under
 * MAXPRUNE `maxpct` percent. Table-driven; the expected values are worked out by hand here, not
 * by calling the function under test. Compile: gcc -Isrc tests/test_prune.c src/decide.c */
#include <stdio.h>
#include "decide.h"

struct Case {
    unsigned long cand, total, pct;
    int allowed;
    const char *why;
};

static const struct Case cases[] = {
    { 0, 0, 10, 1, "nothing to remove, empty target" },
    { 0, 50, 0, 1, "nothing to remove, MAXPRUNE 0" },
    { 1, 10, 10, 1, "exactly 10 percent is allowed" },
    { 2, 10, 10, 0, "20 percent over a limit of 10" },
    { 1, 9, 10, 0, "11.1 percent over a limit of 10" },
    { 3, 31, 10, 1, "9.7 percent" },
    { 4, 31, 10, 0, "12.9 percent" },
    { 5, 33, 10, 0, "15.2 percent over the default (T12 case b)" },
    { 5, 33, 20, 1, "15.2 percent under a limit of 20 (T12 case c)" },
    { 2, 30, 10, 1, "6.7 percent (T12 case a)" },
    { 1, 5, 0, 0, "MAXPRUNE 0 allows no removal at all" },
    { 1, 1, 100, 1, "100 percent allows everything" },
    { 1, 1, 99, 0, "99 percent does not allow 100 percent" },
    { 7, 7, 250, 1, "a limit over 100 counts as 100" },
    { 50, 500, 10, 1, "exactly 10 percent of 500" },
    { 51, 500, 10, 0, "10.2 percent of 500" },
    { 400000, 4000000, 10, 1, "large numbers do not overflow" },
    { 400001, 4000000, 10, 0, "large numbers, one over" },
};

int main(void)
{
    unsigned i, fails = 0, n = sizeof(cases) / sizeof(cases[0]);
    for (i = 0; i < n; i++) {
        int got = os_prune_allowed(cases[i].cand, cases[i].total, cases[i].pct);
        if (got != cases[i].allowed) {
            printf("FAIL cand %lu of %lu, limit %lu: got %d want %d (%s)\n", cases[i].cand, cases[i].total,
                   cases[i].pct, got, cases[i].allowed, cases[i].why);
            fails++;
        }
    }
    if (fails) {
        printf("%u of %u prune brake cases FAILED\n", fails, n);
        return 1;
    }
    printf("PASS all %u prune brake cases\n", n);
    return 0;
}
