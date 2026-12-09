/* Test helper (never shipped): the idle-cost meter of T18. "spin <seconds>" counts in a tight loop at
 * priority -10 (below the daemon's -5, so the daemon can preempt it) and prints how far it got:
 *   SPIN <count> <elapsed ticks>
 * The same run with and without the daemon asleep in Wait() shows what the daemon costs. */
#include <exec/types.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>

static void put(const char *s)
{
    BPTR o = Output();
    LONG n = 0;
    while (s[n])
        n++;
    if (o)
        Write(o, (APTR)s, n);
}

static void putnum(ULONG v)
{
    char b[12];
    int i = 11;
    b[i] = 0;
    do {
        b[--i] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    put(b + i);
}

static LONG ticks(void)
{
    struct DateStamp d;
    DateStamp(&d);
    return d.ds_Days * 86400L * 50 + d.ds_Minute * 3000L + d.ds_Tick;
}

int main(int argc, char **argv)
{
    ULONG secs = 0, n = 0;
    volatile ULONG c;
    LONG t0, t;
    int i;

    if (argc > 1)
        for (i = 0; argv[1][i] >= '0' && argv[1][i] <= '9'; i++)
            secs = secs * 10 + (ULONG)(argv[1][i] - '0');
    if (!secs)
        secs = 10;
    SetTaskPri(FindTask(NULL), -10);
    t0 = ticks();
    do {
        for (c = 0; c < 2000; c++)
            n++;
        t = ticks() - t0;
    } while ((ULONG)t < secs * 50);
    put("SPIN ");
    putnum(n);
    put(" ");
    putnum((ULONG)t);
    put("\n");
    return 0;
}
