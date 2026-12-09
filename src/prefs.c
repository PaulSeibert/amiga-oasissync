/* OasisSync - the S:OasisSync.prefs parser (SPEC section 9). Plain C, no OS calls, so tests/test_prefs.c
 * runs it on the PC. Written by Paul Seibert, (c) 2026 Desert Palms Software.
 *
 * One line at a time, the text is never modified. A line is a keyword and its values; words are bare
 * or in "quotes"; `;` starts a comment (not inside quotes). A problem is reported with its line number
 * and the parse goes on with the next line, so one typo never costs the other jobs. */
#include "prefs.h"
#include "sched.h"
#include "snapname.h"

enum { TF_EOL = 1, TF_QUOTED = 2, TF_LONG = 4, TF_OPEN = 8 };

struct Ctx {
    const char *s, *e;           /* the rest of the line */
    int line;
    int n;                       /* problems so far */
    PrefsErr err;
    void *ud;
    int bad;                     /* an unterminated quote on this line: the rest of it is dropped */
};

static struct PrefJob spare;                /* a job beyond PF_MAXJOBS is parsed here and dropped */
static char kw[48], val[PF_PATH + 130];     /* a value longer than the buffer is cut and flagged TF_LONG */

static int up(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

static int ieq(const char *a, const char *b)
{
    while (*a && up((unsigned char)*a) == up((unsigned char)*b))
        a++, b++;
    return !*a && !*b;
}

static int len(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}

static void copy(char *d, const char *s, int size)
{
    int i;
    for (i = 0; i < size - 1 && s[i]; i++)
        d[i] = s[i];
    d[i] = 0;
}

static void problem(struct Ctx *c, const char *a, const char *b, const char *d)
{
    char m[120];
    int n = 0, i;
    const char *part[3];
    if (c->bad)                                 /* after an unterminated quote the rest of the line is dropped */
        return;
    part[0] = a;
    part[1] = b;
    part[2] = d;
    for (i = 0; i < 3; i++) {
        const char *s = part[i];
        int lim = i == 1 ? 24 : 119;           /* a word from the file is cut at 24 characters */
        int k;
        for (k = 0; s && s[k] && k < lim && n < 119; k++)
            m[n++] = s[k];
    }
    m[n] = 0;
    c->n++;
    c->err(c->line, m, c->ud);
}

/* the next word of the line into out; flags as TF_... */
static int token(struct Ctx *c, char *out, int size)
{
    const char *s = c->s;
    int n = 0, fl = 0;
    out[0] = 0;
    while (s < c->e && (*s == ' ' || *s == '\t' || *s == '\r'))
        s++;
    if (c->bad || s >= c->e || *s == ';') {
        c->s = c->e;
        return TF_EOL;
    }
    if (*s == '"') {
        fl = TF_QUOTED;
        s++;
        while (s < c->e && *s != '"') {
            if (n < size - 1)
                out[n++] = *s;
            else
                fl |= TF_LONG;
            s++;
        }
        if (s < c->e)
            s++;
        else
            fl |= TF_OPEN;
    } else {
        while (s < c->e && *s != ' ' && *s != '\t' && *s != '\r' && *s != ';') {
            if (n < size - 1)
                out[n++] = *s;
            else
                fl |= TF_LONG;
            s++;
        }
    }
    out[n] = 0;
    c->s = s;
    if (fl & TF_OPEN) {
        problem(c, "missing closing quote", 0, 0);
        c->bad = 1;
        return TF_EOL;
    }
    return fl;
}

/* an unsigned decimal number no larger than max */
static int number(const char *s, unsigned long max, unsigned long *v)
{
    unsigned long n = 0;
    if (!*s)
        return 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9')
            return 0;
        n = n * 10 + (unsigned long)(*s - '0');
        if (n > max)
            return 0;
    }
    *v = n;
    return 1;
}

/* a signed decimal number lo..hi */
static int snumber(const char *s, long lo, long hi, long *v)
{
    int neg = 0;
    unsigned long n;
    if (*s == '-')
        neg = 1, s++;
    else if (*s == '+')
        s++;
    if (!number(s, 100000UL, &n))
        return 0;
    if (neg && (long)n > -lo)
        return 0;
    if (!neg && (long)n > hi)
        return 0;
    *v = neg ? -(long)n : (long)n;
    return 1;
}

void prefs_defaults(struct Prefs *p)
{
    char *z = (char *)p;
    unsigned long i;
    for (i = 0; i < sizeof(*p); i++)
        z[i] = 0;
    copy(p->log, "RAM:OasisSync.log", PF_PATH);
    p->buffer_kb = 32;
    p->tolerance = 2;
    p->priority = -5;
}

