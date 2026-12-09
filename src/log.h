/* OasisSync - the log file (SPEC section 9): one line per event, time-stamped, appended, capped at
 * 64 KB (the oldest half is dropped). */
#ifndef LOG_H
#define LOG_H
#include <exec/types.h>

#define LOG_CAP 65536UL

BOOL log_open(const char *path);            /* append; creates the file; FALSE when it cannot be opened */
void log_line(const char *text);            /* "HH:MM:SS text" and a newline unless text has one */
void log_trim(void);                        /* call between runs: over the cap, the oldest half goes */
void log_close(void);
/* one line to a file that is not the open log (start-up errors when there is no console): append, close; FALSE
 * when the file cannot be opened. Does not touch the log opened by log_open. */
BOOL log_once(const char *path, const char *text);

#endif
