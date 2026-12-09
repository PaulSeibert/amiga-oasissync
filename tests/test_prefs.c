/* Host test: the S:OasisSync.prefs parser (SPEC section 9, T15). Table driven: every case gives the
 * text, the problems it must report (line numbers and a word of the message) and the result.
 * The expectations are written from the SPEC, not read from prefs.c.
 * Compile: gcc -Isrc tests/test_prefs.c src/prefs.c */
#include <stdio.h>
#include <string.h>
#include "prefs.h"

static int fails, checks;
static char got[16][120];
static int gline[16], ngot;

static void errcb(int line, const char *msg, void *ud)
{
    (void)ud;
    if (ngot < 16) {
        gline[ngot] = line;
        strncpy(got[ngot], msg, 119);
        got[ngot][119] = 0;
    }
    ngot++;
}

static struct Prefs P;

static void ok(int cond, const char *what, const char *detail)
{
    checks++;
    if (!cond) {
        printf("FAIL %s%s%s\n", what, detail[0] ? " -- " : "", detail);
        fails++;
    }
}

/* parse text; expect `nprob` problems; problem i must be on line wl[i] and its message contain wm[i] */
static int run(const char *name, const char *text, int nprob, const int *wl, const char *const *wm)
{
    int n, i;
    char d[300];
    ngot = 0;
    prefs_defaults(&P);
    n = prefs_parse(text, (unsigned long)strlen(text), &P, errcb, 0);
    sprintf(d, "returned %d, callback %d", n, ngot);
    ok(n == nprob && ngot == nprob, name, d);
    for (i = 0; i < nprob && i < ngot; i++) {
        sprintf(d, "problem %d: line %d \"%s\", want line %d containing \"%s\"", i, gline[i], got[i], wl[i], wm[i]);
        ok(gline[i] == wl[i] && strstr(got[i], wm[i]) != 0, name, d);
    }
    return n;
}

#define NOPROB 0, 0, 0

