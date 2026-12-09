/* OasisSync - the background daemon (SPEC sections 3, 5, 6, 9). */
#ifndef DAEMON_H
#define DAEMON_H

#define DM_NOPRIO 99            /* no priority given: the PRIORITY of the prefs file (default -5) */

/* "OasisSync START" and the Workbench icon. prefs = path or NULL (S:OasisSync.prefs, then
 * OasisSync.prefs in the current drawer); prio = DM_NOPRIO or -10..0. Returns 0 after a clean STOP or
 * when a daemon is already running, 20 when it cannot start (no prefs, no job, no memory). */
int daemon_start(const char *prefs, int prio);

/* "OasisSync NOW|DRY [job]" without a daemon (and DRY always): run the jobs of the prefs file once in
 * the foreground, output to the current output. Returns the worst exit code of the runs. */
int daemon_foreground(const char *prefs, const char *job, int dry);

/* the Workbench icon: reads the tool types PREFS= and PRIORITY=, then starts the daemon (argument: the
 * struct WBStartup the program was started with) */
int daemon_wb(void *wbstartup);

/* the command line control words: NOW, ABORT, STATUS, STOP, PAUSE, RESUME, RELOAD; prints the answer */
int daemon_command(int opcode, const char *job);

#endif
