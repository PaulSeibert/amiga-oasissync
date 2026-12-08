/* OasisSync - AmigaDOS errors and what the engine does about them (SPEC section 4, error table).
 * The numbers in errtab.c are literals on purpose: tests/check-errors.py (T21) compares them with
 * the toolchain's dos/dos.h, which a table written with the macros could never fail. */
#ifndef ERRTAB_H
#define ERRTAB_H

enum {
    ES_SKIPFILE,    /* skip this file, log it, go on (the default for any error number) */
    ES_STOPJOB,     /* the target cannot take more: stop the job, retry at the next wake */
    ES_SKIPJOB,     /* the volume is not usable: stop the job, retry at the next wake */
    ES_HALVE        /* out of memory: halve the buffer once, then stop */
};

struct ErrEnt {
    long code;
    const char *name;
    int action;
};

extern const struct ErrEnt os_errtab[];
const char *os_errname(long code);      /* "ERROR_DISK_FULL", or NULL when not in the table */
int os_erraction(long code);            /* ES_* */

#endif
