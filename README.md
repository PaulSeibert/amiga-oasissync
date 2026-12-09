<p align="center">
  <img src="docs/media/dps_logo_amiga.png" alt="Desert Palms Software" width="288">
</p>

<h1 align="center">OasisSync</h1>

<p align="center">
  <b>A quiet background folder mirror for the classic Amiga, Kickstart 1.3 and up.</b><br>
  Freeware by Paul Seibert &middot; &copy; 2026 Desert Palms Software
</p>

<p align="center">
  <img src="docs/media/Screenshot.png" alt="OasisSync running on Workbench 1.3: the OasisSync drawer and a Shell showing STATUS" width="652">
</p>

> **Version 1.0.** All five milestones of the contract ([docs/SPEC.md](docs/SPEC.md)) up to the release package are done
> (the Oasis 1.1 menu hook is a separate change in the Oasis repository and is not part of this release). Tested on
> WinUAE with Kickstart 1.3 and 3.1; **not tested on real hardware** and not on a real FAT stick. See [Known limits](#known-limits).

---

OasisSync keeps one drawer up to date from another: a one-way **mirror** that copies what is new
or newer, never deletes unless told to, never writes to the source, and sleeps between jobs. It
is the companion to [Oasis](https://github.com/PaulSeibert/amiga-oasis), the two-pane file manager.

## Contents

- [Features](#features)
- [Screenshots](#screenshots)
- [Download and install](#download-and-install)
- [Using OasisSync](#using-oasissync)
- [Snapshots with LhA](#snapshots-with-lha)
- [Starting it from Workbench](#starting-it-from-workbench)
- [Known limits](#known-limits)
- [Building from source](#building-from-source)
- [Testing](#testing)
- [Repository layout](#repository-layout)
- [Credits and license](#credits-and-license)

## Features

- One-way mirror jobs on a timer or on request; `DRY` shows what would happen.
- Conflicts (target newer) are reported, never overwritten. Prune is opt-in with a safety brake.
- Safe copy and replace: temporary name, size check, date/protection/filenote kept, one `.bak`.
- Idempotent, interruptible, and tolerant of unplugged volumes.
- Optional LhA snapshot of the target after a job, fixed or dated name, with your own LhA.
- Command port `OasisSync.port` (the planned Oasis 1.1 menu will use it) and a command line for everything.
- Start-up errors are explained even without a console: a failed Workbench start writes its reason to the log.

## Screenshots

| Workbench 1.3 | Workbench 3.1 |
|---|---|
| ![Kickstart 1.3](docs/media/Screenshot.png) | ![Kickstart 3.1](docs/media/Screenshot-ks31.png) |

The icons (the 1.x icon format shows on every Workbench; Workbench 2.0 and later draw its four pens with their own palette):

![The tool, drawer, readme and prefs icons on the 1.3 palette](docs/media/icons.png)

## Download and install

Not on Aminet yet. The release ships `oasissync.lha` (Aminet `util/dir/oasissync`) and `oasissync.readme`. Unpack the
archive anywhere, copy the program to `C:` (or leave it in its drawer), copy `OasisSync.prefs` to `S:` and edit it.
Nothing else is needed; LhA is only used for snapshots.

## Using OasisSync

`OasisSync START` (from the startup-sequence: `Run >NIL: <NIL: OasisSync START`), then `NOW`, `DRY`,
`STATUS`, `PAUSE`, `RESUME`, `ABORT`, `RELOAD`, `STOP`. `OasisSync RUN <source> <target>` does one
ad-hoc mirror without prefs. Settings: `S:OasisSync.prefs`:

```
JOB "Games" SOURCE "DH0:Games" TARGET "USB0:Games" EVERY 30
EXCLUDE #?.tmp
EXCLUDE #?.bak
JOB "Work" SOURCE "DH0:Work" TARGET "DF1:" EVERY 120 PRUNE MAXPRUNE 5
SNAPSHOT "DH0:Backups/work.lha" DATED
LOG "RAM:OasisSync.log"
BUFFER 32
TOLERANCE 2
PRIORITY -5
```

`EXCLUDE` and `SNAPSHOT` belong to the `JOB` above them. A mistake in the file is reported with its line number (by `DRY`
and in the log) and never stops the other jobs.

## Snapshots with LhA

`SNAPSHOT "DH0:Backups/work.lha" [DATED]` under a job packs that job's **target** with your own LhA after a run that changed
something. `LHA "path"` names the program (default `C:LhA`). LhA is separate shareware and is not included, and OasisSync has
no compressor of its own.

- The archive is built under `~osyncsn.lha` beside its final place and renamed into place only when LhA finished and no STOP
  arrived. A failed or abandoned snapshot never leaves a half archive and never touches the previous one.
- `DATED` adds `-YYYYMMDD-HHMM` to the name (`work-20261209-1430.lha`). Old archives are **never deleted** by OasisSync.
- No LhA: the snapshot is skipped with a log line and the mirror stands (status 5). The archive's drawer must exist and
  must not lie inside the target.
- While LhA runs the daemon is inside it: commands wait (a `STATUS` is answered when LhA ends), and a `STOP` throws the new
  archive away.
- The snapshot is tested with a stand-in for LhA (`tools/fakelha.c`), not with LhA itself.

## Starting it from Workbench

Double-click the OasisSync icon: its tool types `PREFS=S:OasisSync.prefs` and `PRIORITY=-5` say where the prefs are and how
polite to be. On Workbench 2.0 and later copy the program and `WBStartup/OasisSync.info` into `SYS:WBStartup` (that icon also says
`DONOTWAIT`, so Workbench does not wait for a program that keeps running). On 1.3 put the `Run` line into the startup-sequence.
If the icon cannot start the daemon (no prefs file, no valid `JOB`) there is no console to print on, so the reason is written to
the log file of the prefs, or to `RAM:OasisSync.log`.

## Known limits

No FAT handler on Kickstart 1.3 (CrossDOS or FAT95 needed); no two-way sync; no native LhA writer; a snapshot waits for LhA and
cannot be interrupted; not tested on real hardware, on a real FAT stick or with the real LhA. See SPEC sections 1, 10 and 12.

## Building from source

`./build.sh` (needs Docker with `amigadev/crosstools:m68k-amigaos`, and Python 3) builds `build/oasissync` and its icon.
`./release.sh` builds `dist/oasissync.lha` and `dist/oasissync.readme` and runs `tests/check-release.sh`; it refuses without
`docs/media/Screenshot.png` or while the readme is a draft.

## Testing

Host tests (`tests/run-host.sh`: decision function, prune brake, error mapping, prefs parser, snapshot names, IPC and schedule,
banned calls, shared files) and boot-disk tests on WinUAE KS1.3 and KS3.1 (`./testsync.sh ks13|ks31 [--suite daemon|snap|...]`,
checked on the PC by `tools/check*.py`). `tools/wbdemo.sh` runs the real Workbench double-click test on a scratch copy of
your own Workbench disk (nothing of it is stored here). Results and decisions: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Repository layout

```
src/            C sources (engine, daemon, prefs, log, snapshot, shared Oasis files)
tests/          host tests, check-release.sh, banned-call check
tools/          testsync helpers, mkicon.py, fakelha.c (LhA stand-in), wbclick.c, wbdemo.sh, arttopng.py
art/            icon art (ASCII, mkicon.py turns it into .info files)
examples/       OasisSync.prefs
docs/           SPEC.md, DEVELOPMENT.md, OASIS-PATCH.md, media/
OasisSync.readme  Aminet readme
```

## Credits and license

OasisSync was written by Paul Seibert, &copy; 2026 Desert Palms Software. It is the partner of [Oasis](https://github.com/PaulSeibert/amiga-oasis), the two-pane file manager: Oasis moves files by hand, OasisSync repeats the chore.

OasisSync is **freeware**. See [LICENSE](LICENSE) for the terms. In short: free to use and to copy
unchanged, including on Aminet, cover disks and collections; no warranty.

Built with [bebbo's amiga-gcc](https://github.com/bebbo/amiga-gcc) and libnix,
[amitools](https://github.com/cnvogelg/amitools) and LHa for UNIX, and tested in
[WinUAE](https://www.winuae.net/). Amiga is a trademark of its respective owner.

### More from Desert Palms Software

- [Oasis](https://github.com/PaulSeibert/amiga-oasis) - two-pane file manager (Aminet `util/dir/oasisfm`)
- [SysMon](https://github.com/PaulSeibert/amiga-sysmon) - live system monitor (Aminet `util/moni/sysmon-dps`)
- [Dowser](https://github.com/PaulSeibert/amiga-dowser) - disk inspector and rescue tool (Aminet `disk/salv/dowser`)
- [Rubiksaver](https://github.com/PaulSeibert/amiga-rubik-screensaver) - self-scrambling cube screensaver (Aminet `util/blank/rubiksaver`)
- [Saddle](https://github.com/PaulSeibert/amiga-saddle) - rotating wireframe saddle demo (Aminet `demo/misc/saddle`)

Everything above is freeware for the classic Amiga, Kickstart 1.3 and up.

<p align="center">
  <img src="docs/media/dps_logo_amiga.png" alt="Desert Palms Software" width="144">
</p>
