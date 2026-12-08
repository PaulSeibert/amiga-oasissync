# OasisSync: development notes

Status: M1 done (engine, no daemon yet). These notes grow with the code. The contract is
[SPEC.md](SPEC.md); the README covers building and release.

## Design rules

- **V33 only**: `-mcrt=nix13 -m68000`. The nix13 headers still declare some later calls, so the
  compiler will not catch a V36 call: every OS call is listed in SPEC Appendix A and checked by hand
  against `asm-books/rkm-autodocs.md` of the amiga-dev skill.
- **One engine, two front ends.** The daemon loop and command mode (`NOW`, `DRY`) call the same
  sync engine, so everything is testable headless on a boot disk.
- **Pure decision function.** Size/date compare, tolerance and the conflict rule live in one
  function with no OS calls, so `tests/test_decide.c` runs it on the PC with table cases.
- **Small stacks.** The 1.3 CLI stack is 4 KB. The walker is iterative with a heap-allocated
  frame stack; `FileInfoBlock`s are allocated (longword alignment), never on the stack.
- **Source is read-only. Never leave a mess.** Temp names are removed on every failure and at the
  start of every run; a replace is rename-old, rename-new, delete-old.
- **Never ask the user mid-run.** `pr_WindowPtr = -1` for the whole run; errors go to the log.

## Modules (planned)

| File | What it does |
|---|---|
| `main.c` | Startup (CLI and Workbench), argument parsing, single-instance check |
| `daemon.c` | Port, timer.device UNIT_VBLANK, the `Wait()` loop, job schedule |
| `engine.c` | Walker, per-file actions, abort checks, counters |
| `decide.c` | Pure decision function (host-testable) |
| `copy.c` | Safe copy and replace, temp names, date/protection/filenote |
| `dos13.c`, `match.c` | Shared with Oasis: packets (`ACTION_SET_DATE`), dates, error texts, wildcard matcher |
| `prefs.c` | `S:OasisSync.prefs` parser |
| `log.c` | Log file with size cap |
| `ipc.h`, `ipc.c` | The `OasisSync.port` protocol (SPEC section 6) |
| `snap.c` | Optional LhA snapshot via `Execute` |

## Kickstart 1.3 lessons carried in (from the amiga-dev skill, to be proved here)

- `ACTION_SET_DATE` works on ROM OFS, RAM: and WinUAE directory drives; args 0, parent lock, BSTR
  name, `DateStamp*`. Compare locks with `fl_Key`, `fl_Volume`, `fl_Task`.
- A Workbench-started process must wait for and reply to its `WBStartMsg`.
- `UNIT_VBLANK` timer requests are steady; `UNIT_MICROHZ` drifts. `AbortIO` + `WaitIO` before
  closing. `Delay(0)` and `WaitForChar(0)` are buggy.
- `Execute` needs `C:Run`, and command lines are limited to 255 characters, scripts included.
- RAM: is loaded from `L:Ram-Handler` on 1.3: take memory readings after touching it.
- Never `Lock` a path on an inhibited drive; never leave requesters enabled in a daemon.
- Kickstart 1.3 cannot read FFS floppies without `L:FastFileSystem`.

## Tests (planned: SPEC section 11)

