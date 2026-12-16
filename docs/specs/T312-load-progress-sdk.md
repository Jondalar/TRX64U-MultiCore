# T312 — The SDK shows progress while a core loads a large file (a file action, a media mount, the restore at start)

**Status:** IN PROGRESS (2026-12-16, D2). Design questions open (§2, with Alex).
**Repo:** TRX64U-MultiCore — the description record (`tools/descrec.py`, the record's flags), the base of the core app (the menu's
stepped operation, the media mount, the restore of stored mounts at start), the SDK package (`app/sdkpkg/api.md`), the manual. Generic
for every core (T192 D24: no per-core code).
**Issue:** [#360](https://github.com/Jondalar/TRX64U-MultiCore/issues/360)
**Number:** T312 (registry: `TODO.md`).
**Origin:** the GameBoy session's audit A39 (the GBA core: a 16 MiB `.gba` loads into DDR2 with the menu frozen and no sign of life),
recorded as out of scope in T298 §4 ("not planned; a wish of the GameBoy session, to be decided separately"). Alex chose a change of the
SDK over a per-core workaround (a `[[task]]` as the NeoGeo core has it); confirmed to the main session 2026-12-14 (translated): "Yes,
when we have 0.3.3, then right away that."
**Depends on:** T298 (a hooks core that needs a program), the stepped operation of `[[task]]` (`job = true`, api.md 4.14.9 `job_step`,
4.14.11 `job_progress`).
**Milestone:** M3.

---

## §1 The problem

- **P1 Only a task can be a job.** `job = true` exists on a `[[task]]` only (`tools/descrec.py:949-968`, flag bit 2): the menu then calls
  the operation while it answers `more`, with the progress line and a cancel. A `[[filetype.action]]` takes no `job` key
  (`tools/descrec.py:1004`), a `[[media]]` neither (`tools/descrec.py:985`).
- **P2 Three paths load the same file without a sign.** In a core with one program slot (the GameBoy cores) the file is loaded by the
  Library's file action ("Play"), by the media slot's mount, and by the base when it restores the stored mount at start. All three end in
  the core's same load function; none shows progress, and the restore at start runs before the menu is open.
- **P3 Cancel.** A cancelled load must leave the slot empty; under T298 a core that needs a program then stays held.

## §2 Scenarios

To be written with the design (one question at a time with Alex).

## §3 Decisions

- **D1 (Alex, 2026-12-14):** an SDK change, not a per-core workaround; built right after release 0.3.3.
- **D2 (Alex, 2026-12-16):** built now, in parallel with T239.6 ("Jetzt parallel"), by the GameBoy session on branch `t312-load-progress` from `integration`. Its files: `tools/descrec.py`, the core app base's paths of the file action, the media mount and the restore at start (`coreapp/src`), the SDK API doc, the manual's section and this spec; not `host/app/` and not the shared screen and pattern code (T239.6's).

## §4 Out

## §5 While building