/* a path or a name from the next word: 0 = missing (reported), 1 = ok, -1 = too long (reported) */
static int path_word(struct Ctx *c, const char *what, char *dst, int size)
{
    int fl = token(c, val, sizeof(val));
    if (fl & TF_EOL) {
        problem(c, what, " needs a value", 0);
        return 0;
    }
    if ((fl & TF_LONG) || len(val) >= size) {
        problem(c, what, " is too long", 0);
        return -1;
    }
    copy(dst, val, size);
    return 1;
}

static void job_line(struct Ctx *c, struct Prefs *p, int *cur_ok)
{
    struct PrefJob *j;
    int fl, i, bad = 0;

    *cur_ok = 0;
    fl = token(c, val, sizeof(val));
    if (fl & TF_EOL) {
        problem(c, "JOB needs a name", 0, 0);
        return;
    }
    if ((fl & TF_LONG) || len(val) >= PF_NAME) {
        problem(c, "JOB name too long (max 31 characters)", 0, 0);
        bad = 1;
    }
    if (p->njobs >= PF_MAXJOBS) {
        problem(c, "too many jobs (max 8), this one is ignored", 0, 0);
        bad = 1;
    }
    for (i = 0; i < p->njobs && !bad; i++)
        if (ieq(p->job[i].name, val)) {
            problem(c, "job name used twice: ", val, ", the second is ignored");
            bad = 1;
        }
    j = p->njobs < PF_MAXJOBS ? &p->job[p->njobs] : &spare;
    {
        char *z = (char *)j;
        unsigned long k;
        for (k = 0; k < sizeof(*j); k++)
            z[k] = 0;
    }
    if (!bad)
        copy(j->name, val, PF_NAME);
    j->maxprune = 10;
    j->line = c->line;
    for (;;) {
        fl = token(c, kw, sizeof(kw));
        if (fl & TF_EOL)
            break;
        if (ieq(kw, "SOURCE")) {
            if (path_word(c, "SOURCE", j->src, PF_PATH) < 0)
                bad = 1;
        } else if (ieq(kw, "TARGET")) {
            if (path_word(c, "TARGET", j->dst, PF_PATH) < 0)
                bad = 1;
        } else if (ieq(kw, "EVERY")) {
            unsigned long n = 0;
            fl = token(c, val, sizeof(val));
            if ((fl & TF_EOL) || !number(val, SCHED_EVERY_MAX, &n) || !sched_every_ok(n)) {
                problem(c, "EVERY needs a number of minutes (0 to 100000)", 0, 0);
                j->every = 0;
            } else
                j->every = n;
        } else if (ieq(kw, "PRUNE")) {
            j->prune = 1;
        } else if (ieq(kw, "MAXPRUNE")) {
            unsigned long n = 0;
            fl = token(c, val, sizeof(val));
            if ((fl & TF_EOL) || !number(val, 100, &n))
                problem(c, "MAXPRUNE needs a percent (0 to 100)", 0, 0);
            else
                j->maxprune = n;
        } else
            problem(c, "unknown word on the JOB line: ", kw, ", ignored");
    }
    if (bad)
        return;
    if (!j->src[0]) {
        problem(c, "JOB has no SOURCE, ignored", 0, 0);
        return;
    }
    if (!j->dst[0]) {
        problem(c, "JOB has no TARGET, ignored", 0, 0);
        return;
    }
    j->excl0 = p->nexcl;
    p->njobs++;
    *cur_ok = 1;
}

/* SNAPSHOT "archive.lha" [DATED]: belongs to the JOB above it (SPEC 10) */
static void snap_line(struct Ctx *c, struct Prefs *p, int cur_ok)
{
    struct PrefJob *j;
    char path[PF_PATH], t[PF_PATH + 16];
    int fl, dated = 0, good = 1, haspath;

    path[0] = 0;
    haspath = path_word(c, "SNAPSHOT", path, PF_PATH);          /* reports a missing or too long path */
    for (;;) {                                                  /* DATED, then nothing may follow */
        fl = token(c, val, sizeof(val));
        if (fl & TF_EOL)
            break;
        if (ieq(val, "DATED") && !dated)
            dated = 1;
        else {
            problem(c, "unexpected text after the value: ", val, ", ignored");
            break;
        }
    }
    if (!cur_ok) {
        problem(c, "SNAPSHOT needs a JOB above it", 0, 0);
        return;
    }
    if (haspath <= 0)
        return;
    j = &p->job[p->njobs - 1];
    if (j->snap[0]) {
        problem(c, "this job already has a SNAPSHOT, this one is ignored", 0, 0);
        return;
    }
    if (!snap_pathok(path)) {
        int k, colon = 0;
        for (k = 0; path[k]; k++)
            if (path[k] == ':')
                colon = 1;
        problem(c, colon ? "SNAPSHOT must name a file ending in .lha (at most 30 characters)"
                         : "SNAPSHOT needs a full path with a volume name, e.g. DH0:Backups/work.lha", 0, 0);
        good = 0;
    } else if (dated && snap_name(t, sizeof(t), path, 1, 0, 0) < 0) {
        problem(c, "SNAPSHOT DATED: the dated name would pass 30 characters, use a shorter name", 0, 0);
        good = 0;
    } else if (snap_inside(path, j->dst)) {
        problem(c, "SNAPSHOT archive is inside the job's TARGET, ignored", 0, 0);
        good = 0;
    }
    if (good) {
        copy(j->snap, path, PF_PATH);
        j->snap_dated = dated;
    }
}