Boot disk per area, fixtures in `J:\amiga\share` (the emulator's `Work:`), results diffed on the PC
by `tools/checksync.py`. Commodore files borrowed from the user's WB1.3 ADF (`WB13_ADF`) at test
time, never committed. Run one heavy emulator job at a time (shared emulator lock).

## Release (planned)

`./release.sh` builds `dist/OasisSync.lha` (drawer icon, program, icon, readme, readme icon, example
prefs), copies `OasisSync.readme` beside it, builds the boot ADF. It refuses to run while the
readme still has a `@@` marker or the DRAFT line. Aminet upload only with Paul's direct approval.

## M1 status (9.12.2026): walker, decision, safe copy/replace

Built and green on WinUAE KS1.3 (A500, 1 MB chip + 2 MB slow) and KS3.1 (A600-class ECS): T01-T06,
T10, T04 after every test, T19-style AvailMem, T21. Run it with `./testsync.sh ks13|ks31`
(`--suite perf` for throughput, `tests/run-host.sh` for the host tests). Results are kept as text in
`tests/results/`: `ks13`, `ks31` (full suite, 3 rounds), `ks13-perf`, `ks31-perf`, and the red runs
`ks13-m0` (T01 red against the M0 stub), `ks13-red-stub` (all tests red), `host-*-red*.txt`.

### Measured (tool, date 8-9.12.2026)

| What | Value | How |
|---|---|---|
| Executable | 14,804 bytes (target < 20 KB) | `ls -l build/oasissync`, `-Os -m68000`, gc-sections |
| Work area (allocated once) | 42,372 bytes: 32 frames + scratch FIB (9,604) + 32,768 copy buffer | `OasisSync RUN` summary line |
| Peak memory during a copy | 42,712 bytes drop of `AvailMem(MEMF_ANY)` (KS1.3), 42,728 (KS3.1) | sampled with both files open (`memory low-water` in `tests/results/ks13/r1-t01.txt`, `ks31/r1-t01.txt`) |
| Resident total | under 64 KB with the default buffer (target < 64 KB) | same |
| Throughput, Work: (host folder) target | KS1.3: OasisSync 105.5 KB/s, Oasis 94.6 = 111 %; KS3.1: 115.7 vs 108.9 = 106 % | `tests/results/*-perf`, 101 files / 1,228 KB, `ticks` DateStamp deltas, two orders |
| Throughput, RAM: target | KS1.3: 78.0 vs 65.2 = 120 % (warm run only: 78.0 vs 76.6 = 102 %); KS3.1: 136.7 vs 112.0 = 122 % (warm only: 136.7 vs 148.3 = 92 %) | same; the first Oasis run in each order is cold (handler load), so the warm figures are the fair ones |
| AvailMem across rounds | round 1 to round 2: 24 bytes less FAST RAM on both Kickstarts, round 2 to round 3: 0 | `mem-r1..r3.txt`; a leak per file or per run would grow every round, so this is a one-off (handler or first-use cost), not attributed |

SPEC target (throughput not below 90 percent of Oasis's own Copy) is met on both Kickstarts and both
media. Not measured: real floppy or real hardware speeds; WinUAE runs at A500 speed but its host
folder and RAM: are not a floppy.

### Decisions the SPEC left open

- **Decision rule inside the tolerance.** Dates equal within `TOLERANCE` and sizes equal: skip. Sizes
  differ: replace, unless the target is strictly newer, then CONFLICT (the "never overwrite a newer
  target" pillar wins over "equal date, size differs -> replace"; exactly equal dates still replace).
  Tested in `tests/test_decide.c`.
- **Crash recovery for `~osync.old` (section 4.4).** The name of the file the old copy belonged to is
  not stored anywhere, so the walker gives a pending `~osync.old` to the FIRST source file of that
  drawer that has no target (walk order is stable, and a crash during a replace leaves exactly that
  file without a final name). It is renamed back and then decided like any file. A pending old file
  that no source file claims by the end of the drawer is deleted (its final exists, the crash was
  after the rename). Known limit: if the source file was deleted meanwhile, that orphan old copy is
  deleted too. A replace that needs the name `~osync.old` while one is pending parks it as
  `~osync.o2` first. Source files named `~osync.tmp`, `~osync.old`, `~osync.o2` are never mirrored.
- **Names over 30 characters.** The WinUAE host folder hands the engine the full 33 or 40 character
  host name from `ExNext` (Oasis's own TREE dump cuts it to 30). The engine reports `BADNAME` and
  goes on. It also reports BADNAME when a 30 character name cannot be opened again (a handler that
  cut a longer name). The "name the target handler rejects" half of 4.7 (ERROR_INVALID_COMPONENT_NAME)
  is a plain skip-with-ERROR for now; there is no handler in the test set that rejects a legal name.
- **`name.bak` and a source file called `name.bak`.** With BACKUP on, the backup of `name` replaces a
  target `name.bak`, which a source file of that name would also mirror to. The example prefs
  exclude `#?.bak`; EXCLUDE is M3. Not tested.
- **Drawer dates.** A target drawer that was written to gets the source drawer's date after its
  contents are done (so a second run changes no date; T02 checks the dump). Errors setting a drawer
  date are ignored (volume roots).
- **Per-file transient allocation.** The shared `dos_setdate`/`dos_packet` (copied unchanged from
  Oasis) call `AllocMem` for a packet, port and name buffer on every call and free them again. SPEC 8
  says nothing is allocated per file; the engine itself allocates nothing per file, the transient
  blocks are 400 bytes and do not change the peak. Replacing them needs a change in Oasis's shared
  file: left for the author to decide.
- **Calls used that Appendix A does not list** (all V33, proven on 1.3 by Oasis; to be added to the
  SPEC at its next bump): `Output`, `RawDoFmt`, `CopyMem`, `Info` (only in unused `dos13.c` code).
  CTRL-C is read from `tc_SigRecvd` instead of calling `SetSignal`/`CheckSignal`. `tests/check-banned.sh`
  scans `src/` for every V36+ name of SPEC 5 (and more: `AddPart`, `NameFromLock`, ...).
- DRY is implemented (counts and `WOULD` lines, nothing changed, missing target drawers are treated
  as empty); PRUNE is refused with exit 20 until M2. CTRL-C abort, disk-full stop and the error
  classes are in the code but are M2's tests (T07-T09): not claimed as proven.

### Test layout

`mkfixture.py` makes the source (31 files, sizes 0 / 32767 / 32768 / 32769 / 65536 / 300 KB, icon pairs,
names of 26, 27, 30, 31 and 40 characters, drawers 9 deep, a reserved name) and per round and test a
planted target (`manifest.json`). `testsync.sh` builds the boot disk, runs one emulator job under
the shared emulator lock file (`EMU_LOCK`), then `checksync.py` compares everything on the PC: the events and counts the
engine printed, bytes and dates of every target file on the host, size / protection / exact DateStamp /
filenote from Oasis's `CMD TREE` dump on the Amiga side, no stray files, backups, leftovers, and T04:
the source dump after EVERY test equals the baseline, and at the end the source is byte- and
date-identical to the fixture. Source bytes are only proven at the end of each run, not after each
single test (the host cannot look in between); a write to the source would change its date, size or
protection, which the per-test dump does see.
