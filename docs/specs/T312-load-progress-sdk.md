# T312 — The SDK shows progress while a core loads a large file (a file action, a media mount, the restore at start)

**Status:** IN PROGRESS (2026-12-16, D2). D1-D7 decided; the SDK side is built on branch `t312-load-progress` (§5); open: the GameBoy cores' libraries (§4), the board test.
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
- **S3a A config loaded in the menu (D6).** The menu's job calls `config.load_job` (`mediamounts.cc` `config_load_job`), which mounts the config's slots with the same `slot_mount` and `job_step()` true, and answers `more` on a `SLOT_MORE`. The row says `Loading <file name>`; the reset at the end follows the last chunk. `config.load` (REST, a key, a library) never steps.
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
- **D7 (Alex, 2026-12-16):** a cancelled config load stores nothing; the file the run is bound to stays as it was ("Ja, unverändert").

## §4 Out

- **The libraries of the GameBoy cores.** This spec builds the SDK side (record, base, menu, boot screen, docs). The GBA/GB libraries answer `SLOT_MORE`
  and set `job = true` on their `Play` action in the GameBoy repository, against an SDK of base 4.2; until then they load in one call, as before (S5).
- **No `job` on a library's `LibFileActionDecl`.** The struct is not changed (that would be a change of a `Lib*Decl`); an action a library declares runs in one call.
- **No title change.** The page of the job keeps its title (the action's label, `Load config` for a config): `MenuCtl::title` is shared screen code (D2).

## §5 While building

- **Record (S1).** `job = true` is bit 3 of a file action's flags (`tools/descrec.py` `file_actions`, `coreapp/src/descrec.cc`), `FileAction::job` (`desc.h`).
  Refused with `ask`, `repeat_op` or `show` by the tool, by the reader (`fl & 8` with `fl & 6` or an ask word) and by `desc_check.cc`; `[[media]]` has no key.
  `job` is a `[[filetype.action]]`'s only (api.md 6.8.7): on a `[[filetype.inner]]` the tool refuses the key, `tools/descrec.py` `parse_desc` and `descrec.cc` refuse
  a record whose inner action has the flag, `desc_check.cc` refuses it too. The inner actions run through `start_action`, never `start_load`: a job there was never built.
- **`SLOT_MORE` = `0x4D4F5245` (S3).** The ASCII of `MORE`. Safe: `hookhost.cc` `s_mount` passes it on only while the caller set `CoreCtx::job_step`; every
  other non-zero answer, and `SLOT_MORE` without `job_step`, is the failure 1 as before. A library's failure codes are 1, -1 or a negative `OPE_*`; no byte count
  or code of the existing libraries reaches 1.3e9. `MountSlots::steps` (appended, `desc.h`) is true for a hooks library's slots only, so an engine compiled into
  the app never gets `job_step` in a restore (the Neo Geo's operations read the flag).
- **Base API 4.2.** SDK 0.6.1 to 0.6.3 shipped base 4.1. `coreapp/api_lock.toml` 4.1 is `released = true` at `aaaf2d64…`, the hash the published sdk-0.6.3
  carries (its VERSION, commit `4bcf94c0`) and the base `6fad73777` gives (`sdk_api.py update` on that tree); `tour.h` and `coretour.h` shipped under 4.1 in that
  state. 4.2 changes `core_hooks.h` (`SLOT_MORE`), `libfmt.h` (`U2A_BASE_MINOR` 2) and `ops.h` (`OpResult::queue_full`, third review 2: in the padding after `msg`, so
  `OpResult` keeps the size, 508 bytes, and the member offsets of 4.1: `more` 4, `msg` 5, `ndata` 248, `data` 252, with `queue_full` at 245. One `static_assert` on
  the size and these offsets sits in `exec.cc`, which the rv32 image and the Mac tests both build, so `ops.h` and the lock hash stay as they are; fourth review 1);
  every other public header is as in 4.1. A library answers `SLOT_MORE`
  only while `job_step()` is true and `api->abi_minor >= 2`; on base 4.1 it loads in one call. A record with the flag is refused by a 4.1 reader; record and base
  ship together in a `.cor`.
- **The restore at the start (S3, D3, D5).** `mediamounts.cc` `mount_restore` steps a stepping engine slot only when there is a screen (`BootUi`); without one
  (`mounts_restore(c, 0)`) one call. Between two calls: `ui->message("Loading", "<file>: <pct>%\n\n<- cancels")`, `ui->tick()`, then `ui->keys()`. `<file>` is the
  last part of the path the library reports, else of the spec. `ui->clear()` once at the end. `job_step`, `job_cancel`, `job_pct`, `job_path` are cleared after the slot.
- **A load that makes no progress (review 13, second review 2).** `StepWatch` (`mediamounts.cc`, `STEP_STALL_MAX` 256) counts `SLOT_MORE` answers in a row in which the
  reported progress does not change: neither `CoreCtx::job_pct` nor `CoreCtx::job_path` (`ctx.job_progress(pct, path)`). Any change starts the count again, so a
  percentage that starts again from 0 for a second file or phase, or a path that names the next phase, is progress; a library that works on after 100 % reports that
  work so (api.md 9.7.11.1). After 256 the base cancels as <- does; after 256 more with the cancel it calls no more and ejects the slot. The restore notes
  `<slot>: not mounted (stopped: no progress)`, a config ends as `Cancelled: Load config (no progress)`. Only the stepped `slot_mount` has this bound (a file action's
  job has none, below). An operation that ignores the cancel and finishes is reported `Cancelled: Play` with the game loaded, as a task's job is.
- **`BootUi::keys(leave, cancel)` (D4).** One read of the keys for both questions (the board's `BoardUi` drains `getch_nowait` once); the default asks
  `leave_asked` and never cancels. `boot_cancel_key`: the C64's left arrow (0x60) and the USB keyboard's ESC (`KEY_ESCAPE`), so USB ESC cancels the load.
  `mount_restore` reads `keys` only between two chunks of a stepping slot. A held RUN/STOP repeats there as `KEY_BREAK`: it is no cancel key, and `leave` is
  not acted on (the ROM wait, `boot_start` step 4, is the only place that asks it, and it is over before `mounts_restore`). F10, SCROLL LOCK and the Menu key
  pressed during such a load are drained with the rest, so they no longer open the menu once the core runs (before, they stayed queued for the run loop,
  `run.cc`); the case's menu button (`hw_menu_button_pressed`) is not a queued key and is not read here.
- **Cancel at the start (S4, D4).** After <- every later call carries `job_cancel` (the library's `job_cancelled()` clears it); a slot that is loaded anyway is
  ejected. The note is `<slot>: not mounted (cancelled)` (a start with a config: `<spec> (cancelled)`). The stored `Mount` key stays, as for a missing medium: the
  next start tries again.
- **The config job (S3a, D6, review 2).** `CoreCtx::menu_op` cannot tell the menu's own call: `MenuOpScope` raises it on the menu's task before the call is
  queued, so an operation queued ahead of it (REST) runs with `menu_op` up. So the job has an operation of its own, `config.load_job` (`CONFIG_JOB_OP`, args `name`,
  `next`, `token`), which `MenuCtl::tick`'s `JOB_CONFIG` calls; `config.load` (`config_load`) clears `job_step` around its mounts and loads in one call (2c).
  `config_load_job` sets `job_step` itself, and `tick` does not raise it for a `JOB_CONFIG` (second review 5: raised there, an operation queued ahead of the job's call
  ran stepped; `tick` raises it for a file action's and a task's job only). It is up only around a slot's mount (`config_mount` in `config_slots` and
  `config_resume`, the loop of `config_cancel_slot`): `config_load_job` clears it for the rest of the call, whoever calls, so the write-back before the slots
  (`media_writeback`, a library's `media_pending`/`media_flush`, third review 5), an eject, and the reset after the last slot (`config_finish`, `boot_cold_reset`: the
  write-back again, `init`, `boot_apply_settings`, `release`; fourth review 2) run with `job_step()` false. `test_corelib` checks it after the first call, after the
  last next call and for a first call whose slot loads in one chunk. `next` false starts the load; true continues the one that waits, under that name only.
  On `SLOT_MORE` it returns 0 with `more`, keeps its state (`s_cl`: name, path, slot, notes, count, `was_ready`) and the slots; `mounts_ready` stays false and
  `media_restoring` true from the first call to the last (no slot is stored into the old file, no mount resets, `program_sync` waits). The settings rebind,
  `boot_apply_settings` and the reset follow the last chunk. While a load waits, `config.load` is refused with a sentence, and so is `config.save` (second review 4:
  `config_save` asks `config_drop_due` first, then refuses with `The config "<name>" is being loaded. Save when it is in, or cancel it.`; a REST save would otherwise
  write the half-loaded slot into the named config; control `mme_cfg_save_waits`); a new job (`next` false) cancels the waiting load first. `c->job_path` is set to
  the spec's path for the row until the library reports its own.
- **Only the menu calls `config.load_job` (second review 1, third review 3).** The operation is registered as any other (`GET /v1/ops` lists it), so `op_load_job` refuses every
  call that is not the menu's: `OPE_FAILED`, `config.load_job is the menu's job; use config.load`, unless `CoreCtx::menu_open` (set by the run loop while the menu is on
  the screen, `run.cc` `open_menu`/`close_menu`; `MenuCtl::pump`, and with it `tick`, runs only then) and `CoreCtx::menu_op` are both up and the call carries the
  job's token (below). `POST /v1/ops` runs on the
  REST task and the remote UI's `op` intent through `rest_op_exec` on the UI task, both outside `MenuOpScope`; a library outside an operation the menu called finds
  `menu_op` down too. Refused, the call touches nothing: no write-back, no slot, the person's waiting load goes on (`test_loadjob`: the menu closed; the menu open with
  the job waiting and a first and a next call from another door). `menu_op` does not tell the menu's own call: a call queued on the executor just ahead of it, or just
  behind it, runs with `menu_op` up (the executor, `run.cc` `executor.start("Core ops", 0, ...)`, runs at the UI's priority and takes the next request before the menu's
  task leaves `~MenuOpScope`), and so does a library's operation the menu called; as a first call it would cancel the person's load and start its own, which would wait
  with `media_restoring` up until the menu closed. Closed by a token (third review 3): `MenuCtl::start_load` asks `config_job_token` (`mediamounts.cc`: a counter mixed
  with `CoreIo::now_ms`, never 0) for every config job and `tick` passes it as the third argument, `token` (`ARG_INT` 0 to 0x7FFFFFFF); `op_load_job` takes only the
  newest token. A call without the argument is refused by the registry (`OPE_ARG`, `"token" is missing`), one with another token by the operation as above
  (`test_loadjob`: `menu_op` raised as while the menu's call runs, a first and a next call with token 0 and one without it, the person's load goes on). Each check
  refuses on its own (fourth review 4): with the newest token the menu closed (`menu_op` up) and no call of the menu under way (the menu open); with both up a token
  that is not 0 and not the job's.
- **A config job that is abandoned (review 2).** Every way out goes through the cancel path (`config_cancel_slot`: the slot's mount with `job_cancel`, at most
  256 times, then `config_cancelled`): (a) a tick whose call the executor did not queue (its queue is full: `OPE_BUSY` with `OpResult::queue_full`) did not run;
  `tick` keeps the job and calls again at the next pass (for every kind of job since the second review, 3, below; only on that flag since the third review, 2). Any other failure ends the job; `config_load_job` leaves no load waiting when it fails, and
  `tick` calls `config_load_abandon` as a net, which `config_drop_due` acts on. `config_load_abandon` runs on the menu's task without the lock: a flag it sets after
  the load it was meant for has ended stays, and would drop the next healthy load at its first `mounts_pass`; `config_begin` clears it (second review 7). The other
  flags of a waiting load: `s_cl.dropped` is cleared by every first call; `cancel`, `stalled` and the `StepWatch` start again where a slot's first `SLOT_MORE` starts a run
  (`config_slots`). No unit test for the flag: the race needs the menu's task and the executor at once. (b) The menu closed (a library's `exit_to_machine`, the
  pump's close): `MenuCtl::tick` runs only while the menu is open, so `config_drop_due`, asked first by `mounts_pass` (writeback.poll) and by every config call, drops
  a waiting load once `c->menu_open` is down. The job's next call (the menu opened again) answers cancelled with the reason (`the menu closed`). (c) `config.load`
  from another door never steps (above).
- **Cancel of a config (D4, D7).** The slot being loaded is empty (ejected if the library finished anyway); the slots before it keep what the config gave them,
  the slots after it are not touched; the settings are not rebound, `c->config` is unchanged, nothing is reset. Nothing is stored (D7): the one place is
  `mediamounts.cc` `config_cancel_store`, called by `config_cancelled`. No `store_all`, no slot written, with `Persist medium mounts` on or off; the marks a library
  set for the slots the load went through (`mounts_dirty`) are cleared, or the next `mounts_pass` would store them. `config.load_job` returns the outcome explicitly
  (`o.data[0]`, `CONFIG_JOB_CANCELLED` or `CONFIG_JOB_LOADED`): a cancel the library takes one call late (the cancel flag already down) is still a cancel (review 5).
- **The text of a config's cancel (second review 6).** One short line: `config.load_job` answers the reason only, `""` after <-, `no progress` (`StepWatch`),
  `the menu closed` or `the job ended` (a load `config_drop_due` dropped; the second never reaches the screen, its job is over), `stopped` (a next call whose load waits
  no more for another reason); the menu says `Cancelled: Load config` or `Cancelled: Load config (<reason>)` (`load_end`). The details go to the console, as the
  restore's do: `[core] config <name>: not loaded (cancelled|the load made no progress): <slot> is empty, the slots before it keep what the config gave them, the
  settings are this run's, nothing is stored, the core was not reset` (`config_cancelled`) and `[core] config <name>: the load that waited is dropped (<reason>)`.
  It fits the status line at 480p, from the code: 480p is 640 x 480 (`app/video/videomode.cc` `video_active_size`), a canvas of its own size (`app/video/trxcanvas.h`
  `trx_canvas_for`) in the compact layout (`trx_compact`: narrower than 960) with a rail of 124 (`app/view/trxview.cc` `metrics_apply`), so `trx_content_w()` is 516
  and the status line 480 pixels wide (`screens.cc` `hint_make`: `trx_content_w() - 2 * X0`, X0 18; `ui.cc` `status_extra`: `- 2 * space_lg`, 18). The line is not
  cut: a longer text wraps onto lines above it (`LV_LABEL_LONG_MODE_WRAP`, `ui_note_extra_h`). The longest text is `Cancelled: Load config (the menu closed)`, 40
  characters: 294 pixels in the panel skin's caption font (Montserrat 14, the sum of the glyphs' advance widths in `lv_font_montserrat_14.c`, kerning left out) and
  320 in the terminal skin's (unscii 8, 8 pixels a character): one line. The text before reached about 190 characters, about 1,350 pixels: three lines. No emulator
  picture taken.
- **The menu (S1, S2, S3a, D5).** `MenuCtl` remembers the kind of its job (`JOB_TASK`, `JOB_ACTION`, `JOB_CONFIG`) and, for a load, a copy of the action
  (`job_act_`, its label kept) and its asked value; `start_load` builds the job's Task (`job_load_`) and calls `start_job` bare. `tick` calls the action's operation
  with its file (`m_run_bound`) or `config.load_job` with the name and `next`. Row: `Loading <file>` (the reported path, else the job's file or config name), the
  percentage, the bar alone; status `<- cancels` at the start and after every `more`. End: after <- `Cancelled: <label>` and no close; a config's cancel (by its
  outcome, not by the key) says `Cancelled: Load config` with its reason in brackets when it has one (above), a file action's cancel its message after a full stop,
  as a task job's cancel carries its reason (review 8); else as the action without job (the folder of the file, `<label>: <file>`, a prompt the operation asked for; a config: its message), then `closes_menu` closes (a config always, it reset the core),
  only when `closable()` (a core that needs a program and has none keeps the menu). The other jobs' texts are unchanged. `pend_begin`/`pend_end` wrap the whole
  job: `run_action` skips `pend_end` while an action's job runs, the job's end calls it. A call the executor did not queue (its queue was full, `exec.cc`
  `Executor::call`: the handler did not run) is made again at the next pass for every kind of job (second review 3; before, a file action's job ended red and the
  library kept its partial load). Only that refusal (third review 2): `Executor::call` clears `OpResult::queue_full` on every call and sets it on its queue-full path,
  and `tick` retries on `OPE_BUSY` with the flag only. A handler's own `OPE_BUSY` (`apphost.cc` `AppHost::request` for `app.open`, the diag core's `portdiag.cc`
  `start`, a hooks library's operation that refuses so) ends the job red with its message, as any failure and as before T312 (`test_loadjob`: Play's operation
  answers `OPE_BUSY`, with and without the executor; the queue-full case still retries). `tick` clears the flag before its call, so a call that never reaches the
  executor (no executor, a binding refused) is no full queue.
- **A file action's job has no step bound (second review 10).** `StepWatch` guards only the stepped `slot_mount` (the restore, the config job). A file action with
  `job = true` (S1, S2) is called by `MenuCtl::tick` while it answers `more`, without a bound, as a task's job (`[[task]]` `job = true`) always was; <- is the way out.
- **The screen (R12).** No new screen element: the job's row is the existing job row (`MenuCtl::job_text`, drawn by the busy page as a task's job is), its status
  line the existing one. The page keeps its title (§4).
