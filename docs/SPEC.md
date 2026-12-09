# OasisSync: SPEC

Status: **specification 0.6; engine, errors, abort, DRY, prune (M0-M2), the daemon with its prefs, log, command port, ABOUT and PALMS (M3), the LhA snapshot, the icons, start-up errors in the log and the release package (M4) implemented.** Written 8.12.2026. This is the contract: code,
tests and the Aminet readme follow it. If an approach has to diverge, stop and ask Paul first,
and change this file in the same commit (add a line to the version history at the end).

Every number below is labelled **measured** (tool, date), **derived** (from a named source) or
**target** (to be measured before it counts). Measured numbers are in section 8 and `docs/DEVELOPMENT.md`.

## 1. Pitch and scope fence

OasisSync keeps one folder tree up to date from another, quietly, in the background, on a
Kickstart 1.3 machine with 512 KB: a one-way **mirror** from a source drawer to a target drawer
(for example a hard-disk games folder to a USB stick, or a RAM disk of work to a floppy).
It copies what is new or newer, never deletes what the user did not ask it to delete, and
leaves no half-written files behind. It is the companion to Oasis (the file manager): Oasis
looks at and moves files by hand, OasisSync does the repeating chore.

Pillars: **safe** (never lose or corrupt a file; never write to the source), **idempotent**
(running it twice changes nothing the second time), **small and quiet** (sleeps in `Wait()`,
no CPU when idle), **plain AmigaDOS** (works on any filesystem that has a handler).

