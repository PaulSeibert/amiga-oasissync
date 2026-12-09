/* OasisSync - safe copy and replace (SPEC sections 4.3 to 4.5). Every function returns 0 or an
 * AmigaDOS error number (IoErr). The SOURCE is only ever opened MODE_OLDFILE and read. */
#ifndef COPY_H
#define COPY_H
#include <exec/types.h>
#include <dos/dos.h>

#define OS_ABORTED 304L         /* our own "CTRL-C seen" result (dos.h has ERROR_BREAK only from V36) */

extern ULONG os_abortafter;    /* test hook (RUN ... ABORTAFTER n): raise CTRL-C after n buffer blocks, 0 = off */
extern ULONG os_blocks;        /* buffer blocks written in this run */
extern ULONG os_memlow;         /* smallest AvailMem(MEMF_ANY) seen while a copy was in progress */

/* A run is cut short by CTRL-C to this task or, when set, by the daemon's hook (a STOP or ABORT message
 * arrived). The hook may serve the command port; it returns TRUE to abort. */
extern BOOL (*os_pollhook)(void);
BOOL os_aborted(void);         /* CTRL-C was sent to this task, or the hook says so (checked between buffer blocks) */

/* Copy the file `src` (described by fib) to the NEW file `tmp`: read in blocks of `bufsize`, check
 * that exactly fib_Size bytes arrived and that the written file has that size (tfib is scratch),
 * then copy date (ACTION_SET_DATE packet), protection bits and filenote. On any failure `tmp` is
 * deleted. *bytes gets the number of bytes written. */
LONG os_copy_to_temp(const char *src, const char *tmp, const struct FileInfoBlock *fib, UBYTE *buf,
                     ULONG bufsize, struct FileInfoBlock *tfib, ULONG *bytes);

/* `tmp` becomes `final`, which does not exist. tmp is deleted if that fails. */
LONG os_place_new(const char *tmp, const char *final);

/* `tmp` replaces `final`, which exists: rename final to `old`, rename tmp to final, then delete old
 * or, when `bak` is not NULL, keep it as `bak` (an existing bak is removed first). A failure after
 * the first rename puts the old file back. tmp is deleted if the replace fails. */
LONG os_place_replace(const char *tmp, const char *final, const char *old, const char *bak);

/* delete a file even when it is delete- or write-protected */
void os_force_delete(const char *path);
BOOL os_exists(const char *path);

#endif
