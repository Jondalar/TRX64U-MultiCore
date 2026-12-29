# T327 — The flash drive never blocks a start: reserved slots, a check at every boot and update, an F8 page to tidy it

**Status:** IN PROGRESS (2026-12-18): D10 built; D1, D3, D5, D6, D7, D8 built as logic (`flashhealth.h`, benches S1-S6, S8 green); the F8 page (D4, S7) built in UI-2 (render bench, pictures); the pre-push review's findings 1-13 fixed (§5, benches F1-F12); review 2's findings fixed (§5, benches F13-F17, 9899 checks, 0 failed); fix checks 3 and 4 and the pre-push review of 2026-12-18 fixed (§5, F18, 11769 checks, 0 failed); the F8 page's ue2emu `ux-review` (2026-12-18) fixed and seen in ue2emu 0.8.2 at 480p (§5); the board run of 2026-12-19 passed S9 and the cards f_boot, f_cores, f_again and f_keys (§5); open: the board half of S8 (a first boot on a drive without slots has no card of its own).
**Repo:** TRX64U-MultiCore — the host app (`host/app/lib/legacy.cc`, `guard.cc`, `fatwalk.cc`, the F8 pages).
**Number:** T327.
**Origin:** issue #411 and discussion #410 (2026-12-17): a C64U on host 0.3.4 starts no large core, no recovery and no full firmware; every
start stops at 20 % with "flash drive: no free run of 2144 KiB (536 clusters) in one piece", also after the person deleted every file he did
not need. Alex, 2026-12-18 (translated): "I think we need 2 things: 1. The host app should always check at start how the flash 'health' is.
So whether it is fragmented etc. ... a) function calls that the updater can call too before the update, b) a UI as a sub-item of F8 (we would
have to reorganise that sensibly, at the moment we slap everything on at the bottom and it slowly gets silly) with a nice graphic and then the
operations one needs to tidy up / make it healthy. 2. The updater should check once before writing the recovery app 'is there enough
contiguous space for everything at the next boot?' and if not, make space automatically." On formatting: "We do not allow a flash format like
Gideon .. he does it in the installer and recommends it too." On the reserved slots proposed in reply: "Sounds sensible to me with the
reservation."
**Depends on:** T328 (the place of the F8 page).
**Milestone:** M3.

---

## §1 The problem