static void one_line(struct Ctx *c, struct Prefs *p, int *cur_ok)
{
    int fl = token(c, kw, sizeof(kw));
    unsigned long n;
    long sn;

    if (fl & TF_EOL)
        return;
    if (ieq(kw, "JOB")) {
        job_line(c, p, cur_ok);
        return;
    }
    if (ieq(kw, "EXCLUDE")) {
        fl = token(c, val, sizeof(val));
        if (!*cur_ok)
            problem(c, "EXCLUDE needs a JOB above it", 0, 0);
        else if (fl & TF_EOL)
            problem(c, "EXCLUDE needs a pattern", 0, 0);
        else if ((fl & TF_LONG) || len(val) >= PF_PAT)
            problem(c, "EXCLUDE pattern too long (max 39 characters)", 0, 0);
        else if (p->nexcl >= PF_MAXEXCL)
            problem(c, "too many EXCLUDE lines (max 16), this one is ignored", 0, 0);
        else {
            copy(p->excl[p->nexcl++], val, PF_PAT);
            p->job[p->njobs - 1].nexcl++;
        }
        return;
    }
    if (ieq(kw, "LOG")) {
        char t[PF_PATH];
        t[0] = 0;
        if (path_word(c, "LOG path", t, PF_PATH) > 0)
            copy(p->log, t, PF_PATH);
    } else if (ieq(kw, "BUFFER")) {
        fl = token(c, val, sizeof(val));
        if ((fl & TF_EOL) || !number(val, 64, &n) || n < 4)
            problem(c, "BUFFER needs a size in KB, 4 to 64", 0, 0);
        else
            p->buffer_kb = n;
    } else if (ieq(kw, "TOLERANCE")) {
        fl = token(c, val, sizeof(val));
        if ((fl & TF_EOL) || !number(val, 100000UL, &n))
            problem(c, "TOLERANCE needs a number of seconds (0 to 100000)", 0, 0);
        else
            p->tolerance = (long)n;
    } else if (ieq(kw, "PRIORITY")) {
        fl = token(c, val, sizeof(val));
        if ((fl & TF_EOL) || !snumber(val, -10, 0, &sn))
            problem(c, "PRIORITY needs a number from -10 to 0", 0, 0);
        else
            p->priority = (int)sn;
    } else if (ieq(kw, "LHA")) {
        char t[PF_PATH];
        t[0] = 0;
        if (path_word(c, "LHA path", t, PF_PATH) > 0)
            copy(p->lha, t, PF_PATH);
    } else if (ieq(kw, "SNAPSHOT")) {
        snap_line(c, p, *cur_ok);
        return;
    } else {
        problem(c, "unknown keyword ", kw, ", ignored");
        return;
    }
    fl = token(c, val, sizeof(val));            /* nothing may follow the value */
    if (!(fl & TF_EOL))
        problem(c, "unexpected text after the value: ", val, ", ignored");
}

int prefs_parse(const char *text, unsigned long length, struct Prefs *p, PrefsErr err, void *ud)
{
    struct Ctx c;
    const char *s = text, *end = text + length;
    int cur_ok = 0;

    c.n = 0;
    c.err = err;
    c.ud = ud;
    c.line = 0;
    while (s < end) {
        const char *e = s;
        while (e < end && *e != '\n')
            e++;
        c.line++;
        c.s = s;
        c.e = e;
        c.bad = 0;
        if (e - s > PF_LINEMAX)
            problem(&c, "line too long (max 400 characters), ignored", 0, 0);
        else
            one_line(&c, p, &cur_ok);
        s = e < end ? e + 1 : e;
    }
    return c.n;
}
