/* OasisSync - the pure part of the LhA snapshot (SPEC section 10). Plain C, no OS calls, so
 * tests/test_snap.c runs it on the PC. Written by Paul Seibert, (c) 2026 Desert Palms Software. */
#include "snapname.h"

static int len(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}

static int low(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* append s to out at *k; 0 when it fits (with the NUL) */
static int put(char *out, int size, int *k, const char *s, int n)
{
    int i;
    if (*k + n >= size)
        return -1;
    for (i = 0; i < n; i++)
        out[(*k)++] = s[i];
    out[*k] = 0;
    return 0;
}

static int leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

void snap_civil(unsigned long days, int *year, int *month, int *day)
{
    static const unsigned char mdays[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int y = 1978, m = 0;
    unsigned long n;

    for (;;) {
        n = leap(y) ? 366UL : 365UL;
        if (days < n)
            break;
        days -= n;
        y++;
    }
    for (;;) {
        n = (unsigned long)mdays[m] + (m == 1 && leap(y) ? 1 : 0);
        if (days < n)
            break;
        days -= n;
        m++;
    }
    *year = y;
    *month = m + 1;
    *day = (int)days + 1;
}

const char *snap_leaf(const char *path)
{
    const char *l = path, *p;
    for (p = path; *p; p++)
        if (*p == '/' || *p == ':')
            l = p + 1;
    return l;
}

int snap_pathok(const char *path)
{
    const char *leaf = snap_leaf(path), *p;
    int n = len(leaf), colon = 0;

    for (p = path; *p; p++)
        if (*p == ':')
            colon = 1;
    if (!colon || n <= 4 || n > SNAP_LEAFMAX)
        return 0;
    return low(leaf[n - 4]) == '.' && low(leaf[n - 3]) == 'l' && low(leaf[n - 2]) == 'h' && low(leaf[n - 1]) == 'a';
}

static void num(char *d, int v, int digits)
{
    while (digits--) {
        d[digits] = (char)('0' + v % 10);
        v /= 10;
    }
}

int snap_name(char *out, int size, const char *path, int dated, unsigned long days, int minute)
{
    int n = len(path), k = 0;
    char stamp[16];
    int y, m, d;

    if (size < 1)
        return -1;
    out[0] = 0;
    if (!snap_pathok(path))
        return -1;
    if (!dated)
        return put(out, size, &k, path, n);
    if (len(snap_leaf(path)) + 14 > SNAP_LEAFMAX || minute < 0 || minute > 1439)
        return -1;
    snap_civil(days, &y, &m, &d);
    stamp[0] = '-';
    num(stamp + 1, y, 4);
    num(stamp + 5, m, 2);
    num(stamp + 7, d, 2);
    stamp[9] = '-';
    num(stamp + 10, minute / 60, 2);
    num(stamp + 12, minute % 60, 2);
    if (put(out, size, &k, path, n - 4) || put(out, size, &k, stamp, 14) || put(out, size, &k, path + n - 4, 4)) {
        out[0] = 0;
        return -1;
    }
    return 0;
}

static int beside(char *out, int size, const char *path, const char *leaf)
{
    int k = 0, n = (int)(snap_leaf(path) - path);
    out[0] = 0;
    if (size < 1 || put(out, size, &k, path, n) || put(out, size, &k, leaf, len(leaf))) {
        out[0] = 0;
        return -1;
    }
    return 0;
}

int snap_tmpname(char *out, int size, const char *path)
{
    return beside(out, size, path, "~osyncsn.lha");
}

int snap_oldname(char *out, int size, const char *path)
{
    return beside(out, size, path, "~osyncsn.old");
}

/* the length of the drawer part of a path, without a trailing '/': "DH0:Work/" -> 8, "DH0:" -> 4 */
static int prefix_len(const char *t)
{
    int n = len(t);
    if (n > 0 && t[n - 1] == '/')
        n--;
    return n;
}

int snap_inside(const char *archive, const char *target)
{
    int n = prefix_len(target), i;

    if (n == 0)
        return 0;
    for (i = 0; i < n; i++)
        if (!archive[i] || low((unsigned char)archive[i]) != low((unsigned char)target[i]))
            return 0;
    if (target[n - 1] == ':')                    /* a volume root: everything on that volume */
        return 1;
    return archive[n] == '/';                    /* "DH0:Work2" and "DH0:Work.lha" are not below "DH0:Work" */
}

static int quoted_ok(const char *s)
{
    for (; *s; s++)
        if (*s == '"' || *s == '\n')
            return 0;
    return 1;
}

int snap_cmd(char *out, int size, const char *lha, const char *archive)
{
    int k = 0, sp = 0;
    const char *p;

    out[0] = 0;
    if (size < 1 || !quoted_ok(lha) || !quoted_ok(archive))
        return -1;
    for (p = lha; *p; p++)
        if (*p == ' ')
            sp = 1;
    if ((sp && put(out, size, &k, "\"", 1)) || put(out, size, &k, lha, len(lha)) || (sp && put(out, size, &k, "\"", 1)) ||
        put(out, size, &k, " -r a \"", 7) || put(out, size, &k, archive, len(archive)) || put(out, size, &k, "\" #?\n", 5) ||
        k > SNAP_CMDMAX) {
        out[0] = 0;
        return -1;
    }
    return 0;
}
