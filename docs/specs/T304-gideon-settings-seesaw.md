# T304 — Each Gideon firmware keeps its own settings, although they all share the one flash store

**Status:** BUILT on `t304-gideon-settings` (2026-12-13): S1-S6 host units and the S4 menu simulator pictures; the board steps of S1, S2 and S4 are open (Alex).
Proposed 2026-12-13 (Alex, sprint refinement 0.3.3), design decided (D1-D3).
**Repo:** TRX64U-MultiCore — the host application (`host/app/lib/`: the legacy start of a stock `.cor`, `legacy.cc`; the flash access), the host menu (the
boot menu's config overlay).
**Issue:** [#150](https://github.com/Jondalar/TRX64U-MultiCore/issues/150) (0.3.3)
**Number:** T304 (registry: `TODO.md`).
**Origin:** issue #150 (Alex, 2026-11-26). Refined 2026-12-13 (translated): "Our cores write their config into a file. All of them. But when I want to use 3.15
and 1.1.0 and then 3.16 or 4.0 from Gideon with 1.2.1 in turn, they write into the same flash store. Basically we need a -1 settings seesaw."
**Depends on:** T112/T115 (the legacy start of a stock `.cor`), T290 (the stock fast start), T152 (the flash lock leaves the config sectors alone), T240 (core folders).
**Milestone:** M3.

---

## §1 The problem

**Who.** A user who keeps several of Gideon's firmwares as stock `.cor` files and starts them in turn from the host menu: U64 3.15, C64U 1.1.0 and 1.2.1,
later 3.16 or 4.0.

**What happens today.** Every Gideon firmware keeps its settings in the config sectors of the SPI flash, 0xFE8000-0xFFFFFF (24 sectors of 4 KiB;
`host/app/lib/faststart_rec.h` `FSR_FLASH_END`, `docs/c64u-flash-layout.md`). There is one such store for all of them. Version B reads the pages version A wrote;
a page layout B does not know gives wrong or "corrupted" settings. Our own cores are not affected: each writes its settings into a file of its own.

**Parts.**
- **P1 Save.** The store a Gideon firmware left behind is kept as that core's settings, out of the flash.
- **P2 Restore.** A Gideon firmware that has saved settings finds exactly those in the store when it starts.
- **P3 First start.** A Gideon firmware without saved settings.
- **P4 Reset.** The user can start a Gideon core with its firmware's defaults, and those become its settings.
- **P5 Cost.** The start of a core that is no Gideon firmware, after one that is not either, costs nothing.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | 1.2.1 ran (a setting changed in its menu); the next start of any core writes the 24 config sectors as 1.2.1's settings file before that core starts | host unit (flash model): the file equals the sectors; board: the file exists after the next start, its size 98,304 bytes |
| S2 | P2 | 3.15 starts after 1.2.1, with a settings file of its own: the host first saves 1.2.1's store (S1), then writes 3.15's file into the sectors; 3.15 shows its own settings, then 1.2.1 again shows the setting changed in S1 | host unit; board: Alex switches 1.2.1 -> 3.15 -> 1.2.1 and sees each one's setting |
| S3 | P3 | 4.0 starts for the first time (no file): the host writes nothing into the sectors; 4.0 reads what is there; the next start saves 4.0's store as its file | host unit |
| S4 | P4 | RIGHT on a Gideon core's entry, "Start with default settings": the host saves the last core's store (D1), erases the 24 sectors instead of restoring this core's file, and starts it; the firmware shows its defaults; the next switch saves them as the core's file | host unit; menu simulator picture of the overlay row; board: the firmware shows its defaults, then keeps them after a switch |
| S5 | P5 | A start where neither the last core nor the new one is a Gideon firmware reads and writes no config sector | host unit (flash model: no access) |
| S6 | P1, P2 | Power is cut while the host writes the sectors or the file: the next start finds the old file whole (written to a temporary name, then renamed) and the store is written again from it | host unit (an interrupted write in the model) |

## §3 Decisions

- **D1 (Alex, 2026-12-13): a settings seesaw, one start behind.** When a core starts, the host looks at the core started last. If that was a Gideon firmware, it
  saves the config sectors as that core's settings file (the firmware may have changed them while it ran; the host can only act at the next start). Then, if
  the new core is a Gideon firmware with a settings file, the host writes the file into the sectors before it starts it. A core is a Gideon firmware when the host
  starts it by the legacy start of a stock `.cor` (T112/T115); no core name is in code (T192 D24).
- **D2 (Alex, 2026-12-13, translated: "At the first start what is in there is read"):** a Gideon firmware without a settings file gets nothing written: it reads
  the store as it is (the settings of the Gideon firmware that ran last, or what was there at installation). From its next switch on it has a file of its own.
- **D3 (Alex, 2026-12-13, translated: "An option on the core to reset the settings would be good too"; then: "We could do that with RIGHT -> Start default
  settings. And then it simply saves them away and that is that"):** the boot menu's config overlay of a Gideon core's entry (RIGHT) gets "Start with default
  settings", beside "Boot safe graphics mode" (T224); the row is shown only for a Gideon core. It starts the core with the config sectors erased (after D1's save
  of the core that ran last, without the restore of this core's file), so the firmware starts with its own defaults. The seesaw saves that store as the core's
  file at the next switch (D1): that is the reset. No file is deleted.
- Where the file lives: in the core's folder (T240), `settings/flash_config.bin`; written to a temporary name and renamed (S6).

## §4 Out

- Our own cores, trx64u and trx64uk: they keep their settings in files already (trx64u `/flash/trx64u/c64.cfg`).
- The flash drive `/Flash` (0x400000-0xFE7FFF): files a firmware writes there are not saved per version.

## §5 While building

### 5.1 What is built (2026-12-13)
- **The record of the core started last.** boot.state's `last=` names menu entries only (`bootcfg_set_last` refuses any other path): a stock `.cor` started from the
  File Browser would leave it on the core before, and the next start would save the store as the wrong core's file. The seesaw keeps its own record,
  `/Flash/trx/seesaw.state` (`last=<path of the .cor>\n`), moved at every start (menu, File Browser, direct boot, network request: all go through
  `hc_start_sequence`). A record a cut left short, or one that names no `.cor`, is none.
- **What is a stock firmware (D1).** `plan.info.from_cor && cfw_vendor(plan.info)` after `legacy_stage`: a large `.cor` whose manifest says origin foreign or
  backup. A `.cfw`/`.ue2` is none by D1's words ("a stock `.cor`"; T240 gives it no core folder); our large cores (origin trx) are none. A `.txp` start of a stock
  `.cor` is that `.cor` (same folder, same file).
- **Code.** `host/app/lib/cfgseesaw.{h,cc}` (pure, over the `Flash` class and a `FoFs`), `cfgseesaw_board.cc` (`get_flash()`, `hostfs_fo()`, the console line with the
  time), `flashfw.cc` `fw_read_config` / `fw_write_config` (sector by sector: a sector that holds the bytes already is not touched, a blank one is not erased, blank pages
  are not programmed, every page read back). `host_core.cc`: `HcPlatform::seesaw`, called after the last point to stop (the abort key) and before the start file, the
  boot.state record, the one-shot record and the power cycle (a large core) or before the boot.state record and the jump (a DFX core); a refusal starts nothing and
  says why. `hostui.cc`: the board's platform gets `cs_board_switch` (the render bench and the menu simulator none). The overlay (`host_core_cfgov.cc`): the row
  "Start with default settings" after "Boot safe graphics mode" when the `.cor` is a stock firmware (its manifest is read when the overlay opens); RETURN on it is a
  plain start with `hc_start_defaults_set` (one-shot, like the safe row; Last records the entry's auto config, as for the safe row).
- **Order of one start (S6).** 1) the record is read; neither a record nor a stock firmware now: nothing else (S5). 2) The store is read; when the last core's file
  holds it already nothing is written, else its file is written to `settings/flash_config.tmp`, read back, the old file removed, the new one renamed (a cut leaves
  the old file whole or the new one; `cs_load` gives a whole `.tmp` beside a missing file its name). 3) Not a stock firmware now: the record is removed once the store is
  saved (unsaved, it stays and the next start tries again; nothing but a stock firmware writes the store). 4) A stock firmware: the store must become erased (D3), its
  file (it has one and is not the core that ran last), or stay (D2; or the same core again). Only when that changes a byte: the record is removed first, then the
  sectors are written. 5) The record names the new core.
