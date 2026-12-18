# T327 — The flash drive never blocks a start: reserved slots, a check at every boot and update, an F8 page to tidy it

**Status:** IN PROGRESS (2026-12-18): D10 built; D1, D3, D5, D6, D7, D8 built as logic (`flashhealth.h`, benches S1-S6, S8 green); the F8 page (D4, S7) built in UI-2 (render bench, pictures); its ue2emu `ux-review` and the board run (S9) are open.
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
  medium is `/SD/flashdrive.bak` (else a USB stick). The backup file is a container of records with a CRC-32 per file and a closing record; at the next boot `fh_ensure` finds a
  complete one and completes the rewrite before it checks anything. Refused (compactable false, text in the check): more than 160 files, a name with a character outside
  0x20-0x7E, cross-linked or broken chains. Lost clusters are freed inside a compaction only when every one of them lies in a freeable chain.
- **Boot check** runs in the guard's background job at every start (`guard_board.cc`, before the provisioning), the update's check through `guard_prepare_copy` (`guard.h`, hook set
  by `guard_board_install`) in the update write loop of `host_core_flow.cc`. A slot that exists but is smaller than the setting is made again (the core copy in it goes) only when a free
  run of the setting exists; it is never a reason to rewrite the drive.
- **Not built here:** the F8 page and its picture (S7, UI-2), the persistence of the application slot setting in host.cfg (`fh_board_set_app_clusters` is the entry; the page's
  setting calls it at every start), the list of applications for the "larger than the setting" hint (`FhCoreApp[]` is the input of `fh_check`; the page fills it from the core table).
- **The page (S7, UI-2, 2026-12-18, branch `rel035-ui2`).** F8 tab 3 "Flash" (T328 D9) is `host/app/lib/host_core_fh.{h,cc}`, drawn by `hostui.cc`: a box with the map of the
  drive (each cell the clusters it stands for; a cell with a lost cluster shows lost, else its most frequent class: free, slots, files) and the lines Largest free run (with
  the free clusters as "N free in pieces" when they are not one run: the sum is never named as free space), Lost / bad, Slots (bitstream, app, recovery: their clusters, "split"
  when not one run), Check (the first of: a core over the setting, a slot to make, lost clusters, fragmentation, "Nothing to tidy."). The rows: Application slot (D6),
  Protect Flash from updates, Backup while compacting (D7: DDR2 or the medium of `fh_board_sink_medium`), then after the divider Free lost clusters, Compact (asks, naming the
  backup place), Delete the core copy (D4, D8), Format flash drive (D10). Compact shows "<what> <n> % (<- stops)" in the note; `hc_fh_busy` keeps a second action from starting.
  - The D6 hint: on opening the tab the note says "<name> needs <n> clusters: raise the Application slot" for the first core over the setting; the Check line says it short.
  - The setting is the store "Flash" (0x48535405) of host.cfg, item "Application slot", 256-1024 clusters, default 512 (`hostsetup.h` `hs_app_slot`, `hs_app_slot_set`):
    LEFT/RIGHT step 64 clusters, stored at once and handed to `fh_board_set_app_clusters`; `hostui.cc` hands the stored value over at every start before
    `guard_board_install`. Unit: `test_hostcfg` "T327 S7 [Flash]" (512 by default, 640 read back, a failed write keeps the value).
  - `FhCoreApp[]` comes from the boot menu's entries that are large and have an application part (its size in clusters, rounded up), not from a separate core table: the
    boot menu is the list of cores the host knows.
  - Evidence: `PASS T327 S7` and `PASS T328 S17` in `tests/hostapp/render/run.sh` (the rig's drive, tidy and fragmented: order of the rows, the map, the numbers, the note, the
    setting stored and set, the backup place in the question, free lost, compact); MODES draws the tab fragmented and its question at six modes; pictures at 480p, 720p,
    1080p (tidy, fragmented, the compact question).
