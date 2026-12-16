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

- **S1 Play in the Library.** A file action with `job = true` (`[[filetype.action]]`, flag bit 3) runs as the menu's job: the menu calls
  its operation again while it answers `more` (`ctx.job_step()` true, api.md 4.14.9), the job's row says `Loading <file name>` with the
  percentage the operation reports (`ctx.job_progress`) and the bar, the status line says `<- cancels` (D5). When the operation is done,
  `closes_menu` closes the menu, as a task's job does (`MenuCtl::tick`).
- **S2 The media slot's mount.** A `[[media]]` entry mounts through the file action its `mount` names (the GameBoy cores: `mount = "Play"`),
  so a job action is a job there too: S1's row and cancel. `[[media]]` takes no `job` key of its own.
- **S3 The restore at start.** While the base restores the stored mounts (`CTX_MEDIA_RESTORING`), `ctx.job_step()` is true inside a hooks
  library's `slot_mount`: the library loads one chunk, reports `ctx.job_progress`, and returns `SLOT_MORE` (a new value, base 4.2) to be
  called again. The base shows `Loading <file name>: <pct>%` on the boot screen's message (`BootUi::message`), its last line `<- cancels`,
  and runs the board's tick between two calls (`BootUi::tick`). A library of an older SDK never sees `job_step()` true there and loads in
  one call, as before; a base of an older SDK never sets it.
- **S3a A config loaded in the menu (D6).** `config.load` (`mediamounts.cc` `config_load`) mounts the config's slots with the same `slot_mount`; the menu runs it as its job, so `job_step()` is true there too and a `SLOT_MORE` makes `config.load` answer `more`. The row says `Loading <file name>`; the reset at the end follows the last chunk.
- **S4 Cancel (D4).** <- sets the job's cancel: the operation (or `slot_mount`) reads `ctx.job_cancelled()`, lets go of the partial load,
  leaves the slot empty and answers done. In the menu the status line says `Cancelled: <label>`; at start the restore notes the slot as
  not mounted (cancelled). A core with `needs_program` is then held and the menu opens at its Library (T298).
- **S5 Without job.** A file action without `job` and a `slot_mount` that never answers `SLOT_MORE` run as today: one call.

## §3 Decisions

- **D1 (Alex, 2026-12-14):** an SDK change, not a per-core workaround; built right after release 0.3.3.
- **D2 (Alex, 2026-12-16):** built now, in parallel with T239.6 ("Jetzt parallel"), by the GameBoy session on branch `t312-load-progress` from `integration`. Its files: `tools/descrec.py`, the core app base's paths of the file action, the media mount and the restore at start (`coreapp/src`), the SDK API doc, the manual's section and this spec; not `host/app/` and not the shared screen and pattern code (T239.6's).
- **D3 (Alex, 2026-12-16):** the progress shows on all three paths: the Library's file action ("Play"), the media slot's mount in the menu, and the restore of the stored mount at start (the boot screen's message, `BootUi::message`, as the folder mount has it, `coreapp/src/mediamounts.cc` `mount_spec`; no change to the shared screen code).
- **D4 (Alex, 2026-12-16):** the load can be cancelled with <- on all three paths, the menu's cancel key of a job. A cancelled load leaves the slot empty (P3); a core that needs a program (T298) then stays held and the menu opens at its Library.
- **D5 (Alex, 2026-12-16):** the progress says `Loading <file name>`, the percentage at its right and the bar under it (the job's row, `MenuCtl::job_text`); the cancel key stands apart, `<- cancels` in the status line at the bottom, not in the progress text (Alex: "Kann doch unten in der Statuszeile stehen"). On the boot screen, which has no status line, it is the message's last line.
- **D6 (Alex, 2026-12-16):** a config loaded in the menu shows the progress too. It is the same mount as the restore at start (a config holds the slot's `Mount <slot>=<spec>` as the core's own settings file does, T198), only called from the menu: S3's stepped `slot_mount`, shown as the menu's job (S1's row and cancel).

## §4 Out

## §5 While building
