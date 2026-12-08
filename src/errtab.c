/* OasisSync - the error table (SPEC section 4). Numbers are literals: see errtab.h. */
#include "errtab.h"

const struct ErrEnt os_errtab[] = {
    { 103, "ERROR_NO_FREE_STORE", ES_HALVE },
    { 202, "ERROR_OBJECT_IN_USE", ES_SKIPFILE },
    { 203, "ERROR_OBJECT_EXISTS", ES_SKIPFILE },
    { 205, "ERROR_OBJECT_NOT_FOUND", ES_SKIPFILE },
    { 210, "ERROR_INVALID_COMPONENT_NAME", ES_SKIPFILE },
    { 213, "ERROR_DISK_NOT_VALIDATED", ES_SKIPJOB },
    { 214, "ERROR_DISK_WRITE_PROTECTED", ES_SKIPFILE },
    { 216, "ERROR_DIRECTORY_NOT_EMPTY", ES_SKIPFILE },
    { 218, "ERROR_DEVICE_NOT_MOUNTED", ES_SKIPJOB },
    { 221, "ERROR_DISK_FULL", ES_STOPJOB },
    { 222, "ERROR_DELETE_PROTECTED", ES_SKIPFILE },
    { 223, "ERROR_WRITE_PROTECTED", ES_SKIPFILE },
    { 225, "ERROR_NOT_A_DOS_DISK", ES_SKIPJOB },
    { 226, "ERROR_NO_DISK", ES_SKIPJOB },
    { 0, 0, 0 }
};

static const struct ErrEnt *find(long code)
{
    const struct ErrEnt *e;
    for (e = os_errtab; e->code; e++)
        if (e->code == code)
            return e;
    return 0;
}

const char *os_errname(long code)
{
    const struct ErrEnt *e = find(code);
    return e ? e->name : 0;
}

int os_erraction(long code)
{
    const struct ErrEnt *e = find(code);
    return e ? e->action : ES_SKIPFILE;
}