- **Remote clients (review 9).** `MenuCtl::dialog()` gives a remote client the status line while busy (`<- cancels`); the progress itself reaches it through
  `uiapp.cc` `jobs()` (row 0's text `Loading <file>`, the percentage, done/total), as for every job. Intended: `dialog()` is outside the job paths T312 may touch.
- **The config pick.** `Load config...` runs as the job only when the core's slots step (`mount_slots->steps`); a core whose slots are compiled in keeps the direct
  call and its `R_CLOSE` (the Amiga's and the Apple's tests unchanged).
- **Known and open, not new (third review 4): `job_step` raised before a file action's or a task's call is queued.** For a `JOB_ACTION` and a `JOB_TASK`
  `MenuCtl::tick` raises `CoreCtx::job_step` on the menu's task before the call is queued (as for a task's job since T122), so an operation queued on the executor
  ahead of it (REST, which calls once and does not follow `more`) runs with `job_step()` true: `newdisk.cc` `op_create` begins the image and answers `more` after its
  first chunk (only a caller that does not step runs the loop to the end), `libfiles.cc` `run_job` begins a copy (or does one step of it) and answers `more` likewise,
  and a hooks library's `slot_mount` may answer `SLOT_MORE`, which `hookhost.cc` `s_mount` then passes on to a caller that does not step. Not fixed in T312; the fix
  would be the config job's (second review 5): the operation that steps raises the flag itself, or the flag travels with the call.
