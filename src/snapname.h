/* OasisSync - the pure part of the LhA snapshot (SPEC section 10): archive names (dated or fixed), the
 * temporary names, the "is the archive inside the target" test and the LhA command line. No OS calls:
 * it is compiled for the PC too and tested by tests/test_snap.c. */
#ifndef SNAPNAME_H
#define SNAPNAME_H

#define SNAP_LEAFMAX 30          /* longest file name AmigaDOS 1.3 accepts */
#define SNAP_CMDMAX  255         /* longest command line 1.3 runs (SPEC section 5) */

/* days since 1 Jan 1978 (the AmigaDOS DateStamp) -> calendar date */
void snap_civil(unsigned long days, int *year, int *month, int *day);

/* the file name part of a path (after the last '/' or ':') */
const char *snap_leaf(const char *path);

/* 1 if `path` is an absolute path (has a volume name) to an archive: a leaf of 1..30 characters that
 * ends in ".lha" (any case) and has something before the suffix */
int snap_pathok(const char *path);

/* The archive a run makes. dated = 0: `path` itself. dated = 1: "-YYYYMMDD-HHMM" before the ".lha"
 * (date from `days`, the time from `minute` of the day 0..1439). Returns 0, or -1 when the name is not
 * a valid archive path, the result would pass 30 characters or `size` is too small. */
int snap_name(char *out, int size, const char *path, int dated, unsigned long days, int minute);

/* the temporary name beside the archive ("~osyncsn.lha") and the name of the old archive while it is
 * replaced ("~osyncsn.old"); the archive is built under the first, then renamed. -1: size too small */
int snap_tmpname(char *out, int size, const char *path);
int snap_oldname(char *out, int size, const char *path);

/* 1 if the archive path lies below the target drawer (or is on the target volume when the target is a
 * volume root). Text comparison on component boundaries, case-insensitive; assigns are not resolved
 * (the daemon also compares locks). */
int snap_inside(const char *archive, const char *target);

/* `<lha> -r a "<archive>" #?` plus a newline, to run with the target as the current drawer.
 * -1 when it does not fit in 255 characters (or `size`), or a path holds a quote. */
int snap_cmd(char *out, int size, const char *lha, const char *archive);

#endif
