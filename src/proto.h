/* OasisSync - the IPC protocol numbers and the checks that need no OS (SPEC section 6). Plain C only:
 * it is compiled for the PC too and tested by tests/test_proto.c. The message structures that need the
 * exec types are in ipc.h. */
#ifndef PROTO_H
#define PROTO_H

#define OSYNC_PORT      "OasisSync.port"
#define OSYNC_PROTOCOL  1

#define OSYNC_NOW     1   /* run job (name in .job, empty = every job)     */
#define OSYNC_ABORT   2   /* abort the run in progress                     */
#define OSYNC_STATUS  3   /* fill *status                                  */
#define OSYNC_STOP    4   /* abort the run in progress, remove port, exit  */
#define OSYNC_PAUSE   5
#define OSYNC_RESUME  6
#define OSYNC_RELOAD  7   /* re-read the prefs file                        */

/* OSyncMsg.result */
#define OSR_OK        0
#define OSR_BADMSG    1   /* unknown protocol or opcode (SPEC 6: answered, never ignored) */
#define OSR_BUSY      2   /* NOW while paused, RELOAD while a run is in progress          */
#define OSR_NOJOB     3   /* NOW with a job name that is not in the prefs                 */
#define OSR_BADPREFS  4   /* RELOAD: the file is missing or holds no valid job; the old setup stays */

/* OSR_OK, or OSR_BADMSG for a protocol or opcode the daemon does not know */
int proto_check(int protocol, int opcode);
/* "NOW", "status", ... (any case) to an opcode, 0 when the word is not a message command */
int proto_opcode(const char *word);
/* the upper case word of an opcode, 0 for an unknown one */
const char *proto_opname(int opcode);

#endif