The flash drive `/Flash` is a FAT12 volume of 3041 clusters of 4096 bytes (T297 §5.2, measured 2026-12-11). Three files on it must lie in one
run of clusters each: the core's bitstream copy `/Flash/legacy/fullcore.bit` (IPROG starts from its flash address), the core's application
`/Flash/legacy/fullcore.app` (the boot ROM copies it from the flash, T290) and the recovery copy `/Flash/trx/hostrecovery.app` (T265 D4).
Sizes: an uncompressed XC7A50T bitstream needs 536 clusters (#411); the Commodore 1.2.1 application 317 (T297 §5.2); the recovery copy of
today 444 (1,817,592 bytes, board 2026-12-18); the largest application the staging takes is 4 MiB = 1024 clusters (`CFW_APP_MAX`, `cfw.h:15`).

- **P1 The start reserves anew every time.** `write_file` (`legacy.cc:112`) deletes the old file and reserves a new run with `f_expand(..., 1)`;
  when the free space has no run of the size, the start is refused (`FR_DENIED`, `fat_no_run_text`). Before the bitstream is reserved the old
  `fullcore.app` is still there (it is deleted first only with Core program = SD card, `legacy.cc:501`). Small files written after a big one
  land behind it (FatFS's last-cluster hint) and stay there as islands; empty directories hold a cluster each. Over time the free space splits
  into pieces smaller than 536 clusters, while the sum stays large (#411).
- **P2 The update chops the largest run.** `guard_copy_write` (`guard.cc:146`) writes the new recovery copy as `.new` beside the old one: for a
  moment two copies (888 clusters), checked against the sum of free space only (`free_bytes`), and allocated cluster by cluster, not reserved.
  The new copy lands where the hint is, often inside the largest free run; the old one then leaves a hole elsewhere.
- **P3 Nobody sees the drive's state.** The largest free run is measured only after a start (`stage_finish`, `legacy.cc:331`) and only logged.
  No boot check; clusters the FAT marks used that no file holds (lost clusters) are not found at all. The person learns it from a refused start.
- **P4 No repair in the host.** The only way today is by FTP: everything off, everything deleted, copied back (#410, way 1). Our installer has
  no format (`update_trx.cc` never calls Gideon's `check_flash_disk`), and a format is not allowed (Alex, above).
- **P5 F8 has no place for it.** New rows are appended at the bottom of F8 (Alex: "it slowly gets silly").
- **P6 Getting there.** A drive of today has no slots. The first boot or update after this change must make them; when no run is free, room is
  made without the person (Alex's point 2).

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | Slots present, free space split by small files into pieces below 536 clusters: a large core starts, both files are written into their slots, no cluster is allocated. Control: the same drive without slots gives `FR_DENIED`. | bench, the real `ff.c` over a RAM disk (as `tests/hostapp/test_fatexpand.cc`) | `tests/hostapp/run.sh` |
| S2 | P1 | Ten starts of alternating cores: no slot is deleted, each slot's first cluster is unchanged. | bench | `tests/hostapp/run.sh` |
| S3 | P2 | A `.txu` update writes the recovery copy into its slot; the largest free run is the same before and after. Control: today's path changes it. | bench | `tests/hostapp/run.sh` |
| S4 | P3, D6 | The check names every core whose application is larger than the slot setting, and reports the largest free run, the free sum, the lost clusters (an orphan chain on the RAM disk: its count; a clean drive: 0) and whether each slot exists in one run. | bench | `tests/hostapp/run.sh` |
| S5 | P4 | Compaction, with each backup place (D7): every file byte-identical afterwards (CRC-32 per file), the free space in one run (largest free run = free sum). With the backup on the medium, a write stopped in the middle leaves every file restorable from it. Control. | bench | `tests/hostapp/run.sh` |
| S6 | P4 | Freeing lost clusters frees exactly the orphan chains; every file unchanged. Control. | bench | `tests/hostapp/run.sh` |
| S7 | P5 | F8 regrouped; "Flash Health & Maintenance" shows its map, the numbers, the actions and the application slot setting (D6); `ux-review` PASS. | menu simulator, ue2emu | by hand |
| S8 | P6 | First boot of the new host on a drive without slots: the slots are made; with no run free, room is made as D8 says, or the boot says why not. | bench + board | board session |
| S9 | P1, P2 | On the board, with the free space split by FTP: a large core and a full firmware start, a `.txu` update runs, the next boot shows the check's numbers. | board | board session |

## §3 Decision

- **D1 Reserved slots (Alex, 2026-12-18: "Sounds sensible to me with the reservation").** `fullcore.bit`, `fullcore.app` and `hostrecovery.app`
  each get one run, reserved once (`f_expand`) and from then on overwritten in place; a start or an update never deletes them. Their real
  lengths go into the stamps (`fullcore.stm`, `hostrecovery.stm`), so a file's size is the slot's, not the content's. What lost: today's
  delete-and-reserve per start, which fails whenever the free space is split (#411). The slots are spoken for: the drive shows them as such,
  never as free.
- **D2 No format (Alex, 2026-12-18).** Repair keeps every file: compaction and freeing lost clusters. Amended by D10: one F8 row formats.
- **D3 One check, two callers (Alex, 1a).** A read-only walk of the FAT and the directories (`fatwalk.cc`; `fat_largest_free` exists) runs at
  every boot and in the `.txu` install before it writes. The install runs in the host itself (`host_core_flow.cc:787`, `guard_after_update`),
  so both call the same function.
- **D4 An F8 page "Flash Health & Maintenance" (Alex, 1b; the name: Alex, 2026-12-18, Q1).** A picture of the drive (slots, files, free, lost), the numbers that matter (largest free
  run against the slots' needs) and the actions: compact, free lost clusters, delete the core copy. F8 is regrouped before the page is added
  (T328, D9), not appended to.
- **D5 The update makes room before the recovery copy (Alex, 2).** Before writing it the update checks that every slot exists in one run or
  can be made; if not, it makes room by itself (D8).
- **D6 The application slot is 512 clusters (2 MiB), a setting on that page (Alex, 2026-12-18, Q1, translated: "Provide 512 clusters and make
  the whole thing a parameter under F8 in Flash Health & Maintenance. Gladly with 'hey, we found an app that is larger than 512, adjust this
  value!'").** The bitstream slot follows the FPGA (536 clusters on the 50T, larger on a 100T, T53), the recovery slot the host app. A
  core or firmware whose application is larger than the setting is named on the page and in a note that says to raise the value. With
  today's recovery copy the three slots take 536 + 512 + 444 = 1492 of the 3041 clusters. What lost: the slot at the largest application
  in use (317, too tight for the next larger one) and at `CFW_APP_MAX` (1024, two thirds of the drive with all three).
- **D7 The backup during compaction is chosen on the page (Alex, 2026-12-18, Q2, translated: "Backup selectable please, also in the menu. So:
  Backup flash data to DDR2 *or* Medium while defrag? Then show the medium MultiCore runs on").** The page offers the two places and names the
  medium MultiCore runs from (SD card or USB stick). DDR2 is the fast one and is lost with the power; the medium survives a cut, and the
  files are copied back from it.
- **D8 What the update does by itself to make room (Alex, 2026-12-18, Q3, translated: "Let us try it that way").** First it deletes the
  core copy in `legacy/` (a cache the next start writes again); if that is not enough, it compacts the drive with the backup on the medium
  (D7), without asking. Nothing else is deleted.
- **D9 The F8 regrouping is a spec of its own, T328 (Alex, 2026-12-18, Q4: "yes").** "Flash Health & Maintenance" goes where T328 places
  it; this spec does not append it to F8.
- **D10 F8 > Format flash drive, at once (Alex, 2026-12-18, after way 1 of #410 did not help on the reporter's board, translated: "So please
  let us build ASAP a .txu that then has the option 'format flash' in the F8 menu"; "if he then starts again WITHOUT boot.cfg, he can copy it
  back by hand"; "no DFX partial core build etc... he should flash 0.3.4 again afterwards").** This amends D2: the format is there as one F8
  row that asks first (RETURN = yes) and keeps nothing; the person copies the files back by FTP. Built: the row and its question
  (`host_core_rows.cc`, `host_core_ui.cc`, `hostdecl.cc`), `ue_format_flash` in `hostui.cc` (clears the fast-start record, then
  `media_reformat_flash` in `flashfmt_board.cc`: it releases the mounted volume as `mediaglue.cc`'s detach does, then runs the base's
  `reformat_flash_disk`, the format Gideon's updater offers, and reads the free space back). For #411 a one-off `.txu`: the 0.3.4 host
  bitstream and this application, built on the builder past the pipeline, published as the pre-release `t327-format-flash-bf23c726` of the
  builds repository (Alex's go); it comes into a release with 0.3.5.
- **D11 A rewrite moves the protected files, too (board find, 2026-12-29).** Alex: "Whether SD or DDR2 ... I cannot run Compact. The error is
  the same." (translated). Since T358 the file manager refuses the ordinary calls for `netdrives.pw` and `tls.sessions`, since T360 D17 every
  ordinary change of `ui.token`. Compact read the drive by the ordinary calls, so it stopped at the first password with "the backup could not be
  written"; nothing had been deleted. `FmFs` (`flashhealth_board.cc`) now takes the host's own way for these files: read, remove, make. The
  TLS sessions still do not go into the backup. The backup file `flashdrive.bak` holds the password, so it is private to the host as well
  (`setloc_secret_name`). Proof: `run_flashhealth.sh` s5 with the refusals in the bench's file manager and three controls;
  `emu_host040.py --only=compact` with the real file manager. Open: Compact on the board.
- The flash chip is SPI NOR: it tells its ID, its size and its protection bits, nothing about wear. "Health" here is the file system's.

Open, for Alex, one at a time:
- **Q1** Slot sizes: answered, D6.
- **Q2** Backup during compaction: answered, D7.
- **Q3** Room made by the update: answered, D8.
- **Q4** The F8 regrouping: answered, D9 (T328).

## §4 Out

- A format that keeps files (D2); the format of D10 keeps nothing.
- Wear or health data of the chip: SPI NOR offers none.
- Gideon's and Commodore's firmware and installers stay as they are; when one of them formats the drive, the host makes the slots again at
  its next boot (S8).

## §5 Decisions taken while building

- **Built (2026-12-18, branch `rel035-flash`).** `host/app/lib/flashhealth.{h,cc}` (pure, over the volume's bytes and `FhFs`), `flashhealth_board.{h,cc}` (the board half), the
  whole-drive walk `fat_scan` in `fatwalk.cc` (long names, owner of every cluster, lost chains). Benches: `tests/hostapp/test_flashhealth.cc` over the real `ff.c`, run by
  `run_flashhealth.sh` (S1 + S2 + S4 + S6 + S5 + S3 + S8, controls for S1/S3/S5/S6 as sed mutants of the source under test).
- **The recovery copy keeps its exact size (a deviation from D1's wording).** The recovery program in the flash (`guardimg_ok`, `recovery.cc`) refuses a file whose length is not
  exactly 12 + the padded image, so that slot cannot be longer than its content. The copy is therefore written in place into the clusters it holds (`guard_copy_inplace`:
  the stamp goes, the header is zeroed, the body is written, the header last; the file is sized to the image through `FoFs::open_slot`); a new copy that needs more clusters
  extends the chain by FatFS's own allocation. The bitstream and the application slots are longer than their content (stamp = real length; `legacyhave.cc` takes a file that
  is not shorter than the stamp's length). A missing recovery slot is made at the recovery size of the host application in the flash.
- **A cut in the middle of the in-place write leaves no recovery copy** (header zero: the recovery program refuses it and goes on to the SD card or a stick); before, the old copy
  stayed whole until the rename. The record is written after the copy, so the window is the update's own. Decided (Alex, 2026-12-18, "1": write in place,
  as built, over the other way, two recovery slots taken in turn, which would cost 444 clusters of `/Flash` for good).
- **A start with the application from the SD card no longer deletes `fullcore.app`** (T290 D16 did, `legacy.cc`): the stamp names the bitstream alone and the
  application slot stays, because D1 says a start never gives a slot back.
- **Compaction needs a place for every byte of every file** (the three slots included, ~6 MiB of the drive on a board with a Commodore core): DDR2 is the 12 MiB staging area, the
  medium is `/SD/flashdrive.bak` (else a USB stick). The backup file is a container of records with a CRC-32 per file and a closing record; at the next boot `fh_ensure` completes
  the rewrite from it before it checks anything, when the drive's marker names it (review finding 8 below). Refused (compactable false, text in the check): more than 160 entries,
  a folder deeper than 8, a name or path the walk cuts, a read-only entry, a name with a character outside 0x20-0x7E, cross-linked or broken chains. The freeable lost chains
  are freed first; a lost cluster no chain frees stays and is no reason to rewrite.
- **Boot check** runs in the guard's background job at every start (`guard_board.cc`, before the provisioning), the update's check through `guard_prepare_copy` (`guard.h`, hook set
  by `guard_board_install`) in the update write loop of `host_core_flow.cc`. A slot that exists but is smaller than the setting is made again (the core copy in it goes) only when a free
  run of the setting exists; it is never a reason to rewrite the drive.
- **Not built here:** the F8 page and its picture (S7, UI-2), the persistence of the application slot setting in host.cfg (`fh_board_set_app_clusters` is the entry; the page's
  setting calls it at every start), the list of applications for the "larger than the setting" hint (`FhCoreApp[]` is the input of `fh_check`; the page fills it from the core table).
- **The page (S7, UI-2, 2026-12-18, branch `rel035-ui2`).** F8 tab 3 "Flash" (T328 D9) is `host/app/lib/host_core_fh.{h,cc}`, drawn by `hostui.cc`: a box with the map of the
  drive (each cell the clusters it stands for; a cell with a lost cluster shows lost, else its most frequent class: free, slots, files) and the lines Largest free run (with
  the rest as "rest: N in K pieces (largest P)" when the free space is not one run: the sum is never named as free space), Lost / bad, Slots (bitstream, app, recovery: their clusters, "split"
  when not one run), Check (the first of: a core over the setting, a slot to make, lost clusters, fragmentation, "Nothing to tidy."). The rows: Application slot (D6),
  Protect Flash from updates, Backup while compacting (D7: DDR2 or the medium of `fh_board_sink_medium`), then after the divider Free lost clusters, Compact (asks, naming the
  backup place), Delete the core copy (D4, D8), Format flash drive (D10). Compact shows "<what> <n> % (<- stops)" in the note; `hc_fh_busy` keeps a second action from starting.
  - The D6 hint: on opening the tab the note says "<name> needs <n> clusters: raise the Application slot" for the first core over the setting; the Check line says it short.
  - The setting is the store "Flash" (0x48535405) of host.cfg, item "Application slot", 256-1024 clusters, default 512 (`hostsetup.h` `hs_app_slot`, `hs_app_slot_set`):
    LEFT/RIGHT step 64 clusters, stored at once and handed to `fh_board_set_app_clusters`; `hostui.cc` hands the stored value over at every start before
    the direct start and the guard's boot check (review finding 11). Unit: `test_hostcfg` "T327 S7 [Flash]" (512 by default, 640 read back, a failed write keeps the value).
  - `FhCoreApp[]` comes from the boot menu's entries that are large and have an application part (its size in clusters, rounded up), not from a separate core table: the
    boot menu is the list of cores the host knows.
  - Evidence: `PASS T327 S7` and `PASS T328 S17` in `tests/hostapp/render/run.sh` (the rig's drive, tidy and fragmented: order of the rows, the map, the numbers, the note, the
    setting stored and set, the backup place in the question, free lost, compact); MODES draws the tab fragmented and its question at six modes; pictures at 480p, 720p,
    1080p (tidy, fragmented, the compact question).
- **The pre-push review (2026-12-18, branch `rel035-fix-flash`): 13 findings, each fixed with a bench in `tests/hostapp/test_flashhealth.cc` (F1-F12) and, for the flash and
  persistence ones, a sed control in `run_flashhealth.sh` (`fh_control`, allowed in `ci/controls.allow.d/hostapp.allow`) that goes red.** The bench now compiles the board
  half `flashhealth_board.cc` as it is (FmFs, the hint, `free_chain`, `fh_board_open_slot`, the boot check, the DDR2 region) against `tests/hostapp/fhboard/`'s FileManager over
  the same `ff.c`, and its RAM disk can lose the power (`power_dead`, `writes_left`).
  - **1 The walk's limits.** `fat_scan` walks every folder past the list (its entries claimed, counted), finds the slots and the rewrite's marker by path (pins), flags a cut
    name or path, depth > 8 (`incomplete`: nothing lost is freeable, `fh_ensure`, Free lost and Compact refuse) and the read-only attribute; `wipe` checks every entry before
    the first delete; `FmFs::create` is `FA_CREATE_NEW` (never over a file); a slot made new loses its stamp first. PASS F1 (200 entries in front, depth 10, a 73-character
    name, a 110-character path, a read-only file, create over a file); controls `fh_walk_no_pins`, `fh_walk_no_rdonly`, `fh_create_always`, `fh_stamp_kept`.
  - **2 The write-back trusts nothing unread.** The container starts with a volume record and ends with an end record (record count, token = CRC-32 of every byte before it);
    `fh_compact` reads it back whole before the marker and the wipe; `apply_container` fails without the end record and the count; `begin_read` is checked. PASS F2 (a
    changed byte: refused, drive untouched; a stick pulled before the end record: "the backup ends before its last record", written back when it is in again); controls
    `fh_no_readback`, `fh_apply_no_end`.
  - **3 One writer at a time.** A task-owned, counted lock (`guardnote.h` `fdrive_*`, `guard_board.cc`): the guard's job holds it from the boot check to the end of the
    provisioning, the update's room (`fh_board_update_room`), the format, `legacy_stage`, the fast-start record and every F8 action take it; the F8 actions never wait, they
    refuse while another task holds it. The FTP server cannot take it (its code is not ours): a vendored read-only accessor `FileManager::count_open_writes` (patch in
    `host-app/patches/`) lets every repair refuse while a file of `/Flash` is open for writing. Left: an FTP upload that starts during a repair is not held back; the update's
    in-place recovery copy (`guard_after_update`) is written without the lock (the update is refused while the guard's job runs, its room step holds the lock). PASS F3.
  - **4 DDR2 has a way back.** A failure after the wipe writes the files back from the same backup at once; when that fails too the text says "the files are only in DDR2:
    do not power off, Compact writes them back", the Check line says a rewrite was cut, and Compact is the retry (it writes back before it compacts). No separate Retry row.
    PASS F4 (one failed write: written back at once; a lasting failure: the retry completes it); control `fh_no_immediate_restore`.
  - **5 Power cuts.** A lost chain is freeable when it ends in an end mark, a free cluster or a value past the volume and touches no file (`remove_chain` stops on all of
    them); the restore removes only the backup's files, frees the lost chains, then writes back; Compact refuses while the marker is there. PASS F5 (a chain whose end the cut
    did not write is freed; 16 power cuts across a compaction's drive writes: the next start writes back, no lost cluster, Compact refused before it); controls
    `fh_restore_no_free`, `fh_lost_endmark_only`, `fh_compact_over_cut`.
  - **6 No rewrite the slots do not need.** Missing slots first, the largest first; a small slot is made larger once, best effort, only from a free run, never through D8;
    step 2 only when free + freeable lost clusters hold the missing slots ("the slots need N clusters, the flash drive has M in all: delete files from it"); tidy is "the free
    space is one run and the bitstream and application slots are". PASS F6; controls `fh_small_is_missing`, `fh_rewrite_without_room`.
  - **7 Words.** The boot note, the log and the page name the largest run and "the rest N clusters in K pieces, the largest P"; nothing calls the sum free. PASS F7; render
    bench T327 S7 line updated.
  - **8 The backup belongs to the drive.** The rewrite's marker is an empty file `/fhrewrite-<token>-<serial>-<kept>.mrk` (no cluster); only a backup whose token and volume
    (serial number, clusters) match is written back (`fh_restore_due`); the marker goes before the backup is discarded, a backup that cannot be removed is emptied or named;
    the boot check waits up to 30 s for the medium; a lost DDR2 backup removes the marker and the boot note says files may be lost. PASS F8 (a stale card and another
    board's card: not written back, the start waits and says so; a late card is waited for; a backup that cannot be deleted); controls `fh_restore_any_token`,
    `fh_boot_no_wait`.
  - **9** A recovery slot made new loses `hostrecovery.stm` first. PASS F9; control `fh_stamp_kept`.
  - **10** `FmFs::create` sets FatFS's hint to the bottom before `f_expand` (R0.14 counts a run across the volume's end when it starts in the middle). PASS F10 (free at both
    ends, hint in the middle: refused, no lost cluster); control `fh_expand_from_hint`.
  - **11** `hostui.cc` hands the Application slot setting over before the direct start; the page's note says the next host start makes the slot when a free run of that
    size is there (a slot is never made smaller, D1).
  - **12** The bitstream slot follows the FPGA by IDCODE (`fh_board_bit_clusters`: 935 clusters on the 100T, 536 on the 50T), in the boot check and in `legacy.cc`. PASS F12.
  - **13** `hostsetup.h`: the slot is `/Flash/legacy/fullcore.app`, handed over before the direct start.
  - Also: the container's CRC is `fw_crc32_update` (table-driven; a backup is read several times); the board's progress log writes one line per tenth.
- **The second review (2026-12-18, branch `rel035-fix2-flash`, findings of `review2/B_flash.md`).** One row per finding; each has its evidence line.
  - **The bench's disk is the board's (T1).** `tests/hostapp/test_flashhealth.cc` runs FatFS on 4096-byte sectors (`FF_MAX_SS` is the pc config's 4096 again, no sed to 512): one FatFS sector
    is one 4 KiB erase sector of the SPI flash as on the board, the FAT is two of them, the root directory four. `tear_pages` / `tear_sector` model the cut inside a sector write: the sector
    is erased (0xFF) and only its first k pages of 256 bytes are programmed; `tear_pages` below 0 keeps the old model (the sector is lost whole). The F5 sweep is 64 cuts (it was 16: the
    4 KiB sectors made each write ten times larger) and checks that at least one of them left lost clusters. `FH_NO_CONTROLS=1 run_flashhealth.sh` runs the bench without its controls.
  - **1 (HIGH) A torn FAT frees data.** `fat_scan` counts `damaged`: a file of size > 0 whose chain holds fewer clusters than its size needs, or that has no first cluster (`FatScan::damaged`,
    `FhHealth::damaged`). With damage `walk_exact` and `compactable` are false: Free lost clusters and Compact refuse, `fh_ensure` refuses before it makes a slot, deletes the core copy or
    compacts (a cut rewrite is still restored first: `fh_restore` rewrites every file from its backup and is the only writer); the text is "the FAT of the flash drive is damaged (a file's
    chain is shorter than the file): nothing is freed or rewritten. Format the drive (F8) or restore a backup". The F8 page's Check line says "The FAT is damaged: N files end early.
    Format the drive or restore a backup" (red) and its note names Format flash drive; the "held by no file: Free lost clusters gives them back" line is not shown, and `fh_problem` (the
    boot note) leaves the lost-cluster sentence out. PASS F13 (a FAT sector erased by a cut during an unrelated write, as the review's probe; and one half programmed, with a free run left
    in the intact part and the slots missing: not one sector written, no backup made, the page text; the same drive without the cut makes its slots); controls `fh_damage_ignored`,
    `fh_ensure_damaged`. Not done, as decided: the automatic paths still free lost chains of a drive whose walk is exact (the reviewer's further wish: no freeing at all without a question).
  - **3 (MEDIUM) The marker is lost with its sector.** The rewrite's marker is an entry of the root directory, a 4 KiB flash sector that the wipe and the write-back rewrite by erase and page
    programs; a cut inside it takes the marker with the entries around it. Now the container on the backup place carries a second witness, its **pending record** (`FhSink::set_pending`,
    `pending`; a file `<backup>.pnd` of 24 bytes beside `flashdrive.bak` (token, serial, clusters, generation, CRC) on a medium, the last 32 bytes of the DDR2 region): set after the read-back and before the marker is written
    (so a cut inside the marker's own sector is covered too), cleared first by `discard` and by `begin_write`. `fh_restore_due` takes a container of this volume (serial number, clusters)
    named by the marker, or - no marker - pending with the container's token **and only while the drive lacks a file of it** (name and size, `drive_has_all`): a rewrite that was whole but
    could not clear its backup place (a card that takes no delete) leaves a pending record behind, and must not write old files over the person's new ones at every start. `fh_compact`
    never overwrites a backup that is due (marker or pending), `fh_ensure` and the boot check write it back without the marker. PASS F14 (52 cuts at the FAT's and the root directory's sector
    writes of a compaction, the sector erased or half programmed, 20 of them in the root directory: every file back, no lost cluster, no backup left; with the marker removed from a half
    written drive Compact is refused over the pending backup and leaves it byte-identical, the start writes it back, also with the backup in DDR2; a whole drive with a stuck pending record
    gets not one sector written at the start); controls `fh_pending_not_set`, `fh_pending_no_restore`, `fh_stale_pending_restores`, `fh_compact_over_pending`. Known edge: a medium that
    takes neither the removal nor the emptying of its pending record keeps it for good; the drive then is judged by `drive_has_all`, so a file the person deleted afterwards makes the start
    write the backup's files back once more (stated, not hidden). The F8 compaction's retry and the boot check use one finder (`fh_board_find_backup`).
  - **5 (LOW) After a DDR2 restore at boot D8 step 2 used the DDR2 backup.** The boot check restores from the sink the cut's backup is in and calls `fh_ensure` with the medium's sink
    (D8: "with the backup on the medium"). Covered by F14 (restore from DDR2, then the slots checked).
  - **6 (LOW) `cut_backup` waited 30 s for DDR2 and looked at the first medium only.** The marker's `keeps` is read first (a DDR2 backup is not waited for); the backup is looked for in DDR2, on
    the SD card and on every USB stick (`fh_board_find_backup`, also used by F8's Compact). Not separately benched: the scenario needs a second medium in the fake; F14 and F8 run through the
    same finder with the SD card, the 30 s wait is F8's.
  - **2 (MEDIUM) The host's own writers ran beside the boot rewrite.** `flashgate.{h,cc}`: every write the host makes under /Flash takes the drive's lock with `fdrive_try` (never a wait): `hostfs_fo()` is a
    gated `FoFs` (open_write, open_slot, remove, rename, make_dir; a write handle holds the lock from open to close), `hostfs_save` and host.cfg's write (`hostcfg_set_write_gate`, `hostfs_install_flash_gate`)
    enter it too. A refusal is logged (cache or file), the caller's own failure path runs: `FoFs::busy_why()` names the holder (regfix's "NOT written: the flash drive is busy (..)" through
    `txu_member_write`), the F8/boot.cfg/host.cfg notes say "Not saved: the flash drive is busy (<holder>)" (`hc_save_failed_text`); caches (menu.snap, menu.rows, registry.idx, tls.sessions) only log. The
    holder's own task passes (counted lock); the compaction writes through its own layer. The regfix write (M2 of the second review) is `txu_member_write` through `hostfs_fo()`: covered. PASS F15 (task 2
    holds: cache, save, slot, remove, rename, make_dir refused, not one sector written; reads and a medium pass; handle holds the lock open to close; holder's own write passes). Controls `fh_gate_skipped`,
    `fh_gate_no_hold`. Not benched: `hostfs_save` and the host.cfg gate (hostfs.cc needs the real FileManager; they call `flashgate_enter`, which F15 covers). Not done: other writers that use the
    FileManager directly (legacy.cc stamps, cfgseesaw's FM paths are through hostfs_fo; legacy_stage holds the lock itself).
  - **T2/T3 bench.** guard_board.cc and flashgate.cc are compiled as they are (`tests/hostapp/fhboard/FreeRTOS.h`, `task.h`: a "task" is a number); F3 uses the real lock. T3 (FileManager mutex, FF_FS_REENTRANT, other
    tasks beside a compaction) is answered, not built: the bench is one thread and its ff.c has no re-entrancy; the interleaving is excluded by the lock (F15), not simulated.
  - **4 (MEDIUM) Nothing may stage over a DDR2 backup.** `stageguard.h` (hook), `fh_board_stage_guard()` (marker names DDR2 = `fh_cut_in_ram`), installed in `hostui.cc` before the direct start; called by `core_stage`,
    `legacy_stage`, `legacy_restage_app`, the .txu update and the firmware restore (direct start and .ue2 updater go through legacy_stage). PASS F16; control `fh_stage_guard_off`. The call sites themselves
    are not benched (their benches stub the hook; render run not done, see hand-over).
  - **7 (LOW)** answered: keeping the backup when the marker stays would write old files over the person's new ones at every start; the backup is discarded as before and `finish_rewrite` now says that the marker
    stayed (Compact refused until it is gone, Format clears it). The F8 "Forget the cut rewrite" row is NOT built: Alex, 2026-12-18 (translated): "No, Format is enough." The case is rare, the drive is half rewritten
    then and Format makes it clean; a person who puts the medium with the backup back in gets everything back at the next start.
  - **8 (LOW)** Format refuses like Compact (`hc_fh_blocked` at the question and at `ue_format_flash`). Not benched (hostui, render run pending).
  - **9 (LOW)** the page's split line is `largest_free < free_sum`. **10** date, time, attributes stored (container FHB2) and set back (`FhFs::set_meta`, `f_utime`/`f_chmod`, `FF_USE_CHMOD` in `coreapp/ffconf`): PASS F17,
    control `fh_meta_dropped`. **11** `FhHealth::packed`: no rewrite when only unfreeable lost/bad clusters split the free tail: PASS F17, control `fh_tidy_only_free_run`. **12** `fw_flash_app_len` (header page, local
    buffer) used by `fh_board_config`: checked in test_guard.cc. **13** temp file is `FA_CREATE_NEW` over four names, the marker pin is a file in the root only: PASS F17, controls `fh_tmp_always`, `fh_marker_anywhere`.
    **14** comments fixed (guardnote.h, flashhealth.h x2, fatwalk.h, flashhealth_board.h).
  - F5's lost-cluster proof is now explicit (one cut is given a chain the cut did not finish), as the 4 KiB sectors made natural lost clusters rare.
- **The third fix check (2026-12-18, branch `rel035-fix3-flash`, findings B1-B7 and the numbers of the second review's §5).** Bench: `tests/hostapp/test_flashhealth.cc` F18 (B1, B3, B4+B7, B6), the sed controls in
  `run_flashhealth.sh`; all earlier checks unchanged but for the pending record (24 bytes, see below) and the F14 numbers.
  - **B4 (MEDIUM) The stage check missed the DDR2 pending record.** `fh_board_stage_guard` refuses while the DDR2 container is one that would be written back (`fh_restore_due(io, ddr2)`: the marker names it, or - marker lost
    with its root directory sector - its own pending record does and the drive lacks a file of it), not only while the marker says "DDR2". `legacy_stage` asks after it holds `FdriveHold` (a start that waited out a boot check
    that failed its restore sees the record afterwards); `core_stage` now waits for the drive's lock the same way (with the "Waiting for the flash drive" line) and asks after it. PASS F18 B4 (marker removed, pending only in
    DDR2: refused until the start has written the files back); controls `fh_stage_marker_only`, `fh_stage_guard_off`. The lock order of `legacy_stage` / `core_stage` is board code: not benched.
  - **B3 (MEDIUM) A stale pending record wrote an old backup over newer files.** Rule: *a pending record restores a drive only while no rewrite of its generation or a later one has finished on that drive.* The record carries a
    generation (the drive's done marker plus one); a finished rewrite writes the done marker `/fhdone-<generation>.mrk` (an empty file in the root, kept by the wipe, not in the backup, one only: the older goes first) BEFORE it
    clears anything, so the drive itself says the rewrite is over, wherever its backup place is (a pulled card cannot be written to). Order at the end: done marker, pending record (`FhSink::drop_pending`), marker, container
    (a cut anywhere in between leaves the marker with its backup: the next start writes the same files again and ends the rewrite; the old order left a pending record over a drive that had moved on). `clear_pending` says
    true only when the record is gone or the medium's folder is there to say so ("cannot stat" = not cleared); `fh_restore_due` takes a pending-only container only with a generation above the done marker's and while the
    drive lacks a file of it. PASS F18 B3 (the power goes at the pending record's removal; the card is pulled at the end; in both a file that changed size afterwards is never written back; the second rewrite is generation 2
    and replaces the first marker; a record on a medium that is not there is not cleared); controls `fh_pending_after_marker`, `fh_done_not_written`, `fh_stale_ignores_gen`, `fh_clear_unseen_ok`. Known edges: a done marker that
    cannot be removed keeps its lower generation (a later record of a rewrite that was cut is then judged by the old marker; the restore it asks for is right); Format clears the marker, a record of an older format of the same
    volume number is not taken (serial number and clusters must match).
  - **B1 (MEDIUM) A torn directory sector freed the data of vanished files.** A directory entry of 32 bytes of 0xFF is no volume label: `fat_scan` counts it (`FatScan::torn`); `FhHealth::torn` (counted in `damaged`) and
    `walk_exact`/`compactable` follow whenever clusters are held by no file (the vanished files' chains); the page and the boot note say "a directory ... erased" and name Format or a backup; free lost, Compact, `fh_ensure`
    refuse. A drive whose erased entries hide no lost cluster (after a restore, which frees the lost chains and writes every file again) is not refused for them (`torn_seen` still counts them): the junk entries cannot be removed
    through FatFS. D8 stays as decided for an exact walk. PASS F18 B1 (root sector erased: 128 entries, the chains of three files; every path refuses, not one sector written); control `fh_torn_ignored`.
  - **B7 (LOW) A marker left by a DDR2 rewrite refused every start.** The stage check asks the DDR2 container, not the marker: with none there it refuses nothing. The boot check removes such a marker; when it cannot
    (the drive refuses the delete) it says "holds the marker of a rewrite whose backup was in DDR2 ... cannot be removed. Compact stays refused: Format the flash drive (F8) clears it" and makes no claim about lost files. No extra
    F8 row (Alex, 2026-12-18, translated: "No, Format is enough"). PASS F18 B7; control `fh_stuck_marker_text`.
  - **B6 (LOW) A late medium was not waited for without a marker.** The 30 s wait now also runs when there is no marker but the root directory shows erased entries (`torn_seen`: the mark of a cut inside it) and no medium is in
    yet; a medium that is in is looked at, not waited for. A drive with erased entries and no medium waits at every start until it is formatted. B3's rule does not cover this case (the record is not stale, the files were never
    written). PASS F18 B6 (the stick comes at the 5th look: written back from its pending record); control `fh_boot_no_torn_wait`.
  - **B2-a (LOW) Wrong reasons while the boot check holds the lock.** The setup's picture step (`host_core_wiz.cc`) says "Not saved: the flash drive is busy (<holder>)" through `hc_save_failed_text` when the host setting
    cannot be written; the registry client's download (`regclient.cc`) says it through `FoFs::busy_why()`; F5's registry fix (`regaccess_board.cc`) puts the busy reason into F5's own line when the lock holder is another task.
    Unit: `test_regclient.cc` (the download names the busy drive); the other two are board code and compile in the render rig.
  - **7 The numbers.** F14 prints 52 cuts, 20 in the root directory; the second review's row above is corrected.
- **Fix check 3 follow-up (2026-12-18, branch `rel035-fix4-flash`): a pending record over a whole drive is retired.** Rule: *a pending record of this volume that is newer than the drive's done marker, with no marker on the
  drive and every file of its backup on the drive, is finished at the boot check as a whole rewrite ends: done marker of its generation, then the record, then the backup.* Case: a cut whose torn root sector took only the
  marker entry. `fh_restore_due` says "not due" there, and nothing else cleared the record; after the person changed a file's size (boot.cfg, host.cfg) `drive_has_all` turned false and the old backup was written over the
  newer files (B3 by another path). `fh_retire_stale` (flashhealth.cc) does it, `retire_stale_records` (flashhealth_board.cc) calls it on DDR2 and every medium when the drive shows no cut; `fh_restore_due` stays a pure
  query. Bench: F18 B3 retire (start 1 writes no write-back and retires the record; a file's size changed; start 2 restores nothing and keeps the change). Controls: `fh_retire_off`, `fh_boot_no_retire`; since the generation
  rule stops f14's stale case before `drive_has_all`, `fh_stale_pending_restores` is now covered by F18 B3 retire (it restores over the whole drive there).
- **Pre-push review 2026-12-18 (branch `rel035-fix5-flash`): the done marker, the start delay, the page.** Rules: (1) *the done marker is replaced without a moment of none*: `done_write` makes `/fhdone-<gen>` first and removes the older generations after it (by name, up to 8 back); a cut between the two leaves both. (2) *The highest generation counts*: `done_read` takes the highest of all `/fhdone-*` entries (a `+` pin in `fatwalk.cc`: the highest name, `*` the first), never the first the walk meets. (3) *A record the marker has reached goes at the start*: the boot check (`drop_stale_records`, `fh_drop_stale`) deletes, on DDR2 and on every medium that is in, a pending record of this volume with `pg <= done` together with its backup, unless the rewrite's marker is on the drive; it does not wait for the marker to vanish. The old scenario (a) (A's record on a pulled card, Compact B to DDR2 cut inside `done_write`, DDR2 gone: A's old files written over B's) and (b) (a torn root sector takes the marker) are closed by (1)-(3); what a torn sector that also takes the done marker while a person changed files cannot tell is the remaining limit of one marker on one drive. (4) *B3 retire* is built from the state it catches: a `done_write` that failed (a folder holds the marker's name) with the card pulled, the record left over a whole drive. (5) *The start delay*: `core_stage` takes the drive's lock only when the DDR2 backup is due (`stage_guard`) or a writer other than the boot check holds it (a Compact may write its backup into DDR2); a start in the first seconds after power-on no longer waits for the boot check. (6) *B6 wait*: the 30 s wait for a late medium (no marker, erased entries, no medium) ends as soon as a medium is in and holds no backup, and is made once per count of erased entries: the boot check writes `/fhtorn-<n>.mrk` (n = erased entries, `fh_torn_settle`) after it waited and found none or after it wrote a backup back; the erased entries stay until Format, so a board without a card is not held at every start. A tear that adds entries is a new count. (7) Page: a torn directory has its own reason (`DIR_DAMAGED_TEXT`, "Directory damaged. Format or restore a backup"); `FHW_BAK_DEL2` names the real remedy (remove `flashdrive.bak.pnd` on the medium); the Slots line says `app 512 (576 needs room: Compact)` when no free run of the setting's size is there; "Nothing to compact: the free space is one run." is said only when it is one run (`FhResult::split`: "Packed already: bad or unfreeable clusters split the free space."); `<- stops` is shown (foot and note) only while a stop is honoured, which is while the files are backed up (`hc_fh_stoppable`; `fh_compact` reports `FH_PHASE_WRITE` from the point of no return on); then the foot reads "Writing the drive: do not power off" (also for a cut rewrite's restore, Free lost clusters, Delete the core copy), and the rig's `fh_compact` honours a stop only up to 40 % as the real one; the busy text is "Not saved: the flash drive is busy (<holder>)" everywhere (the boot check names itself "the boot check", so the text fits 480p); `cut_name` cuts on a character boundary. Bench: `test_flashhealth.cc` F18 B3 done (a cut at each of the last 16 writes of a Compact to DDR2, power and DDR2 gone), B3 highest, B3 eager, B3 retire (rebuilt), B6 wait; controls in `run_flashhealth.sh`: `fh_done_remove_first`, `fh_done_first_found`, `fh_no_eager_drop`, `fh_wait_ignores_medium`, `fh_torn_never_settled`; the render bench's S7 measures the new texts and samples the foot in both phases.
- **UX review of the F8 Flash page (2026-12-18, branch `rel035-uxflash`).** The review found texts cut with "..." at 480p (the Check value holds about 38 characters, a note about 75), a foot
  that named the change keys on action rows, and wording a person cannot act on. Fixed: (1) every value, note, question and result is one line and shown whole at 480p, the action first
  (`hc_fh_texts`, `hc_fh_note_free/compact/restore`, `hc_fh_compact_question` in `host_core_fh.cc`; the fixed reasons of the flash code are `flashhealth_whys.h`, shortened, "FAT damaged. Format
  or restore a backup"); a long core name is cut (12 characters), never the action; a result that has two causes says the action and writes the cause to the log; Slots names only the
  slots that are not right (`app 512 (576 from the next start)`); the Largest free run line says "N clusters (x MiB), K pieces". (2) The foot: a setting row keeps "LEFT/RIGHT or RETURN
  change", the four action rows say "RETURN run", a running Compact "<- stops" (`HCF_SET_ACT`, `HCF_SET_JOB`; RIGHT still runs an action, not changed). (3) "1 files end early" is
  "1 file is cut short", "N entries erased" is "N directory entries are damaged"; the help of Backup says "LEFT/RIGHT: DDR2 (fast) or the SD card / USB stick (survives a power cut)" and
  the help of Protect says what it does and the key (the status registers stay in the log at the handover). (4) A drive with nothing lost says "No lost clusters: nothing to free."
  and a tidy one "Nothing to compact: the free space is one run." after the run; with a damaged FAT the count in Lost / bad is in the normal colour (Check says nothing is freed).
  The four questions it left were decided by Alex on 2026-12-19 (answers translated): (Q7) "Yes, only RETURN": RIGHT no longer runs an action row (Free lost
  clusters, Compact, Delete the core copy, Format flash drive); (Q8) "Yes, say it before": Free lost and Compact say before the question that there is nothing to do or why they cannot
  run (no lost clusters, nothing to compact, FAT or directory damaged), ask nothing and start no backup; the row stays selectable and its help line names the reason; (Q9) "Yes, one bar":
  the drive map is one bar over the whole value column, free cells a lighter graphite, the legend under the bar at 480p; (Q10) "Yes, only with a copy": "Delete the core copy" is shown
  only when a core copy is on the drive, and reports success only when a file was removed
  (`fh_delete_core_copy` returns true without looking, so the note "Core copy deleted" also appears when there is none). Bench: the render bench measures every Check, Largest-free, Lost,
  Slots value, every note, question, refusal for every holder of the drive's lock and every reason at 480p as the page measures it (PASS T327 S7, "UX review 2026-12-18").
- **Q7-Q10 built (2026-12-19, branch `rel035-q710`).** Q7: `settings_key` ignores LEFT/RIGHT on `hc_set_is_action` rows (`host_core_ui.cc`, `host_core_rows.cc`); the foot is unchanged. Q8: `hc_fh_free_reason` / `hc_fh_compact_reason` (`host_core_fh.cc`) decide from the `FhHealth` the page holds (and the waiting backup, read with the check); `hc_fh_free_why` / `hc_fh_compact_why` feed the note at RETURN and the help line of the row; a cut rewrite or a waiting backup is never refused. Q9: one bar over the value column, legend in the line under it, free cells a mix of the scheme's line and muted ink (`build_fh_data`, `update_fh`, `hostui.cc`; `hostui_test_fh_bar`). Q10: `FhHealth::core_copy` (`fh_check`), `hc_fh_has_copy` hides the row in `hc_set_kinds_of_tab`, `fh_delete_core_copy` returns true only when a file was removed, the selection is clamped after a delete or a format. Bench: render PASS T327 Q7, Q8, Q9, Q10; `test_flashhealth q10`.
- **Q7-Q10 review (2026-12-19, branch `rel035-q710b`).** The pre-push review of Q7-Q10 found, and the branch fixes: M1 (Q8 answered from the page's last read) - at RETURN Free lost and Compact check `hc_fh_blocked()` first, then `hc_fh_invalidate()` and read again with the backup probe, then take the reason; the help line keeps the page's read; the Compact question says "Write the rewrite back" when a backup waits. M2 (a held RETURN formatted the drive) - after a delete the selection goes to the row before it (Compact), and a Format/Compact/Delete question takes a board RETURN only as a new press, by the rule of `fmtconfirm.h` (T111): not within 1 s of the question opening and not within 150 ms of the previous RETURN, so a held RETURN never answers (`g_ask_t`, `g_ask_ret`; the coordinator's QC: a 400 ms window alone let the first repeat, 250-660 ms after the press, answer; the host has no repeat flag, `fmtconfirm` uses the same time rule; a remote intent is not held back). M3 - `fh_delete_core_copy` returns `FH_DEL_REMOVED / NONE / REFUSED` from the drive before and after (a stamp removed alone is not success); control `fh_delcopy_stamp_only`. L1 help fits at 480p with all seven rows (bench measures every tab 3 help). L2 the Check line says `Next start makes a slot: <n> clusters` when a free run holds the slot (fh_ensure makes it; Compact says nothing to compact). L3 REST `field_step` on the four action rows takes dir 2 (RETURN) only; `set.freelost/compact/delcopy/format` are declared dir 2. L4 the Q9 bench reads the value label's own right edge. L5 `hc_ui_wiz_go("settings.delcopy")` is false when the row is not there. L6 the emulator walk no longer assumes a question on Compact or a copy row (not run). L7 the backup place is probed on tab entry, after an action and at the key, not at an Application slot step.
- **Board 2026-12-19 (Alex, integration package 325ce6a7 = merge of PR #421, host update .txu first).**
  - f_boot, S9: PASS. F8 tab 3 shows the boot check: the drive bar, the free and the lost space; the boot asks no question and says nothing of "damaged".
  - f_cores, S9 and #411: PASS. The A1200 core and trx64u start; no "no free run" space error.
  - f_again, S9: PASS. The next boot checks again.
  - f_keys, Q7-Q10: PASS. The actions of tab 3 run only on RETURN; LEFT, RIGHT and SPACE do nothing; a held RETURN never answers a question.
  - Open: S8's board half (the slots made at the first boot of the new host on a drive without them) has no card in this round. The spec stays IN PROGRESS until Alex says that S9's first boot covers it or a card is run.

**Board (Alex, 2026-12-29, build da63bdac): PASS.** D11, Compact runs to its end ("all fits, works", translated).
