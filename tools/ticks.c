/* ticks: prints the AmigaDOS DateStamp as "days minutes ticks" (test helper, not shipped).
 * The test disk runs it before and after a job; checksync.py turns the difference into time. */
#include <exec/types.h>
#include <dos/dos.h>
#include <proto/dos.h>

static void put(char *p, LONG v, int *n)
{
    char t[12];
    int i = 0;
    if (v == 0)
        t[i++] = '0';
    while (v > 0) {
        t[i++] = '0' + (v % 10);
        v /= 10;
    }
    while (i)
        p[(*n)++] = t[--i];
}

int main(int argc, char **argv)
{
    struct DateStamp ds;
    char line[48];
    int n = 0;
    DateStamp(&ds);
    put(line, ds.ds_Days, &n);
    line[n++] = ' ';
    put(line, ds.ds_Minute, &n);
    line[n++] = ' ';
    put(line, ds.ds_Tick, &n);
    line[n++] = '\n';
    Write(Output(), line, n);
    return 0;
}
