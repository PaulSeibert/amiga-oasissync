/* Host test: the mapping from an AmigaDOS error number to what the engine does (SPEC section 4,
 * error table). This is also the honest fallback for T07 where an emulator cannot provoke an error:
 * the table is checked here, the provoking is checked by the boot-disk tests that can do it.
 * The expected actions are written out from the SPEC table, not read from errtab.c.
 * Compile: gcc -Isrc tests/test_errmap.c src/errtab.c */
#include <stdio.h>
#include <string.h>
#include "errtab.h"

struct Case {
    long code;
    const char *name;
    int action;
    const char *spec;
};

static const struct Case cases[] = {
    { 221, "ERROR_DISK_FULL", ES_STOPJOB, "delete temp, stop the job, retry next wake" },
    { 214, "ERROR_DISK_WRITE_PROTECTED", ES_STOPJOB, "volume level: stop the job, warn once" },
    { 223, "ERROR_WRITE_PROTECTED", ES_SKIPFILE, "a file that is protected: skip the file" },
    { 218, "ERROR_DEVICE_NOT_MOUNTED", ES_SKIPJOB, "volume missing: skip the job" },
    { 226, "ERROR_NO_DISK", ES_SKIPJOB, "volume missing: skip the job" },
    { 225, "ERROR_NOT_A_DOS_DISK", ES_SKIPJOB, "never write to a foreign disk" },
    { 213, "ERROR_DISK_NOT_VALIDATED", ES_SKIPJOB, "never write to an unvalidated volume" },
    { 202, "ERROR_OBJECT_IN_USE", ES_SKIPFILE, "skip the file, retry next run" },
    { 210, "ERROR_INVALID_COMPONENT_NAME", ES_SKIPFILE, "skip the file, log" },
    { 103, "ERROR_NO_FREE_STORE", ES_HALVE, "halve the buffer once" },
    { 222, "ERROR_DELETE_PROTECTED", ES_SKIPFILE, "anything else: skip the file" },
    { 999, 0, ES_SKIPFILE, "an unknown number: skip the file, log the number" },
};

int main(void)
{
    unsigned i, fails = 0, n = sizeof(cases) / sizeof(cases[0]);
    for (i = 0; i < n; i++) {
        const struct Case *c = &cases[i];
        int act = os_erraction(c->code);
        const char *nm = os_errname(c->code);
        if (act != c->action) {
            printf("FAIL error %ld (%s): action %d, want %d (%s)\n", c->code, c->name ? c->name : "unknown", act,
                   c->action, c->spec);
            fails++;
        }
        if ((nm == 0) != (c->name == 0) || (nm && strcmp(nm, c->name))) {
            printf("FAIL error %ld: name %s, want %s\n", c->code, nm ? nm : "(none)", c->name ? c->name : "(none)");
            fails++;
        }
    }
    if (fails) {
        printf("%u error mapping checks FAILED\n", fails);
        return 1;
    }
    printf("PASS all %u error mapping cases\n", n);
    return 0;
}