int main(int argc, char **argv)
{
    static char big[20000];
    int i;

    /* the example of SPEC section 9 parses without a problem and gives its values */
    {
        static const char ex[] =
            "; one job per JOB line\n"
            "JOB \"Games\" SOURCE \"DH0:Games\" TARGET \"USB0:Games\" EVERY 30\n"
            "EXCLUDE #?.tmp\n"
            "EXCLUDE #?.bak\n"
            "JOB \"Work\" SOURCE \"DH0:Work\" TARGET \"DF1:\" EVERY 120 PRUNE MAXPRUNE 5\n"
            "LOG \"RAM:OasisSync.log\"\n"
            "BUFFER 32\nTOLERANCE 2\nPRIORITY -5\n";
        run("spec example parses clean", ex, NOPROB);
        ok(P.njobs == 2, "example: two jobs", "");
        ok(!strcmp(P.job[0].name, "Games") && !strcmp(P.job[0].src, "DH0:Games") && !strcmp(P.job[0].dst, "USB0:Games"),
           "example: job 1 name, source, target", "");
        ok(P.job[0].every == 30 && !P.job[0].prune, "example: job 1 EVERY 30, no prune", "");
        ok(P.job[0].nexcl == 2 && P.job[0].excl0 == 0 && !strcmp(P.excl[0], "#?.tmp") && !strcmp(P.excl[1], "#?.bak"),
           "example: the two EXCLUDE lines belong to job 1", "");
        ok(P.job[1].every == 120 && P.job[1].prune == 1 && P.job[1].maxprune == 5 && P.job[1].nexcl == 0,
           "example: job 2 EVERY 120 PRUNE MAXPRUNE 5, no excludes", "");
        ok(!strcmp(P.log, "RAM:OasisSync.log") && P.buffer_kb == 32 && P.tolerance == 2 && P.priority == -5,
           "example: LOG BUFFER TOLERANCE PRIORITY", "");
    }
    /* the shipped example file (examples/OasisSync.prefs, given as the first argument) is clean */
    if (argc > 1) {
        static char file[8000];
        FILE *f = fopen(argv[1], "rb");
        size_t n = f ? fread(file, 1, sizeof(file) - 1, f) : 0;
        if (f)
            fclose(f);
        file[n] = 0;
        run("examples/OasisSync.prefs parses without a problem", file, NOPROB);
        ok(n > 0 && P.njobs == 2, "the example file has its two jobs", "");
        {   /* the commented SNAPSHOT and LHA lines of the example work when the user takes the ";" away */
            char *q;
            while ((q = strstr(file, "; SNAPSHOT")) || (q = strstr(file, "; LHA")))
                q[0] = ' ';
            run("examples/OasisSync.prefs with SNAPSHOT and LHA switched on", file, NOPROB);
            ok(P.njobs == 2 && !strcmp(P.job[1].snap, "DH0:Backups/work.lha") && P.job[1].snap_dated == 1 && !P.job[0].snap[0] &&
               !strcmp(P.lha, "DH0:C/LhA"), "the example's snapshot belongs to Work, is DATED, and LHA is set", "");
        }
    }
    /* defaults of an empty file */
    run("empty file", "", NOPROB);
    ok(P.njobs == 0 && P.buffer_kb == 32 && P.tolerance == 2 && P.priority == -5 && !strcmp(P.log, "RAM:OasisSync.log"),
       "defaults: no jobs, buffer 32, tolerance 2, priority -5, log RAM:OasisSync.log", "");
    /* comments, blank lines, CR LF, lower case, tabs, bare words */
    run("PRUNE on a line of its own is not a keyword there",
        "; only a comment\r\n\r\n  \tjob  Work\tsource  DH0:Work   target RAM:w every 5 ; trailing comment\r\n  prune\r\n", 1,
        (int[]){ 4 }, (const char *[]){ "prune" });
    ok(P.njobs == 1 && P.job[0].every == 5 && !P.job[0].prune && !strcmp(P.job[0].name, "Work"),
       "CRLF, tabs, bare words, trailing comment: the job is read", "");
    run("lower case job line",
        "job Work source DH0:Work target RAM:w every 5 prune maxprune 3 ; note\n", NOPROB);
    ok(P.njobs == 1 && P.job[0].every == 5 && P.job[0].prune && P.job[0].maxprune == 3 && !strcmp(P.job[0].name, "Work"),
       "keywords are case-insensitive", "");
    run("a semicolon inside quotes is not a comment", "JOB \"a;b\" SOURCE \"x:y;z\" TARGET \"p:q\"\n", NOPROB);
    ok(!strcmp(P.job[0].name, "a;b") && !strcmp(P.job[0].src, "x:y;z"), "quoted strings keep the semicolon", "");
    run("no final newline", "JOB W SOURCE a: TARGET b:", NOPROB);
    ok(P.njobs == 1 && P.job[0].every == 0 && !P.job[0].prune && P.job[0].maxprune == 10,
       "EVERY absent = on request only (0), PRUNE off, MAXPRUNE default 10", "");
    /* the problems of T15: line numbers, defaults used, the rest still parsed */
    run("unknown keyword reported with its line number and ignored",
        "BUFFER 16\nFROBNICATE 7\nJOB W SOURCE a: TARGET b:\n", 1, (int[]){ 2 }, (const char *[]){ "FROBNICATE" });
    ok(P.njobs == 1 && P.buffer_kb == 16, "after an unknown keyword the rest of the file is still used", "");
    run("unknown keyword on a JOB line",
        "JOB W SOURCE a: TARGET b: EVERY 5 WHENEVER\nJOB X SOURCE c: TARGET d:\n", 1, (int[]){ 1 }, (const char *[]){ "WHENEVER" });
    ok(P.njobs == 2 && P.job[0].every == 5, "an unknown word on a JOB line does not throw the job away", "");
    run("JOB without SOURCE", "JOB W TARGET b:\n", 1, (int[]){ 1 }, (const char *[]){ "SOURCE" });
    ok(P.njobs == 0, "a JOB without SOURCE is dropped", "");
    run("JOB without TARGET", "JOB W SOURCE a:\n", 1, (int[]){ 1 }, (const char *[]){ "TARGET" });
    run("JOB without a name", "JOB\n", 1, (int[]){ 1 }, (const char *[]){ "name" });
    run("EVERY not a number", "JOB W SOURCE a: TARGET b: EVERY soon\n", 1, (int[]){ 1 }, (const char *[]){ "EVERY" });
    ok(P.njobs == 1 && P.job[0].every == 0, "a bad EVERY leaves the job on request only", "");
    run("EVERY negative", "JOB W SOURCE a: TARGET b: EVERY -3\n", 1, (int[]){ 1 }, (const char *[]){ "EVERY" });
    run("EVERY without a value", "JOB W SOURCE a: TARGET b: EVERY\n", 1, (int[]){ 1 }, (const char *[]){ "EVERY" });
    run("EVERY too large", "JOB W SOURCE a: TARGET b: EVERY 99999999999\n", 1, (int[]){ 1 }, (const char *[]){ "EVERY" });
    run("MAXPRUNE over 100", "JOB W SOURCE a: TARGET b: PRUNE MAXPRUNE 101\n", 1, (int[]){ 1 }, (const char *[]){ "MAXPRUNE" });
    ok(P.job[0].maxprune == 10 && P.job[0].prune, "a bad MAXPRUNE keeps the default 10", "");
    run("MAXPRUNE without PRUNE is allowed", "JOB W SOURCE a: TARGET b: MAXPRUNE 3\n", NOPROB);
    run("unterminated quote", "JOB W SOURCE \"a: TARGET b:\n", 1, (int[]){ 1 }, (const char *[]){ "quote" });
    run("the next line is still read after an unterminated quote", "LOG \"x\nBUFFER 8\n", 1, (int[]){ 1 }, (const char *[]){ "quote" });
    ok(P.buffer_kb == 8, "next line parsed after the bad line", "");
    run("EXCLUDE before any JOB", "EXCLUDE #?.tmp\n", 1, (int[]){ 1 }, (const char *[]){ "EXCLUDE" });
    run("EXCLUDE without a pattern", "JOB W SOURCE a: TARGET b:\nEXCLUDE\n", 1, (int[]){ 2 }, (const char *[]){ "EXCLUDE" });
    run("duplicate job name", "JOB W SOURCE a: TARGET b:\nJOB w SOURCE c: TARGET d:\n", 1, (int[]){ 2 }, (const char *[]){ "twice" });
    ok(P.njobs == 1 && !strcmp(P.job[0].src, "a:"), "the first job of a name wins", "");
    run("BUFFER out of range", "BUFFER 1\nBUFFER 65\nBUFFER x\n", 3, (int[]){ 1, 2, 3 }, (const char *[]){ "BUFFER", "BUFFER", "BUFFER" });
    ok(P.buffer_kb == 32, "a bad BUFFER keeps the default 32", "");
    run("BUFFER limits 4 and 64 are fine", "BUFFER 4\nBUFFER 64\n", NOPROB);
    ok(P.buffer_kb == 64, "BUFFER 64", "");
    run("PRIORITY out of range", "PRIORITY 1\nPRIORITY -11\nPRIORITY x\n", 3, (int[]){ 1, 2, 3 }, (const char *[]){ "PRIORITY", "PRIORITY", "PRIORITY" });
    ok(P.priority == -5, "a bad PRIORITY keeps the default -5", "");
    run("PRIORITY limits 0 and -10", "PRIORITY 0\nPRIORITY -10\n", NOPROB);
    ok(P.priority == -10, "PRIORITY -10", "");
    run("TOLERANCE", "TOLERANCE 0\nTOLERANCE 3\nTOLERANCE x\nTOLERANCE -1\n", 2, (int[]){ 3, 4 }, (const char *[]){ "TOLERANCE", "TOLERANCE" });
    ok(P.tolerance == 3, "TOLERANCE 3", "");
    /* SNAPSHOT (SPEC 10): belongs to the JOB above it, like EXCLUDE; LHA names the program */
    run("SNAPSHOT of a job", "JOB W SOURCE a: TARGET b:\nSNAPSHOT \"DH0:Backups/w.lha\"\n", NOPROB);
    ok(!strcmp(P.job[0].snap, "DH0:Backups/w.lha") && P.job[0].snap_dated == 0, "SNAPSHOT: archive path kept, not dated", "");
    run("SNAPSHOT DATED", "JOB W SOURCE a: TARGET b:\nsnapshot DH0:Backups/w.lha dated\n", NOPROB);
    ok(!strcmp(P.job[0].snap, "DH0:Backups/w.lha") && P.job[0].snap_dated == 1, "SNAPSHOT ... DATED sets the flag (any case)", "");
    run("SNAPSHOT belongs to the job above it",
        "JOB A SOURCE a: TARGET b:\nJOB B SOURCE c: TARGET d:\nSNAPSHOT DH0:x/b.lha\nJOB C SOURCE e: TARGET f:\n", NOPROB);
    ok(!P.job[0].snap[0] && !strcmp(P.job[1].snap, "DH0:x/b.lha") && !P.job[2].snap[0], "SNAPSHOT: only job B has one", "");
    run("SNAPSHOT with no job above it", "SNAPSHOT \"DH0:b.lha\"\n", 1, (int[]){ 1 }, (const char *[]){ "JOB above" });
    run("SNAPSHOT after a dropped job", "JOB A SOURCE a:\nSNAPSHOT DH0:b.lha\n", 2, (int[]){ 1, 2 }, (const char *[]){ "TARGET", "JOB above" });
    run("SNAPSHOT without a path", "JOB W SOURCE a: TARGET b:\nSNAPSHOT\n", 1, (int[]){ 2 }, (const char *[]){ "SNAPSHOT" });
    run("SNAPSHOT needs a full path", "JOB W SOURCE a: TARGET b:\nSNAPSHOT w.lha\n", 1, (int[]){ 2 }, (const char *[]){ "volume" });
    ok(!P.job[0].snap[0], "a refused SNAPSHOT is not kept", "");
    run("SNAPSHOT needs .lha", "JOB W SOURCE a: TARGET b:\nSNAPSHOT DH0:w.zip\n", 1, (int[]){ 2 }, (const char *[]){ ".lha" });
    run("SNAPSHOT DATED with a name too long for 30 characters",
        "JOB W SOURCE a: TARGET b:\nSNAPSHOT DH0:abcdefghijklm.lha DATED\n", 1, (int[]){ 2 }, (const char *[]){ "30" });
    run("the same name is fine without DATED", "JOB W SOURCE a: TARGET b:\nSNAPSHOT DH0:abcdefghijklm.lha\n", NOPROB);
    run("SNAPSHOT inside the TARGET", "JOB W SOURCE a: TARGET DH0:Work\nSNAPSHOT DH0:Work/x.lha\n", 1, (int[]){ 2 }, (const char *[]){ "inside" });
    ok(!P.job[0].snap[0], "an archive inside the target is not kept", "");
    run("SNAPSHOT next to the TARGET is fine", "JOB W SOURCE a: TARGET DH0:Work\nSNAPSHOT DH0:Work2/x.lha\n", NOPROB);
    run("SNAPSHOT with an unknown word", "JOB W SOURCE a: TARGET b:\nSNAPSHOT DH0:b.lha WEEKLY\n", 1, (int[]){ 2 }, (const char *[]){ "WEEKLY" });
    ok(!strcmp(P.job[0].snap, "DH0:b.lha"), "the archive stays when only a later word is wrong", "");
    run("two SNAPSHOT lines for one job", "JOB W SOURCE a: TARGET b:\nSNAPSHOT DH0:one.lha\nSNAPSHOT DH0:two.lha\n", 1, (int[]){ 3 },
        (const char *[]){ "already" });
    ok(!strcmp(P.job[0].snap, "DH0:one.lha"), "the first SNAPSHOT stays", "");
    run("LHA names the program", "LHA \"Work:Tools/LhA\"\n", NOPROB);
    ok(!strcmp(P.lha, "Work:Tools/LhA"), "LHA path kept", "");
    run("LHA without a path", "LHA\n", 1, (int[]){ 1 }, (const char *[]){ "LHA" });
    run("defaults: no LHA, no SNAPSHOT", "JOB W SOURCE a: TARGET b:\n", NOPROB);
    ok(!P.lha[0] && !P.job[0].snap[0] && P.job[0].snap_dated == 0, "defaults: LHA empty (C:LhA is used), no snapshot", "");
    /* the example of SPEC section 10: the SNAPSHOT line below the globals belongs to the last job */
    run("SPEC 9 example with its SNAPSHOT line",
        "JOB \"Games\" SOURCE \"DH0:Games\" TARGET \"USB0:Games\" EVERY 30\nJOB \"Work\" SOURCE \"DH0:Work\" TARGET \"DF1:\" EVERY 120 PRUNE MAXPRUNE 5\n"
        "LOG \"RAM:OasisSync.log\"\nBUFFER 32\nSNAPSHOT \"DH0:Backups/work.lha\"        ; optional, see section 10\n", NOPROB);
    ok(!P.job[0].snap[0] && !strcmp(P.job[1].snap, "DH0:Backups/work.lha"), "the SNAPSHOT of the example belongs to Work", "");
    run("LOG without a path", "LOG\n", 1, (int[]){ 1 }, (const char *[]){ "LOG" });
    /* limits */
    {
        char t[700], p[300];
        memset(p, 'x', 200);
        p[200] = 0;
        sprintf(t, "JOB W SOURCE %s TARGET b:\n", p);
        run("path longer than the limit", t, 1, (int[]){ 1 }, (const char *[]){ "long" });
        ok(P.njobs == 0, "a job with a too long path is dropped", "");
        sprintf(t, "JOB %s SOURCE a: TARGET b:\n", p);
        run("name longer than the limit", t, 1, (int[]){ 1 }, (const char *[]){ "long" });
    }
    {
        char t[1200];
        int k, n = 0;
        t[0] = 0;
        for (k = 0; k < PF_MAXJOBS + 2; k++)
            n += sprintf(t + n, "JOB j%d SOURCE a%d: TARGET b%d:\n", k, k, k);
        run("more jobs than the limit", t, 2, (int[]){ PF_MAXJOBS + 1, PF_MAXJOBS + 2 }, (const char *[]){ "too many", "too many" });
        ok(P.njobs == PF_MAXJOBS, "the first PF_MAXJOBS jobs are kept", "");
    }
    {
        char t[2000];
        int k, n = 0;
        n += sprintf(t, "JOB W SOURCE a: TARGET b:\n");
        for (k = 0; k < PF_MAXEXCL + 1; k++)
            n += sprintf(t + n, "EXCLUDE p%d\n", k);
        run("more EXCLUDE lines than the limit", t, 1, (int[]){ PF_MAXEXCL + 2 }, (const char *[]){ "EXCLUDE" });
        ok(P.job[0].nexcl == PF_MAXEXCL, "PF_MAXEXCL patterns kept", "");
    }
    memset(big, 'a', sizeof(big) - 1);
    big[sizeof(big) - 1] = 0;
    big[0] = ';';
    big[10000] = '\n';
    big[10001] = 0;
    run("a line longer than the limit is reported and skipped", big, 1, (int[]){ 1 }, (const char *[]){ "long" });
    /* EXCLUDE lines belong to the job above them, in order */
    run("excludes per job",
        "JOB A SOURCE a: TARGET b:\nEXCLUDE x1\nEXCLUDE x2\nJOB B SOURCE c: TARGET d:\nJOB C SOURCE e: TARGET f:\nEXCLUDE y1\n", NOPROB);
    ok(P.job[0].excl0 == 0 && P.job[0].nexcl == 2 && P.job[1].nexcl == 0 && P.job[2].excl0 == 2 && P.job[2].nexcl == 1 &&
       !strcmp(P.excl[2], "y1"), "EXCLUDE lines apply to the job above them", "");
    /* a dropped job does not take the EXCLUDE lines below it */
    run("EXCLUDE after a dropped job", "JOB A SOURCE a:\nEXCLUDE x1\n", 2, (int[]){ 1, 2 }, (const char *[]){ "TARGET", "EXCLUDE" });
    /* the parser never crashes on odd input */
    for (i = 0; i < 256; i++) {
        char t[8];
        t[0] = (char)i; t[1] = 'J'; t[2] = (char)(255 - i); t[3] = '"'; t[4] = 0;
        ngot = 0;
        prefs_defaults(&P);
        prefs_parse(t, 4, &P, errcb, 0);
    }
    ok(1, "256 odd inputs parsed", "");
    if (fails) {
        printf("%d of %d prefs checks FAILED\n", fails, checks);
        return 1;
    }
    printf("PASS all %d prefs checks\n", checks);
    return 0;
}
