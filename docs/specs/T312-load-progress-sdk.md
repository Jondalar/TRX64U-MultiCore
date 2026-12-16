# T312 — The SDK shows progress while a core loads a large file (a file action, a media mount, the restore at start)

**Status:** IN PROGRESS (2026-12-16, D2). D1-D6 decided; the SDK side is built on branch `t312-load-progress` (§5); open: the GameBoy cores' libraries (§4), the board test.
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

- **The libraries of the GameBoy cores.** This spec builds the SDK side (record, base, menu, boot screen, docs). The GBA/GB libraries answer `SLOT_MORE`
  and set `job = true` on their `Play` action in the GameBoy repository, against an SDK of base 4.2; until then they load in one call, as before (S5).
- **No `job` on a library's `LibFileActionDecl`.** The struct is not changed (that would be a change of a `Lib*Decl`); an action a library declares runs in one call.
- **No title change.** The page of the job keeps its title (the action's label, `Load config` for a config): `MenuCtl::title` is shared screen code (D2).

## §5 While building

- **Record (S1).** `job = true` is bit 3 of a file action's flags (`tools/descrec.py` `file_actions`, `coreapp/src/descrec.cc`), `FileAction::job` (`desc.h`).
  Refused with `ask`, `repeat_op` or `show` by the tool, by the reader (`fl & 8` with `fl & 6` or an ask word) and by `desc_check.cc`; `[[media]]` has no key.
- **`SLOT_MORE` = `0x4D4F5245` (S3).** The ASCII of `MORE`. Safe: `hookhost.cc` `s_mount` passes it on only while the caller set `CoreCtx::job_step`; every
  other non-zero answer, and `SLOT_MORE` without `job_step`, is the failure 1 as before. A library's failure codes are 1, -1 or a negative `OPE_*`; no byte count
  or code of the existing libraries reaches 1.3e9. `MountSlots::steps` (appended, `desc.h`) is true for a hooks library's slots only, so an engine compiled into
  the app never gets `job_step` in a restore (the Neo Geo's operations read the flag).
- **Base API 4.2.** SDK 0.6.1 to 0.6.3 shipped base 4.1 (`coreapp/api_lock.toml` 4.1 is now `released = true` at its 0.6.3 hash); `SLOT_MORE` changes the public
  header `core_hooks.h`, so it is 4.2 (`U2A_BASE_MINOR` 2, `coreapp/version.toml`). A library answers `SLOT_MORE` only while `job_step()` is true and
  `api->abi_minor >= 2`; on base 4.1 it loads in one call. A record with the flag is refused by a 4.1 reader; record and base ship together in a `.cor`.
- **The restore at the start (S3, D3, D5).** `mediamounts.cc` `mount_restore` steps a stepping engine slot only when there is a screen (`BootUi`); without one
  (`mounts_restore(c, 0)`) one call. Between two calls: `ui->message("Loading", "<file>: <pct>%\n\n<- cancels")`, `ui->tick()`, then `ui->keys()`. `<file>` is the
  last part of the path the library reports, else of the spec. `ui->clear()` once at the end. `job_step`, `job_cancel`, `job_pct`, `job_path` are cleared after the slot.
- **`BootUi::keys(leave, cancel)` (D4).** One read of the keys for both questions (the board's `BoardUi` drains `getch_nowait` once); the default asks
  `leave_asked` and never cancels. `boot_cancel_key`: the C64's left arrow (0x60) and ESC.
- **Cancel at the start (S4, D4).** After <- every later call carries `job_cancel` (the library's `job_cancelled()` clears it); a slot that is loaded anyway is
  ejected. The note is `<slot>: not mounted (cancelled)` (a start with a config: `<spec> (cancelled)`). The stored `Mount` key stays, as for a missing medium: the
  next start tries again.
- **Stepped `config.load` (S3a, D6).** `config_load(c, name, msg, msglen, more)`: stepped only with `more` and `job_step` (the menu's job; `op_load` passes
  `&o.more`). On `SLOT_MORE` it returns 0 with `more`, keeps its state (`s_cl`: name, path, slot, notes, count, `was_ready`) and the slots; `mounts_ready` stays
  false and `media_restoring` true from the first call to the last (no slot is stored into the old file, no mount resets, `program_sync` waits). The settings
  rebind, `boot_apply_settings` and the reset follow the last chunk. While a load waits, any other call (another name, or not stepped) is refused with a sentence.
  Without `job_step` it is the load of before, in one call (a `SLOT_MORE` it did not ask for cannot reach it; were it to, it loops to the end). `c->job_path` is set
  to the spec's path for the row until the library reports its own.
- **Cancel of a config (D4, decided here).** The slot being loaded is empty (ejected if the library finished anyway); the slots before it keep what the config gave
  them, the slots after it are not touched; the settings are not rebound, `c->config` is unchanged, nothing is reset. With `Persist medium mounts` the run's own
  file gets what is mounted now (as for any mount). Message: `Config "<name>": cancelled. <slot> is empty, the settings are the ones of this run, the core was not reset`.
  So the config is never half applied: its settings and its reset come only with its last medium.
- **The menu (S1, S2, S3a, D5).** `MenuCtl` remembers the kind of its job (`JOB_TASK`, `JOB_ACTION`, `JOB_CONFIG`) and, for a load, a copy of the action
  (`job_act_`, its label kept) and its asked value; `start_load` builds the job's Task (`job_load_`) and calls `start_job` bare. `tick` calls the action's operation
  with its file (`m_run_bound`) or `config.load` with the name. Row: `Loading <file>` (the reported path, else the job's file or config name), the percentage, the
  bar alone; status `<- cancels` at the start and after every `more`. End: after <- `Cancelled: <label>` and no close; else as the action without job (the folder of
  the file, `<label>: <file>`, a prompt the operation asked for; a config: its message), then `closes_menu` closes (a config always: it reset the core). The other
  jobs' texts are unchanged. `pend_begin`/`pend_end` wrap the whole job: `run_action` skips `pend_end` while an action's job runs, the job's end calls it.
- **The config pick.** `Load config...` runs as the job only when the core's slots step (`mount_slots->steps`); a core whose slots are compiled in keeps the direct
  call and its `R_CLOSE` (the Amiga's and the Apple's tests unchanged).
- **Controls.** The repository allows negative controls only for flash and persistence tests (T174 D5.4, `ci/controls.allow.d/coreapp.allow`). The stepped restore
  and the stepped config load are persistence (stored mounts): controls `mme_step_pass`, `mme_step_cancel`, `mme_step_config`, `mme_step_config_cancel`
  (`tests/coreapp/run.sh`, allowed by `mme_.*`). The menu's job (`test_loadjob`) and the record (`test_descrec.py`, `test_deckeys`) are not persistence and have
  none; each has a contrast case that must differ (the action without job, the damaged flags).
