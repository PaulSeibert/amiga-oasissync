# OasisSync: development notes

Status: specification phase. These notes grow with the code. The contract is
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