- **Failures.** The last core's store cannot be saved (its medium is gone, the card is read-only): its file stays as it was, the start goes on (a stock firmware now
  then replaces that session's changes). The record cannot be removed before the sectors are written, or the sectors cannot be written: the start is refused
  ("the firmware's settings could not be put in place (...); nothing was started"), because a record over a mix would save it as a core's file. The record cannot
  be written after the sectors: the start goes on with no record (the next start saves nothing; no file is harmed).
- **T152.** The lock protects 0x000000-0x3FFFFF only (`flashlock.h`, BP 101 TB 1); the config sectors are above it, so they stay writable after a lock from an
  earlier start (it holds until the power is removed). The host's flash gate passes them (`ultimate_sys.vhd` `g_low_limit => 0`).
- **Manual.** 4.11.6 (new): the copy per stock firmware and the row; 4.11.5 now says a firmware file (`.cfw`, `.ue2`) has no safe row (the code shows it for
  every `.cor`, `host_core_cfgov.cc` `o.fw = cfw_is_name(...)`).
- **The host never writes the config sectors itself.** Its settings stores have a backend (T163, `components/config.h`): the flash pages are only read once, to take a
  store over into host.cfg.

### 5.2 Time and place in the start
- Where: after the last point to stop, before the power cycle (`legacy_fast_oneshot`). T290's deadline is counted from the power-on that cycle makes (stock
  configured 1.154 s after it, T290 5.11); the seesaw runs before the cycle is asked for, so it does not move that deadline. It lengthens the time the start panel
  shows its last step (no progress line of its own: the start panel's steps and the call sequences in `test_hostcore` stay as they are).
- How long, estimated (board measurement open): the flash drive took 20,938 ms and 16,289 ms for the 2.19 MB bitstream file (T297 5, starts #616 and #621): 30-39 ms per
  4 KiB sector with erase and program. A switch that writes all 24 sectors: about 0.7-0.95 s; a firmware's store fills 16 of 24 (`docs/c64u-flash-layout.md`), and
  blank sectors and pages and equal sectors are skipped. Around it: the store read (96 KiB), the file read or write on the card with its read-back, and two small writes
  of the record in the flash drive (about 0.1 s each). Estimate per start: a stock firmware after another one about 1-1.5 s; a DFX core after a stock firmware about
  0.2-0.4 s; the same stock firmware again with nothing changed about 0.1-0.2 s (store and file read, compared); no stock firmware before or now: one read of a small file.
  Every start that touches the store writes the console line `[host] settings seesaw: last ...; ... N erases, N pages, N ms`: the board step reads the real time there.

### 5.3 Proofs
| # | Proof | Result |
|---|---|---|
| S1 | `test_cfgseesaw` (run_cfgseesaw.sh, flash and RAM disk models) | PASS: the file equals the 24 sectors (98,304 bytes), the sectors only read, the record gone. Board: open |
| S2 | `test_cfgseesaw` | PASS: 1.2.1 -> 3.15 -> 1.2.1, each switch saves the last store first and writes the new file; the same core again writes no sector. Board: open (Alex) |
| S3 | `test_cfgseesaw` | PASS: no file, no erase, no program; the next start saves its store |
| S4 | `test_cfgseesaw`, `test_cfgov` (the row: shown for origin backup and foreign, not for an own large core or a DFX core; no config), `test_hostcore` (the flag reaches the seesaw once, before the one-shot record); menu simulator pictures (tree `_t304` of `mktree.py`) at 480p, 720p, 1080p | PASS (units); pictures for the UX review. Board: open (Alex) |
| S5 | `test_cfgseesaw` | PASS: 0 flash reads, 0 erases, 0 programs, 0 file writes |
| S6 | `test_cfgseesaw`: the power cut at every operation of a switch (306 cuts) and of a restore alone (275 cuts); controls `cs_record_kept`, `cs_old_file_first` go red | PASS |

