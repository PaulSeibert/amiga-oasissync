/* OasisSync - the log file (SPEC section 9). Written by Paul Seibert, (c) 2026 Desert Palms Software.
 * Kept open for the daemon's life, one Write per line (no buffering: a reader sees a line at once).
 * Kickstart 1.3 (V33) calls only: there is no MODE_READWRITE, so "append" is MODE_OLDFILE + Seek to
 * the end, and the trim copies the newer half into a temporary file and renames it. */
#include <exec/types.h>
#include <dos/dos.h>
#include <proto/dos.h>
#include "util.h"
#include "dos13.h"
#include "log.h"

static BPTR lf;
static ULONG lsize;                     /* bytes in the file, kept up to date by log_line */
static char lpath[PATHMAX];
static char lbuf[512];                  /* a line with its time stamp; also the trim copy buffer */

static BOOL open_append(void)
{
    lf = Open((STRPTR)lpath, MODE_OLDFILE);
    if (lf) {
        Seek(lf, 0, OFFSET_END);
        lsize = (ULONG)Seek(lf, 0, OFFSET_CURRENT);     /* Seek returns the OLD position */
    } else {
        lf = Open((STRPTR)lpath, MODE_NEWFILE);
        lsize = 0;
    }
    return lf != 0;
}

BOOL log_open(const char *path)
{
    log_close();
    scopy(lpath, path, PATHMAX);
    return open_append();
}

/* "HH:MM:SS text" and a newline into lbuf; returns its length */
static int stamp_line(const char *text)
{
    struct DateStamp ds;
    int n;

    DateStamp(&ds);
    fmt(lbuf, "%02ld:%02ld:%02ld ", (LONG)(ds.ds_Minute / 60), (LONG)(ds.ds_Minute % 60), (LONG)(ds.ds_Tick / TICKS_PER_SECOND));
    scat(lbuf, text, sizeof(lbuf));
    n = slen(lbuf);
    if (lbuf[n - 1] != '\n') {
        if (n > (int)sizeof(lbuf) - 2)
            n = (int)sizeof(lbuf) - 2;
        lbuf[n++] = '\n';
    }
    return n;
}

void log_line(const char *text)
{
    int n;

    if (!lf)
        return;
    n = stamp_line(text);
    if (Write(lf, lbuf, n) == n)
        lsize += (ULONG)n;
}

BOOL log_once(const char *path, const char *text)
{
    BPTR f = Open((STRPTR)path, MODE_OLDFILE);
    int n;
    BOOL ok;

    if (f)
        Seek(f, 0, OFFSET_END);
    else
        f = Open((STRPTR)path, MODE_NEWFILE);
    if (!f)
        return FALSE;
    n = stamp_line(text);
    ok = Write(f, lbuf, n) == n;
    Close(f);
    return ok;
}

void log_trim(void)
{
    BPTR in, out;
    LONG n, i;
    BOOL found = FALSE;
    char tmpn[PATHMAX];

    if (!lf || lsize <= LOG_CAP)
        return;
    Close(lf);
    lf = 0;
    scopy(tmpn, lpath, PATHMAX);
    scat(tmpn, ".tmp", PATHMAX);
    in = Open((STRPTR)lpath, MODE_OLDFILE);
    out = in ? Open((STRPTR)tmpn, MODE_NEWFILE) : 0;
    if (in && out) {
        BOOL good = TRUE;
        Seek(in, (LONG)(lsize / 2), OFFSET_BEGINNING);  /* keep the newer half, from the start of a line */
        while (good && (n = Read(in, lbuf, sizeof(lbuf))) > 0) {
            i = 0;
            if (!found) {
                while (i < n && lbuf[i] != '\n')
                    i++;
                if (i < n) {
                    found = TRUE;
                    i++;
                } else
                    continue;
            }
            if (i < n && Write(out, lbuf + i, n - i) != n - i)
                good = FALSE;
        }
        Close(in);
        Close(out);
        if (good && n >= 0) {
            DeleteFile((STRPTR)lpath);
            Rename((STRPTR)tmpn, (STRPTR)lpath);
        } else
            DeleteFile((STRPTR)tmpn);
    } else {
        if (in)
            Close(in);
        if (out)
            Close(out);
    }
    if (open_append())
        log_line("-- log trimmed, the oldest half was dropped");
}

void log_close(void)
{
    if (lf)
        Close(lf);
    lf = 0;
}
