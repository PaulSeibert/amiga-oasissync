/* Host test: the pure part of the snapshot (SPEC section 10): archive names, dating, temporary names,
 * "archive inside the target", the LhA command line. Table driven; the expected values were written from
 * the SPEC and from Python's datetime (dates), not read from snapname.c.
 * Compile: gcc -Isrc tests/test_snap.c src/snapname.c */
#include <stdio.h>
#include <string.h>
#include "snapname.h"

static int fails, checks;

static void ok(int cond, const char *what, const char *detail)
{
    checks++;
    if (!cond) {
        printf("FAIL %s%s%s\n", what, detail[0] ? " -- " : "", detail);
        fails++;
    }
}

static const struct { unsigned long days; int y, m, d; } dates[] = {
    { 0, 1978, 1, 1 },      { 364, 1978, 12, 31 },  { 365, 1979, 1, 1 },    { 788, 1980, 2, 28 },
    { 789, 1980, 2, 29 },   { 790, 1980, 3, 1 },    { 8034, 1999, 12, 31 }, { 8094, 2000, 2, 29 },
    { 8095, 2000, 3, 1 },   { 17874, 2026, 12, 9 }, { 17896, 2026, 12, 31 }, { 17897, 2027, 1, 1 },
    { 18321, 2028, 2, 29 }, { 44559, 2099, 12, 31 }, { 44619, 2100, 3, 1 },
};

