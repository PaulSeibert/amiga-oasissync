/* OasisSync - safe copy and replace. Written by Paul Seibert, (c) 2026 Desert Palms Software.
 * Pattern from Oasis ops.c (copy, date packet, metadata); the temp-name and rename rules are
 * SPEC sections 4.3 to 4.5. Only Kickstart 1.3 (V33) calls. */
#include <exec/memory.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "dos13.h"
#include "copy.h"

ULONG os_memlow = 0xFFFFFFFFUL;
ULONG os_abortafter, os_blocks;

BOOL (*os_pollhook)(void);

BOOL os_aborted(void)
{
    struct Task *me = FindTask(NULL);
    if (me->tc_SigRecvd & SIGBREAKF_CTRL_C)
        return TRUE;
    return os_pollhook && os_pollhook();
}

BOOL os_exists(const char *path)
{
    BPTR l = Lock((STRPTR)path, SHARED_LOCK);
    if (l)
        UnLock(l);
    return l != 0;
}

void os_force_delete(const char *path)
{
    SetProtection((STRPTR)path, 0);          /* clears the delete and write protection bits */
    DeleteFile((STRPTR)path);
}

LONG os_copy_to_temp(const char *src, const char *tmp, const struct FileInfoBlock *fib, UBYTE *buf,
                     ULONG bufsize, struct FileInfoBlock *tfib, ULONG *bytes)
{
    BPTR in, out, l;
    LONG n, err = 0;
    ULONG total = 0;

    *bytes = 0;
    if (!(in = Open((STRPTR)src, MODE_OLDFILE)))        /* source: opened for reading, never written */
        return IoErr() ? IoErr() : ERROR_OBJECT_NOT_FOUND;
    if (!(out = Open((STRPTR)tmp, MODE_NEWFILE))) {
        err = IoErr();
        Close(in);
        return err ? err : ERROR_OBJECT_EXISTS;
    }
    for (;;) {
        if (os_aborted()) {
            err = OS_ABORTED;
            break;
        }
        n = Read(in, buf, bufsize);
        if (n < 0) {
            err = IoErr() ? IoErr() : ERROR_SEEK_ERROR;
            break;
        }
        if (n == 0)
            break;
        if (Write(out, buf, n) != n) {
            err = IoErr() ? IoErr() : ERROR_DISK_FULL;
            break;
        }
        total += n;
        os_blocks++;
        if (os_abortafter && os_blocks >= os_abortafter) {
            os_abortafter = 0;                          /* once: the break is raised as a keyboard CTRL-C would be */
            Signal(FindTask(NULL), SIGBREAKF_CTRL_C);
        }
        if ((ULONG)n == total) {                        /* both files open, first block through: the peak */
            ULONG m = AvailMem(MEMF_ANY);
            if (m < os_memlow)
                os_memlow = m;
        }
    }
    Close(in);
    Close(out);
    if (!err && total != (ULONG)fib->fib_Size)
        err = ERROR_OBJECT_IN_USE;                      /* the source changed while it was read */
    if (!err) {                                         /* verify the size that really arrived */
        if ((l = Lock((STRPTR)tmp, SHARED_LOCK))) {
            if (!Examine(l, tfib))
                err = IoErr() ? IoErr() : ERROR_SEEK_ERROR;
            else if ((ULONG)tfib->fib_Size != total)
                err = ERROR_DISK_FULL;
            UnLock(l);
        } else
            err = IoErr() ? IoErr() : ERROR_OBJECT_NOT_FOUND;
    }
    if (!err) {                                         /* date first: a protected copy might refuse it */
        err = dos_setdate(tmp, &fib->fib_Date);
        if (!err) {
            if (fib->fib_Comment[0])
                SetComment((STRPTR)tmp, (STRPTR)fib->fib_Comment);   /* handlers without notes: ignored */
            SetProtection((STRPTR)tmp, fib->fib_Protection);
        }
    }
    if (err) {
        os_force_delete(tmp);                           /* never leave half a file behind */
        return err;
    }
    *bytes = total;
    return 0;
}

LONG os_place_new(const char *tmp, const char *final)
{
    if (!Rename((STRPTR)tmp, (STRPTR)final)) {
        LONG err = IoErr() ? IoErr() : ERROR_OBJECT_EXISTS;
        os_force_delete(tmp);
        return err;
    }
    return 0;
}

LONG os_place_replace(const char *tmp, const char *final, const char *old, const char *bak)
{
    LONG err;
    if (!Rename((STRPTR)final, (STRPTR)old)) {          /* 1: the old file steps aside */
        err = IoErr() ? IoErr() : ERROR_OBJECT_EXISTS;
        os_force_delete(tmp);
        return err;
    }
    if (!Rename((STRPTR)tmp, (STRPTR)final)) {          /* 2: the new file takes its place */
        err = IoErr() ? IoErr() : ERROR_OBJECT_EXISTS;
        Rename((STRPTR)old, (STRPTR)final);             /* put the old one back */
        os_force_delete(tmp);
        return err;
    }
    if (bak) {                                          /* 3: keep one backup, or delete the old file */
        if (os_exists(bak))
            os_force_delete(bak);
        if (!Rename((STRPTR)old, (STRPTR)bak))
            os_force_delete(old);
    } else
        os_force_delete(old);
    return 0;
}