- **Known and open, not part of T312 (second review 8).** Neither `config_finish` nor a failed eject (`config_slot_done`) clears `CoreCtx::mounts_dirty`; only the
  cancel does (`config_cancel_store`, D7). A library that calls `ctx.mount_notify` inside `slot_mount` or `slot_eject` while a config loads leaves its mark, and once
  `config_finish` has set `mounts_ready` again and bound the settings to the config's file, the next `mounts_pass` stores the marked slot: a slot the config left empty
  because its medium is missing is written into that config's file (B.cfg), against T198 D12 ("the config itself is not changed by it"); after a failed eject (no
  rebind) the mark is stored into the file the run is still bound to. The base before T312 (`6fad73777`, `config_load`) did the same. Open.
- **Known, not fixed (coordinator 2026-12-16): a close and reopen faster than the drop.** `config_drop_due` (`mediamounts.cc`) drops a waiting config load when it finds `c->menu_open` down, and it looks only at the next `writeback.poll` (`mounts_pass`, every `WB_POLL_MS` = 250 ms) or the next config call. A menu closed and opened again in between is not seen: the machine ran briefly with the half-loaded slot, and the reopened menu's job goes on and finishes the load properly. Not worth a fix before the push; if it ever matters, a generation counter does it: `run.cc` `open_menu` counts every opening (a `CoreCtx` field), `config_begin` keeps the count in `s_cl`, and `config_drop_due` drops when the count differs, whatever `menu_open` says now.
- **Controls.** The repository allows negative controls only for flash and persistence tests (T174 D5.4, `ci/controls.allow.d/coreapp.allow`). The cancels touch
  what is stored: `mme_step_cancel` (the restore's cancel), `mme_step_config_cancel` (the config's), `mme_cfg_cancel_stores` (a `store_all` put back on the cancel
  path) and `mme_cfg_cancel_marks` (the library's marks kept) for D7, `mme_cfg_save_waits` (a `config.save` let through while a load waits) for the second review's
  item 4 (`tests/coreapp/run.sh`, allowed by `mme_.*`). The stepping itself is control flow and has none. The menu's job (`test_loadjob`) and the record (`test_descrec.py`, `test_deckeys`) are not persistence and have none; each has a contrast case that must
  differ (the action without job, the damaged flags, the inner action's own type).