static int dim(int y, int m)
{
    static const int n[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : n[m - 1];
}

static void name(const char *what, const char *path, int dated, unsigned long days, int minute, const char *want)
{
    char out[64], d[160];
    int r = snap_name(out, sizeof(out), path, dated, days, minute);
    sprintf(d, "got %d \"%s\", want \"%s\"", r, r ? "" : out, want ? want : "(refused)");
    ok(want ? r == 0 && !strcmp(out, want) : r == -1, what, d);
}

static void inside(const char *a, const char *t, int want)
{
    char d[160];
    sprintf(d, "archive %s target %s want %d", a, t, want);
    ok(snap_inside(a, t) == want, "snap_inside", d);
}

int main(void)
{
    unsigned i;
    int y, m, d, py = 1978, pm = 1, pd = 1;
    unsigned long day;
    char out[300], det[200];

    /* the calendar arithmetic: table, then every day up to 2100 follows its predecessor by exactly one day */
    for (i = 0; i < sizeof(dates) / sizeof(dates[0]); i++) {
        snap_civil(dates[i].days, &y, &m, &d);
        sprintf(det, "day %lu: got %d-%d-%d want %d-%d-%d", dates[i].days, y, m, d, dates[i].y, dates[i].m, dates[i].d);
        ok(y == dates[i].y && m == dates[i].m && d == dates[i].d, "snap_civil table", det);
    }
    for (day = 1; day < 44700UL; day++) {
        snap_civil(day, &y, &m, &d);
        if (pd < dim(py, pm) ? !(y == py && m == pm && d == pd + 1) : pm < 12 ? !(y == py && m == pm + 1 && d == 1)
                                                                              : !(y == py + 1 && m == 1 && d == 1)) {
            sprintf(det, "day %lu is %d-%d-%d after %d-%d-%d", day, y, m, d, py, pm, pd);
            ok(0, "snap_civil is continuous", det);
            break;
        }
        py = y; pm = m; pd = d;
    }
    ok(day == 44700UL, "snap_civil is continuous over 122 years", "");

    /* a fixed name is used as it is; a dated one gets -YYYYMMDD-HHMM before .lha, the case of the suffix kept */
    name("fixed name", "DH0:Backups/work.lha", 0, 17874, 870, "DH0:Backups/work.lha");
    name("dated name", "DH0:Backups/work.lha", 1, 17874, 14 * 60 + 30, "DH0:Backups/work-20261209-1430.lha");
    name("dated, midnight", "DH0:work.lha", 1, 17897, 0, "DH0:work-20270101-0000.lha");
    name("dated, last minute", "DH0:work.lha", 1, 17896, 23 * 60 + 59, "DH0:work-20261231-2359.lha");
    name("dated, upper case suffix", "DH0:WORK.LHA", 1, 17874, 5, "DH0:WORK-20261209-0005.LHA");
    name("dated, 12 character base fits (30)", "Work:x/abcdefghijkl.lha", 1, 17874, 0, "Work:x/abcdefghijkl-20261209-0000.lha");
    name("dated, 13 character base is 31: refused", "Work:x/abcdefghijklm.lha", 1, 17874, 0, 0);
    name("fixed, 26 character base is 30: ok", "Work:x/abcdefghijklmnopqrstuvwxyz.lha", 0, 0, 0, "Work:x/abcdefghijklmnopqrstuvwxyz.lha");
    name("fixed, 27 character base is 31: refused", "Work:x/abcdefghijklmnopqrstuvwxyz1.lha", 0, 0, 0, 0);
    name("no .lha suffix", "DH0:Backups/work", 0, 0, 0, 0);
    name("suffix only", "DH0:Backups/.lha", 0, 0, 0, 0);
    name("a drawer, not a file", "DH0:Backups/", 0, 0, 0, 0);
    name("a volume", "DH0:", 0, 0, 0, 0);
    name("no volume (relative)", "work.lha", 0, 0, 0, 0);
    name("relative with a drawer", "Backups/work.lha", 0, 0, 0, 0);
    ok(snap_name(out, 20, "DH0:Backups/work.lha", 0, 0, 0) == -1, "buffer too small for a fixed name", "");
    ok(snap_name(out, 34, "DH0:Backups/work.lha", 1, 17874, 0) == -1, "buffer one too small for a dated name", "");
    ok(snap_name(out, 35, "DH0:Backups/work.lha", 1, 17874, 0) == 0, "buffer exactly big enough", "");
    ok(snap_pathok("DH0:a.lha") && snap_pathok("A:b/c.LHA") && !snap_pathok("a.lha") && !snap_pathok("DH0:a.zip") &&
       !snap_pathok("DH0:.lha") && !snap_pathok("") && !snap_pathok("DH0:"), "snap_pathok", "");
    ok(!strcmp(snap_leaf("DH0:a/b/c.lha"), "c.lha") && !strcmp(snap_leaf("DH0:c.lha"), "c.lha") &&
       !strcmp(snap_leaf("c.lha"), "c.lha") && !strcmp(snap_leaf("DH0:a/"), ""), "snap_leaf", "");

    /* the temporary and the old name sit beside the archive, in the same drawer */
    ok(snap_tmpname(out, sizeof(out), "DH0:Backups/work.lha") == 0 && !strcmp(out, "DH0:Backups/~osyncsn.lha"), "tmpname in a drawer", out);
    ok(snap_tmpname(out, sizeof(out), "DH0:work.lha") == 0 && !strcmp(out, "DH0:~osyncsn.lha"), "tmpname in a volume root", out);
    ok(snap_oldname(out, sizeof(out), "Work:a/b/c.lha") == 0 && !strcmp(out, "Work:a/b/~osyncsn.old"), "oldname", out);
    ok(snap_tmpname(out, 8, "DH0:Backups/work.lha") == -1, "tmpname buffer too small", "");

    /* is the archive inside the target: component boundaries, case, volume roots */
    inside("DF1:Backups/w.lha", "DF1:", 1);
    inside("DF1:w.lha", "DF1:", 1);
    inside("DH0:Work/x.lha", "DH0:Work", 1);
    inside("DH0:Work/x.lha", "DH0:Work/", 1);
    inside("DH0:Work/a/b/x.lha", "DH0:Work", 1);
    inside("dh0:work/Sub/x.lha", "DH0:Work", 1);
    inside("DH0:Work2/x.lha", "DH0:Work", 0);
    inside("DH0:Work.lha", "DH0:Work", 0);
    inside("DH0:Backups/x.lha", "DH0:Work", 0);
    inside("DH1:x.lha", "DH0:", 0);
    inside("DH0:Work/x.lha", "DH0:Work/Sub", 0);
    inside("DH0:Work/Sub/x.lha", "DH0:Work/Sub", 1);

    /* the command line: <lha> -r a "<archive>" #? and a newline; quotes only around the archive */
    ok(snap_cmd(out, sizeof(out), "C:LhA", "DH0:Backups/~osyncsn.lha") == 0 &&
       !strcmp(out, "C:LhA -r a \"DH0:Backups/~osyncsn.lha\" #?\n"), "command line", out);
    ok(snap_cmd(out, sizeof(out), "Work:My Tools/lha", "DH0:b/~osyncsn.lha") == 0 &&
       !strcmp(out, "\"Work:My Tools/lha\" -r a \"DH0:b/~osyncsn.lha\" #?\n"), "an LhA path with a space is quoted", out);
    ok(snap_cmd(out, sizeof(out), "C:LhA", "DH0:a\"b/~osyncsn.lha") == -1, "a quote in the archive path is refused", "");
    ok(snap_cmd(out, sizeof(out), "C:Lh\"A", "DH0:a/~osyncsn.lha") == -1, "a quote in the LhA path is refused", "");
    {
        char longp[260];
        memset(longp, 'x', 245);
        strcpy(longp + 245, ".lha");
        ok(snap_cmd(out, sizeof(out), "C:LhA", longp) == -1, "over 255 characters is refused", "");
        memset(longp, 'x', 200);
        strcpy(longp + 200, ".lha");
        ok(snap_cmd(out, sizeof(out), "C:LhA", longp) == 0 && strlen(out) <= 255, "just under 255 characters is accepted", "");
        ok(snap_cmd(out, 20, "C:LhA", "DH0:b/~osyncsn.lha") == -1, "buffer too small", "");
        /* the line is 17 characters plus the archive path including its newline: 238 is the longest path */
        memset(longp, 0x78, 234);
        strcpy(longp + 234, ".lha");
        ok(snap_cmd(out, sizeof(out), "C:LhA", longp) == 0 && strlen(out) == 255, "exactly 255 characters is accepted", "");
        memset(longp, 0x78, 235);
        strcpy(longp + 235, ".lha");
        ok(snap_cmd(out, sizeof(out), "C:LhA", longp) == -1, "256 characters is refused", "");
    }
    if (fails) {
        printf("%d of %d snapshot checks FAILED\n", fails, checks);
        return 1;
    }
    printf("PASS all %d snapshot checks\n", checks);
    return 0;
}
