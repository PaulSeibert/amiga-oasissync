<p align="center">
  <img src="docs/media/dps_logo_amiga.png" alt="Desert Palms Software" width="288">
</p>

<h1 align="center">OasisSync</h1>

<p align="center">
  <b>A quiet background folder mirror for the classic Amiga, Kickstart 1.3 and up.</b><br>
  Freeware by Paul Seibert &middot; &copy; 2026 Desert Palms Software
</p>

> **Status: specified, not yet implemented.** The contract is [docs/SPEC.md](docs/SPEC.md).
> Nothing below has been built or measured yet; the README will be rewritten with screenshots,
> measured sizes and download links when 1.0 ships.

---

OasisSync keeps one drawer up to date from another: a one-way **mirror** that copies what is new
or newer, never deletes unless told to, never writes to the source, and sleeps between jobs. It
is the companion to [Oasis](https://github.com/PaulSeibert/amiga-oasis), the two-pane file manager.

## Contents

- [Features](#features)
- [Download and install](#download-and-install)
- [Using OasisSync](#using-oasissync)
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
- Command port `OasisSync.port` (used by an Oasis 1.1 menu).
- Optional LhA snapshot using your own LhA.

## Download and install

Not released yet. The release will ship `OasisSync.lha` (also on Aminet, `util/dir`),
`OasisSync.readme` and a boot disk image.

## Using OasisSync

`OasisSync START` (from the startup-sequence: `Run >NIL: OasisSync START`), then `NOW`, `DRY`,
`STATUS`, `PAUSE`, `RESUME`, `ABORT`, `RELOAD`, `STOP`. Settings: `S:OasisSync.prefs`.

## Known limits

No FAT handler on Kickstart 1.3 (CrossDOS or FAT95 needed); no two-way sync; no native LhA writer;
not tested on real hardware. See SPEC sections 1 and 12.

## Building from source

`./build.sh` (needs Docker with `amigadev/crosstools:m68k-amigaos`, and Python 3).
Not buildable until milestone M1 lands source in `src/`.

## Testing

Boot-disk tests with a host folder as `Work:`, checked on the PC by `tools/checksync.py`
(planned, SPEC section 11).

## Repository layout

```
src/            C sources (milestone M1 onward)
tests/          host tests (test_decide.c) and boot-disk scripts
tools/          mkicon.py, checksync.py (planned)
art/            icon art (placeholders until M4)
docs/           SPEC.md, DEVELOPMENT.md, media/
OasisSync.readme  Aminet readme (draft)
```

## Credits and license

Freeware. See [LICENSE](LICENSE).

<p align="center">
  <img src="docs/media/dps_logo_amiga.png" alt="Desert Palms Software" width="144">
</p>
