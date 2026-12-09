/* OasisSync - the optional LhA snapshot (SPEC section 10): after a successful run of a job that has a
 * SNAPSHOT line, pack the job's TARGET with the user's own LhA. No compression of our own. */
#ifndef SNAP_H
#define SNAP_H
#include "prefs.h"
#include "engine.h"

/* Results (the worse of this and the run's result goes into the status): */
#define SNAP_OK      0          /* an archive was made, or nothing to do */
#define SNAP_NOLHA   5          /* LhA is not installed (or not where LHA says): logged, the mirror stands */
#define SNAP_ABANDON 5          /* a STOP or ABORT arrived: the new archive was thrown away */
#define SNAP_FAILED  10         /* LhA failed or the archive could not be put in place: the old one is untouched */

/* `lha` is the LHA setting ("" = C:LhA). `st` is the run that just ended (what it changed decides whether
 * a new archive is worth making). Lines go to sync_sink (the log) or the current output. */
int snap_run(const struct PrefJob *j, const char *lha, const struct SyncStats *st);

#endif