In scope for 1.0: one-way mirror jobs, an opt-in prune, a log, a command port, command-line
control, an optional LhA snapshot (using the user's own LhA), the Oasis menu hook (section 7).

Out of scope for 1.0 (documented, not built): two-way sync, a native LhA writer, a configuration
GUI (an Intuition status/config window is planned for **1.1**, decided by Paul 8.12.2026: job list,
state, counters, log tail and Mirror now / Pause / Abort gadgets, plain V33 gadgets, talking to the daemon
over `OasisSync.port`; 1.0 stays the safe core), network or FTP targets, file-content diffing, versioned history beyond one `.bak` copy.

What it is **not**: a raw-block copier. It reads and writes through AmigaDOS (`Examine`/`ExNext`,
`Open`/`Read`/`Write`), so it works on OFS, FFS, RAM:, CrossDOS/FAT volumes and anything else with
a handler, and never races the filesystem's own cache. Raw sector access is Dowser's job.

## 2. Target machine

- **Master:** stock A500, 68000, 512 KB, Kickstart 1.3 (V34 dos, V33 graphics), no FPU, no hard
  disk required. The same binary runs on 2.x and 3.x. Built `-mcrt=nix13 -m68000`.
- Proven on WinUAE KS1.3 and KS3.1 presets (Prove It). Real hardware: not available (Paul has an
  A500 Mini only), so real-hardware and real-FAT32-stick behaviour are **open** (section 12).
- Filesystems: anything AmigaDOS can `Lock`. Kickstart 1.3 has no FAT handler of its own; FAT
  volumes need a third-party handler (CrossDOS, FAT95) which the *user* installs. OasisSync adapts
  to what the handler reports (section 4.7).

## 3. Behaviour

One program, `OasisSync`, in four roles:

| Command | What it does |
|---|---|
| `OasisSync START [PREFS file] [PRIORITY n]` | Run as the daemon: reads `S:OasisSync.prefs` (then `OasisSync.prefs` in the current drawer; `PREFS` names another file), registers the port `OasisSync.port`, sleeps in `Wait()`, runs each job `EVERY n` minutes after the start (or after its last run) and on `NOW`. `PRIORITY` overrides the prefs file. Meant for `Run >NIL: <NIL: OasisSync START` in the startup-sequence, or the icon from Workbench. A prefs file that cannot be read, or has no valid `JOB`, is a fatal start-up error (exit 20, nothing started). |
| `OasisSync NOW [job]` | Ask the running daemon to run a job now (no name = every job); the daemon answers at once and runs it in the background (watch `STATUS` and the log). If no daemon is running, run it once in the foreground and exit (`PREFS file` accepted). |
| `OasisSync DRY [job]` | Report what a run *would* copy, replace, skip and prune; change nothing. Always runs in the foreground from the prefs file, so it works with or without a daemon; it also prints the prefs problems with their line numbers. |
| `OasisSync STATUS` / `PAUSE` / `RESUME` / `ABORT` / `RELOAD` / `STOP` | Control the daemon through its port. Without a daemon they print "not running" and exit 5. `STOP` aborts the run in progress at the next buffer block (SPEC 4.9: the temporary file is deleted, nothing half-written remains; the next run copies the rest), removes the port, releases everything and exits; its answer comes last, so when the command returns the daemon holds nothing. `PAUSE` stops scheduled runs and refuses `NOW` until `RESUME`; a run in progress finishes. `RELOAD` re-reads the prefs file (refused while a run is in progress, and when the file has no valid job: the old setup stays). |
| `OasisSync ABOUT` | Prints the version, credits and the "More from Desert Palms Software" list, then exits. No daemon needed. |
| `OasisSync PALMS` | Hidden easter egg: an ASCII oasis with palm trees and a thank-you line. Under 1 KB of code and text; never touches the sync engine. |
| `OasisSync RUN <source> <target> [DRY] [PRUNE [MAXPRUNE n]]` | One-shot, ad-hoc mirror of one drawer into another, in the foreground, without prefs, daemon or port: defaults for everything (buffer 32 KB, `TOLERANCE` 2 s, `BACKUP` on, no `EXCLUDE`). It runs the same engine as a job, so it is also the test command of the boot-disk tests (section 11). `DRY` reports and changes nothing; `PRUNE` and `MAXPRUNE n` (percent, 0-100, default 10) are the job keywords of section 4.6. A test-only keyword `ABORTAFTER n` raises CTRL-C after the n-th buffer block, so the abort test (T09) is repeatable without a keyboard; it is not for daily use. Exit codes as below. |

Second `START`: finds the port with `FindPort`, prints "already running", exits 0.
From Workbench the icon starts the daemon (tool types `PREFS=` and `PRIORITY=` supported; the icon's stack
is 8192; the shipped icon says `PREFS=S:OasisSync.prefs` and `PRIORITY=-5`). The daemon opens no window in 1.0.
**A fatal start-up error has no console to be printed on when the program was started from Workbench**
(`Output()` is 0): the line then goes to the log file named by the prefs (`LOG`), or to `RAM:OasisSync.log` when no prefs
file could be read, together with the prefs problems found so far, so a failed double-click always leaves a reason to read
(T25). With a console (CLI start) it is printed as before and the log is not used for it. For Workbench 2.0 and later the
archive also carries `WBStartup/OasisSync.info`, an icon for `SYS:WBStartup` (tool types `PREFS=`, `PRIORITY=` and
`DONOTWAIT`, which keeps Workbench from waiting for a program that never ends); on 1.3 there is no WBStartup drawer:
`Run >NIL: <NIL: OasisSync START` in the startup-sequence does the same. The program's own start-up code receives and replies to
the `WBStartup` message (it replies when the daemon ends, as Workbench expects).

Exit codes: 0 ok, 5 warnings (files skipped, a prune held back by the brake), 10 error (a job failed: a disk full or
write-protected, a volume missing so the job was skipped, CTRL-C), 20 fatal (bad prefs, no memory, a source that is not
a drawer).

## 4. Sync rules (the safety core)

For each job `SOURCE` -> `TARGET`, walking the source tree depth first:

1. **Source is read-only.** Locks are `SHARED_LOCK`; files open `MODE_OLDFILE`. No call writes,
   renames, comments, protects or deletes anything on the source. A test proves the source tree
   is byte- and date-identical after a run (section 11).
2. **Decide per file** from `Examine`: missing on target -> copy; present on both -> compare size
   and date stamp; source newer by more than `TOLERANCE` (default 2 s, set higher for FAT) -> replace;
   equal within tolerance and same size -> skip; **target newer than source -> conflict**: skip, log
   `CONFLICT`, count as a warning, never overwrite.
3. **Copy safely.** Write to a temporary name in the *target* drawer (`~osync.tmp`, 9 characters,
   inside the 30-character limit), verify the written size, copy the date stamp (`ACTION_SET_DATE`
   packet; 1.3 has no `SetFileDate`), protection bits and filenote, then put it in place.
4. **Replace safely.** AmigaDOS `Rename` will not overwrite. Order: rename old target to
   `~osync.old`, rename temp to final, delete the old copy. A crash between steps leaves a
   recoverable state; at the start of every run, leftover `~osync.tmp` is deleted and a leftover
   `~osync.old` with no final file is renamed back.
5. **Keep one backup** when `BACKUP` is on (default **on** for replace): the old target is renamed
   `name.bak` instead of deleted; skipped (logged) if the name would exceed 30 characters.
6. **Never delete by default.** Prune (removing target files that no longer exist on the source)
   happens only for a job with the `PRUNE` keyword, only after the copy phase finished without
   error (conflicts and skipped names are not errors; an error or an abort is), and is limited by a
   safety brake `MAXPRUNE` (default 10 percent of the target's files: candidates * 100 <= MAXPRUNE *
   files, so exactly the limit is allowed; over that the prune is skipped, logged and exits 5).
   Drawers that exist only on the target go with their files and do not count. A `name.bak` is never
   pruned (it is the backup of section 4.5) and a drawer that holds one stays. `DRY` always shows
   what a prune would remove, and gives the same answer, brake included, as the real run.
7. **Names and volumes.** Names longer than 30 characters, or containing characters the target
   handler rejects (`ERROR_INVALID_COMPONENT_NAME`), are skipped and logged; they never abort a
   job. Before each job the target and source volumes are probed with `Lock`; a missing volume
   (stick unplugged) skips the job, logs it and retries at the next wake. `pr_WindowPtr` is set to
   `-1` for the whole run so a "Please insert volume" requester can never freeze the daemon.
8. **Icons travel with files**: `foo` and `foo.info` are handled as a pair, as in Oasis.
9. **Interruptible.** `ABORT`, `STOP` and CTRL-C are checked between files and between buffer
   blocks; the file in progress is deleted (temp name), nothing half-written remains.
10. **Idempotence is a test**, not a hope: run a job twice; the second run reports 0 copied and
    changes no date on the target.
11. **Exclusions:** `EXCLUDE pattern` lines (AmigaDOS wildcards, matcher shared with Oasis
    `match.c`) apply to names; excluded files are neither copied nor pruned.

### Error handling by AmigaDOS error (`IoErr()`)

The daemon works at file level, so it maps DOS errors, not trackdisk codes. Values must be
checked against `dos/dos.h` of the build toolchain by a test (section 11).

| Condition | `IoErr` | Action |
|---|---|---|
| Disk full | `ERROR_DISK_FULL` | Delete temp, stop the job, log, retry next wake |
| Target write-protected | `ERROR_DISK_WRITE_PROTECTED` (volume) / `ERROR_WRITE_PROTECTED` (a file) | Volume: stop the job, log, warn once. File: skip it, log |
| Volume missing / not mounted | `ERROR_DEVICE_NOT_MOUNTED`, `ERROR_NO_DISK` | Skip job, retry next wake |
| Not a DOS disk / not validated | `ERROR_NOT_A_DOS_DISK`, `ERROR_DISK_NOT_VALIDATED` | Skip job, log (never write to an unvalidated volume) |
| File in use | `ERROR_OBJECT_IN_USE` | Skip file, retry next run |
| Invalid name on target | `ERROR_INVALID_COMPONENT_NAME` | Skip file, log |
| Out of memory | `ERROR_NO_FREE_STORE` | Halve the buffer once; if still failing stop the job |
| Anything else | other | Skip file, log the number, continue |

## 5. Process model (Kickstart 1.3 facts)

- A normal **Process** started by `Run` or Workbench, *not* a hand-built `Task` (a Task has no
  `pr_MsgPort`, no current directory and cannot call dos.library safely). No `AddTask`.
- Priority default **-5** (`PRIORITY` pref, range -10..0): below Intuition and the input
  handlers, so it only uses spare time. (The earlier draft's -120 is not needed and starves nothing
  useful: priorities this low are for idle-only work, and the drive handler must still run.)
- Main loop: `Wait()` on three signals: the command port, the timer port, and `SIGBREAKF_CTRL_C`.
  Timer: `timer.device` **UNIT_VBLANK**, one `SendIO` request re-armed every 60 s (steady 1/50 s
  base; UNIT_MICROHZ drifts). `AbortIO` + `WaitIO` before closing. No `Delay()` loop, no polling.
- Port: hand-built (`AllocSignal`, `AddPort`) or `CreatePort` from amiga.lib; **no
  `CreateMsgPort`/`CreateIORequest`** (V36). Single instance via `FindPort`.
- Start-up from Workbench: wait for and reply to the `WBStartMsg` on `pr_MsgPort`
  (`pr_CLI == 0`), or the process can Guru; tested from both launch paths.
- No commodities.library (V36). Hot-key control is the Oasis menu (section 7) or the CLI.
- Calls that do **not** exist on 1.3 and are therefore banned: `ExAll`, `CreateMsgPort`,
  `CreateIORequest`, `AllocVec`, `GetSysTime`, `ReadEClock`, `ReadArgs`, `Printf`, `PutStr`,
  `SetFileDate`, `Inhibit`, `MatchPattern`, `SystemTags`, commodities, GadTools, ASL.
  The nix13 headers still declare some of these, so **the compiler will not catch them**:
  every OS call used is listed in Appendix A and checked against `asm-books/rkm-autodocs.md`.
- Arguments are parsed by hand (no `ReadArgs`). Command lines are limited to 255 characters.

## 6. IPC protocol (corrected from the first draft)

Port name `OasisSync.port`. One message type, versioned, with a **per-client reply port**
(the sender creates it; the daemon `ReplyMsg`s to it). Pointers inside a message are valid
**only while the sender is blocked waiting for the reply**; the daemon never keeps one. The status
block is filled in the sender's memory *before* the reply.

```c
#define OSYNC_PORT      "OasisSync.port"
#define OSYNC_PROTOCOL  1

#define OSYNC_NOW     1   /* run job (name in .job, empty = every job)     */
#define OSYNC_ABORT   2   /* abort the run in progress                     */
#define OSYNC_STATUS  3   /* fill *status                                  */
#define OSYNC_STOP    4   /* finish current file, remove port, exit        */
#define OSYNC_PAUSE   5
#define OSYNC_RESUME  6
#define OSYNC_RELOAD  7   /* re-read S:OasisSync.prefs                     */

struct OSyncStatus {
    UBYTE  state;         /* 0 idle, 1 scanning, 2 copying, 3 pruning, 4 paused */
    UBYTE  protocol;      /* OSYNC_PROTOCOL                                */
    UWORD  last_result;   /* exit code of the last run (0/5/10)            */
    ULONG  files_seen, files_copied, files_skipped, conflicts, errors;
    ULONG  bytes_copied;
    ULONG  wakeups;       /* timer wakeups since start (idle proof)        */
    char   job[32];       /* current or last job                           */
};

struct OSyncMsg {
    struct Message      msg;      /* mn_ReplyPort = the client's own port  */
    UBYTE               protocol; /* client's OSYNC_PROTOCOL               */
    UBYTE               opcode;
    UWORD               result;   /* set by the daemon: 0 ok, else code    */
    char                job[32];
    struct OSyncStatus *status;   /* may be NULL                           */
};
```

An unknown protocol or opcode is answered with `result = 1`, never ignored (an unanswered
message leaves the client waiting forever). Other results: 2 = refused (`NOW` while paused, `RELOAD`
while a run is in progress, a message that arrived while the daemon shut down), 3 = no job of that
name, 4 = `RELOAD` found no readable prefs file with a valid job. The daemon serves its port between
files and buffer blocks of a run too, so every command is answered at once; `STOP` is answered last.
`OSyncStatus.state` is 0 idle, 2 while a run is in progress (the engine does not report scanning and
pruning separately yet), 4 paused. The counters add up over all runs since the start.

## 7. Oasis integration (a separate change in the Oasis repo)

Oasis 1.0 has only a *Project* menu and no ports, so this is an **Oasis 1.1** change, specified
here and tracked outside the OasisSync 1.0 gate:

- New **Tools -> OasisSync** submenu: *Mirror now*, *Status*, *Pause/Resume*. Shortcut letter to be
  confirmed against Oasis's existing menu shortcuts (Amiga+Y was proposed; do not assume it is free).
- Presence is tested with `Forbid(); FindPort("OasisSync.port"); Permit();` at menu time. If the
  port is absent a requester says OasisSync is not running and how to start it (and that it is
  a separate free download).
- Oasis sends an `OSyncMsg` with its own reply port and waits; never blocks without a reply timeout
  (500 ms `timer.device` guard, then "OasisSync not responding").
- Shared code: OasisSync copies `dos13.c` and `match.c` (and `util.c`, which they need) from Oasis (same
  author). The files stay unchanged except for one documented patch to `dos13.c`
  (`docs/OASIS-PATCH.md`: `dos_packet`/`dos_setdate` use a static packet instead of allocating per call).
  A test compares the shared files' checksums, and `dos13.c` with Oasis's file plus that patch, so drift
  is noticed.

## 8. Memory

- One static work area allocated once at start with `AllocMem(MEMF_PUBLIC|MEMF_CLEAR)`:
  a copy buffer (`BUFFER` pref, default 32 KB, range 4-64 KB; halves on failure) and a walker
  stack of fixed depth 32 (a `FileInfoBlock` is longword-aligned, so allocated, not on the 4 KB CLI
  stack). Nothing is allocated per file; nothing is freed until exit.
- **Budget (revised after M4, measured 9.12.2026):** the one-shot engine alone was 19,092 bytes (M2); with the daemon it was
  35,832 bytes (M3). With the snapshot, the start-up error log and the script start the executable is **42,328 bytes** (text 35,736,
  data 44, BSS 17,808; `ls` and `m68k-amigaos-size`). The M0 target "code < 20 KB" was replaced after M3 by "executable < 40 KB"; that
  is **exceeded by 2.3 KB** and is now **executable < 44 KB** (the daemon is the product; the one-shot engine part still stays near
  19 KB). Resident while the daemon idles: **61,496 bytes on KS1.3, 64,104 bytes on KS3.1** (AvailMem round trip: code, BSS, stack and
  the process; the 32 KB copy buffer is allocated per run, not kept). During a run about 104 KB (the 42,500 byte work area comes on
  top). The M0 target "resident < 64 KB" (65,536) holds for the idle daemon on both and is **exceeded during a run**; it stays the
  number to watch for the 512 KB A500 (not measured on a 512 KB machine: the tests ran with 1 MB chip and more).
- Memory check: a second full run must end with `AvailMem(MEMF_ANY)` unchanged (Oasis's test pattern),
  measured after one warm-up round and with RAM: as the target (see `docs/DEVELOPMENT.md`, T19: the
  host-folder file system of the emulator changes AvailMem by +-24 bytes by itself).
  A counted run (T19a) proves the allocation rule: one `AllocMem` for the whole run.
- 1.3 CLI stacks are 4 KB: the walker is iterative; no recursion, no large locals.

## 9. Preferences and log

`S:OasisSync.prefs` (or `OasisSync.prefs` beside the program), plain text, `;` comments,
case-insensitive keywords, Oasis style:

```
; one job per JOB line
JOB "Games" SOURCE "DH0:Games" TARGET "USB0:Games" EVERY 30
EXCLUDE #?.tmp
EXCLUDE #?.bak
JOB "Work" SOURCE "DH0:Work" TARGET "DF1:" EVERY 120 PRUNE MAXPRUNE 5
LOG "RAM:OasisSync.log"
BUFFER 32
TOLERANCE 2
PRIORITY -5
SNAPSHOT "DH0:Backups/work.lha"        ; optional, belongs to the JOB above it, see section 10
LHA "DH0:C/LhA"                        ; optional: where the user's LhA is (default C:LhA)
```

`EVERY n` is minutes (0 or absent = only on request). `EXCLUDE` and `SNAPSHOT` lines apply to the job above
them (a `SNAPSHOT` with no valid `JOB` above it, a second one for the same job, a relative path, a name that does not end
in `.lha` and an archive inside the job's `TARGET` are reported with their line number and ignored). Unknown keywords are reported with the line number and ignored. Log lines are one per event
(`COPY`, `REPLACE`, `SKIP`, `CONFLICT`, `PRUNE`, `ERROR n`), time-stamped, appended, and capped at
64 KB (oldest half dropped).

## 10. Archive snapshot (optional)

`SNAPSHOT "DH0:Backups/work.lha" [DATED]` under a `JOB` packs that job's **TARGET** with the user's own LhA after a
successful run (result 0 or 5, not DRY, no abort). LhA is shareware and is never bundled; there is no compression of our
own (a native lh0/lh5 writer is a documented stretch goal for 1.1+: an LH5 compressor needs a dictionary and hash tables,
tens of KB, which does not fit the RAM budget). `LHA "path"` names the program (default `C:LhA`, as in Oasis).

- **Command.** `Execute()` of a two-line script `<lha> -r a "<temp archive>" #?` / `Echo >"<marker>" ok`, run as
  `Execute "<script>"` with the target drawer as the current drawer and output to `NIL:` (needs `C:Execute` and `C:Run`,
  both on every Workbench disk; 255-character limit on the LhA line, checked). `Execute()` itself never reports the
  program's return code, so the script is the success test: LhA ending at 10 or worse aborts it (FAILAT 10), the marker
  is not written and the half archive is thrown away (found by the stand-in LhA that exits 20 after a partial file). The archive therefore
  holds paths relative to the target. The archive path must have a volume name and end in `.lha` (the leaf is at most 30
  characters).
- **Names.** Fixed: the path as written. `DATED`: `-YYYYMMDD-HHMM` before the `.lha` (`work-20261209-1430.lha`; the leaf
  must still fit 30 characters, so a base of up to 12 for `DATED`), one archive a minute at most (an existing name is
  skipped, logged).
- **When.** After a run that changed something (copied, replaced or pruned a file), or, for a fixed name, when the
  archive does not exist yet. A run that changed nothing logs `SNAPSHOT skipped` and leaves the last archive alone. **Old
  dated archives are never deleted** (the program deletes nothing it was not told to; keep-last-N rotation is not part of
  1.0; the user prunes the drawer).
- **Never a partial archive.** LhA writes `~osyncsn.lha` in the archive's drawer; only after LhA returned, made a non-empty
  file and no STOP or ABORT arrived meanwhile is it renamed into place. A fixed name is replaced as in 4.4 (old to
  `~osyncsn.old`, new in, old deleted; a failed rename puts the old one back). A failed or abandoned snapshot leaves the
  earlier archive untouched and no temporary file. Leftovers of a crash are deleted at the next snapshot.
- **Never touches the source.** Only the target is read (by LhA). The archive's drawer must exist and must not be the target
  or below it (text check when the prefs are read, lock comparison up the parent chain at run time, so an assign or a `//`
  path cannot hide it): otherwise the snapshot fails with a log line, because LhA would pack its own output.
- **Fails cleanly.** LhA not found (`Lock` on the program): `SNAPSHOT SKIPPED: LhA not found (path)`, result 5, the mirror
  stands. LhA failed or made nothing: `SNAPSHOT FAILED`, result 10 in the status (the schedule is not retried for it:
  the next run decides again). The status result is the worse of the run and the snapshot.
- **STOP, ABORT and CTRL-C during LhA.** The daemon is inside `Execute()` while LhA runs, so commands wait for it (a
  `STATUS` during a long snapshot is answered when LhA ends); LhA is not interrupted. When it returns and a STOP or ABORT
  is waiting, the new archive is thrown away (`SNAPSHOT ABANDONED`) and the command is answered. Known limit of 1.0.
- The foreground `NOW` (no daemon) makes the snapshot too; `DRY` never does.

## 11. Tests (TDD: each goes red before its code exists)

Pattern from Oasis: a boot disk whose startup-sequence runs `OasisSync >Work:t-NN.txt ...`
against fixtures in the host folder mounted as `Work:` (`J:\amiga\share`); `tools/checksync.py`
compares trees and reports on the PC. Commodore files (Run, Wait, Echo, FailAt) are borrowed
from the user's WB1.3 ADF at test time, never committed.

| Test | Proves |
|---|---|
| T01 empty target | everything copied; sizes, dates, protection, filenotes equal |
| T02 re-run | idempotence: 0 copied, no target date changed |
| T03 source newer / equal / older | replace / skip / **conflict, no overwrite** |
| T04 source untouched | source tree identical (bytes and dates) after every test |
| T05 icons | `.info` pairs follow their files |
| T06 name too long / bad name | skipped and logged, job continues |
| T07 write-protected target | `ERROR_*WRITE*` mapped, no crash, no partial file |
| T08 disk full (small RAM disk / HDF) | temp removed, job stopped, later retry succeeds |
| T09 interrupted copy (`ABORT`/CTRL-C) | no `~osync.tmp` left |
| T10 crash recovery | planted `~osync.tmp`/`~osync.old` cleaned or restored |
| T11 prune off by default | extra target files survive |
| T12 prune on + MAXPRUNE brake | deletes only when under the limit |
| T13 DRY | report matches the later real run; nothing changed |
| T14 volume missing | job skipped, requester suppressed, next wake retries |
| T15 prefs errors | line numbers reported, defaults used |
| T16 IPC | every opcode answered; unknown opcode answered; reply port freed |
| T17 single instance | second `START` exits 0 |
| T18 idle | N minutes idle = exactly N wakeups; task in `TaskWait` (SysMon view) |
| T19 memory | `AvailMem` equal before/after two runs |
| T20 WB and CLI start | no Guru from either path (`WBStartMsg` handled) |
| T21 error constants | `ERROR_*` values in our table equal `dos/dos.h` |
| T22 Oasis menu hook | (Oasis 1.1) menu item sends a message and shows the status |
| T23 snapshot | `--suite snap`: a stand-in LhA (`tools/fakelha.c`, never LhA itself) is called as `-r a <temp> #?` inside the target; fixed name made, skipped when nothing changed, replaced without leftovers; dated name (today's date, one per change a minute apart); LhA missing (log, result 5, mirror stands); LhA fails with half an archive (result 10, old archive byte-identical); STOP while LhA runs (abandoned, old archive intact, STOP answered); default `C:LhA`; foreground `NOW`; `DRY` makes none; archive inside the target refused (text and `//`); source untouched; `AvailMem` equal after round 2 and 3 |
| T24 icons, Workbench double-click | the archive's icons display on Workbench 1.3 and 3.1 (screenshots); `tools/wbdemo.sh`: on a scratch copy of the user's own Workbench disk (never in the repo) the disk, the drawer and the tool are opened by double-clicks fed through `input.device`, and the daemon that starts logs `START` |
| T25 start-up errors without a console | a Workbench start (`tools/wbstart`) with a missing prefs file leaves "cannot open the prefs file" in `RAM:OasisSync.log`; with a prefs file that has no valid `JOB` the prefs problems and the reason are in the file's `LOG`, once each |

Host tests: `tests/test_snap.c` (archive names, dating over 122 years, temporary names, inside-the-target, the command line and its 255-character limit) and the SNAPSHOT/LHA cases of `tests/test_prefs.c`. `tests/test_decide.c` compiles the pure decision function (size/date compare,
tolerance, conflict rule) on the PC with table-driven cases, written first and red. Host stubs must
never be more permissive than the real filesystem (a lenient stub is worse than none).

## 12. Production

Milestones (no calendar dates; each merges to `main` within 1-2 days after the gates). M0-M4 are done.

| M | Content | Gate |
|---|---|---|
| M0 | Repo, build, test-disk harness, T01 red | build runs, T01 red on KS1.3 |
| M1 | Walker + decision + safe copy/replace (T01-T06, T10) | tests green on KS1.3 + 3.1; footprint measured |
| M2 | Errors, abort, DRY, prune (T07-T09, T11-T14) | green; memory test T19 |
| M3 | Daemon: port, timer, prefs, log, WB/CLI start (T15-T18, T20) | green; idle proof T18 |
| M4 | Snapshot via LhA, icons, start-up errors in the log, README, `.readme`, `release.sh`, screenshot | gates + Aminet checks (`tests/check-release.sh`); `ABOUT` and `PALMS` (credits, easter egg) |
| M5 | Oasis 1.1 hook (T22) | Oasis gates |

Acceptance for 1.0: all tests green on KS1.3 and KS3.1 presets; footprint and copy throughput
**measured** and recorded in `docs/DEVELOPMENT.md` (throughput target: not below 90 percent of
Oasis's own Copy on the same media, derived from "same primitives"); idle proof; `.readme`
`Short:` <= 40 characters; no ROM/Workbench/ADF in the repo; no email in any file.

**Prove It / open items:** (1) the real FAT32/USB path is unproven: 1.3 has no FAT handler and no
real-hardware stick is available. Proof plan: CrossDOS or FAT95 on KS3.1 in WinUAE against a FAT
image, plus Paul's A500 Mini if it can mount a stick through a handler. FAT time-zone and 2-second
rounding behaviour are **unverified** and covered only by `TOLERANCE`. (2) Handler quirks (comment
and protection support on FAT) are unverified. (3) Oasis menu shortcut letter. (4) Whether the
Aminet name `oasissync` stays free at release (checked 8.12.2026: no package of that name exists).

Work split: C, tests and docs are everyday work; hardware-critical work is not expected (no
assembly, no blitter); gates, goldens and packaging are mechanical chores; at most 2 emulator
jobs at once (shared emulator lock).

Aminet: `util/dir/oasissync.lha` with `oasissync.readme` (the existing Oasis is `util/dir/oasisfm.lha`). The archive holds
`OasisSync.info`, `OasisSync/OasisSync` (+ icon), `OasisSync.readme` (+ icon), `OasisSync.prefs` (+ icon), `Screenshot.png`,
`WBStartup.info` and `WBStartup/OasisSync.info`. `release.sh` refuses without `docs/media/Screenshot.png` and while the readme
has a `@@` marker or the DRAFT line; `tests/check-release.sh` checks the readme, the version, the listing and the audit
(no e-mail but the noreply, no tool name in files or history). The Uploader line stays a placeholder in the repo.

## Appendix A: OS calls the 1.0 design uses (all must be V33)

exec: `AllocMem`, `FreeMem`, `AvailMem`, `CopyMem`, `RawDoFmt`, `SetSignal`, `Wait`, `Signal`, `AllocSignal`, `FreeSignal`, `FindPort`,
`AddPort`, `RemPort`, `PutMsg`, `GetMsg`, `ReplyMsg`, `WaitPort`, `OpenDevice`, `CloseDevice`,
`SendIO`, `WaitIO`, `AbortIO`, `Forbid`, `Permit`, `FindTask`, `SetTaskPri`, `OpenLibrary`, `CloseLibrary`
(icon.library, opened at a Workbench start only; the program does not use libnix's auto-opened icon base,
so a CLI start needs no icon.library).
`ParentDir` and `Execute` are used by the snapshot (M4); the log of a start-up error is a one-off `Open`/`Seek`/`Write`.
The tests (never shipped) also use `input.device` `IND_WRITEEVENT` (the Workbench double-click test), `Delay`, `CreateProc`, `LoadSeg`, `Seek` (the log append is `MODE_OLDFILE` plus `Seek`
to the end: 1.3 has no `MODE_READWRITE`; `Seek` returns the OLD position, used for file sizes), `CurrentDir`
and `FindToolType`.
dos: `Lock`, `UnLock`, `Examine`, `ExNext`, `Info`, `Output`, `Open`, `Close`, `Read`, `Write`, `Rename`,
`DeleteFile`, `CreateDir`, `SetProtection`, `SetComment`, `DateStamp`, `IoErr`, `Execute`,
`DeviceProc`/packet `ACTION_SET_DATE`, `ParentDir`.
icon: `GetDiskObject`, `FreeDiskObject` (tool types). amiga.lib: `CreatePort`, `DeletePort`,
`CreateExtIO`, `DeleteExtIO`. Avoid `Delay(0)` and `WaitForChar(0)` (timer bug).

## Appendix B: corrections to the first draft (kept so the reasoning is not lost)

- Raw block parsers (trackdisk `TD_READ`, FFS/OFS block walking) are the wrong tool for a file
  mirror: they cannot read FAT or any non-Amiga handler and race the live handler's write cache.
- A hand-built `Task` via `AddTask` cannot use dos.library; the draft also put the entry point in
  A0 (it belongs in A2), `TC_SPREG` at offset 66 (it is 54), omitted `LN_TYPE = NT_TASK`, and used
  `tst.l a2` (illegal on the 68000). Replaced by a Process.
- A 15 KB resident budget with an assembly LH5 compressor does not fit; compression is deferred.
- Trackdisk error codes are wrong tool for file-level sync; the values `$1E` seek, `$17` bad
  sector ID are the real hex values (the draft's `$20`/`$23` were not).
- Python mock tests that assert on constants cannot fail; replaced by tests that run the real engine.

## Version history

| Version | Date | Change |
|---|---|---|
| 0.1 | 8.12.2026 | First specification |
| 0.2 | 8.12.2026 | Section 3: one-shot `OasisSync RUN <source> <target> [DRY] [PRUNE]` (test and ad-hoc command, no prefs or daemon), added at the request of the author for the M1 boot-disk tests |
| 0.3 | 9.12.2026 | Section 3: `RUN` accepts `MAXPRUNE n` and the test-only `ABORTAFTER n`; exit codes spelled out (disk full, missing volume, CTRL-C = 10; a prune held back = 5). Section 4.6: prune only after a copy phase without error, `.bak` files are never pruned, DRY equals the real run. Error table: a write-protected *volume* stops the job. Section 7: shared files unchanged except the documented `dos13.c` patch. Section 8: T19 measured after a warm-up round. Appendix A: `CopyMem`, `RawDoFmt`, `SetSignal`, `Info`, `Output` (all V33, in use since M1) listed. |
| 0.4 | 8.12.2026 | Status/config window moved to 1.1; `ABOUT` and hidden `PALMS` added (credits, easter egg) |
| 0.5 | 9.12.2026 | M3 implemented. Section 3: `START [PREFS] [PRIORITY]`, `NOW` with no name = every job, `STOP`/`ABORT` cut a run at the next block (4.9; the "finishes the file in progress" wording of 0.4 was wrong), exit codes (20 for a prefs file with no valid job, 5 for "not running"), `SNAPSHOT` reported as unsupported until M4, the first scheduled run comes `EVERY` minutes after the start. Section 6: results 2-4, status states, counters. Section 8: budget re-measured (executable 35.8 KB, idle resident 50.8 KB). Appendix A: `OpenLibrary`, `CloseLibrary`, `Seek` and the test-only calls. |
| 0.6 | 9.12.2026 | M4 implemented. Section 3: start-up errors without a console go to the log file (T25), `WBStartup` icon and its tool types, icon tool types shipped. Section 9: `SNAPSHOT` belongs to the job above it (like `EXCLUDE`, a change from the 0.5 example where it looked global), `DATED` option, `LHA` keyword. Section 10 rewritten: the exact command, names, when, no partial archive, inside-the-target check, results 5 and 10, STOP during LhA is answered after it, old archives are never deleted (no keep-last-N in 1.0: the 0.5 text did not promise it). Section 11: T23-T25. Section 12: M4 done, release layout and checks. Appendix A: `ParentDir`, `Execute`, test-only `input.device`. Version 1.0. |
