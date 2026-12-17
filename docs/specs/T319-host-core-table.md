# T319 — The host reads every .cor once into one core table in RAM; the setup, F8 > Cores and ROMs and the ROM check read from it

**Status:** BUILT 2026-12-17 (branch `t319-core-table`), S1-S6 proven; S7 pending the board (Alex). For 0.3.4.
**Repo:** TRX64U-MultiCore — the host app only (`host/app/lib`: `coretable.*` and `coretouch.h` (new), `coremaint.*`, `hostfs.cc`, `host_core_cm.cc`,
`host_core_wiz.cc`, `hostui.cc`, and the three actions that write a `.cor`: `fwconvert.cc`, `host_core_flow_fileops.cc`, `host_core_flow_zip.cc`). No SDK
change, no core is rebuilt; it ships in the host update `.txu`.
**Number:** T319 (registry: the table in `TODO.md`).
**Origin:** Alex's board test of 0.3.4 (2026-12-17, T314 S2 note, translated): "Why does it load the cores 3 times on the way to Comparing ROM files?" Then,
on the explanation: "That is C++, isn't it? Why not one core array in RAM? Right at the start, then it is there for everything that has to read the cores,
and it updates itself only when I change something on the cores, or when I restart the wizard." And: "then into 0.3.4 too; an agent can do it separately."
**Depends on:** T314 (the setup's ROM step is the tour over F8 > Cores and ROMs), T318 (`known`).
**Milestone:** M3.

---

## §1 The problem

The host opens the `.cor` files again for every part that needs something from them. The interface `CmFs` (`host/app/lib/coremaint.h:32-38`) has
`core_name`, `core_roms` and `core_setting`; the board's implementation (`hostfs.cc:264`, `:299`) reads the file on every call. There is no shared table.

One run of F8 > Setup (2026-12-17, board, host a06e128b) shows "Reading cores" three times before "Comparing ROM files":

1. The step System Mode (`host_core_wiz.cc` `read_picture`, :153): every `.cor`, for its System Mode setting and name.
2. The step ROMs (`read_roms` -> `cm_rom_list`, `coremaint.cc:847`): every `.cor`, only for the tour text ($romcore, $rommissing, $romdir).
3. F8 > Cores and ROMs, where the tour goes (`scan_medium`, `coremaint.cc:631`): every `.cor` again, then the ROM files are compared.

- P1: the same `.cor` is read several times in one run; the person waits for each pass.
- P2: each part keeps its own copy of the names and ROM rows; nothing tells them that a `.cor` changed.
- P3: a change on the card (a `.cor` copied by FTP, installed, updated or deleted by the host) must still show.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The host builds the core table once (at its start, or at the first part that needs it if the start would get slower, measured): one read of each `.cor` (name, ROM rows, the settings the setup asks); counted reads per `.cor` = 1 | host unit test with a counting fake fs |
| S2 | P1 | One whole setup run (System Mode, folders, ROMs tour, F8 > Cores and ROMs, ROM check) and the F8 page opened again read no `.cor` a second time when nothing changed | host unit test, counted reads; menu simulator run |
| S3 | P2, P3 | A `.cor` whose size or date changed, a new `.cor`, a removed `.cor`: the next user of the table (F8 page, setup step) re-reads only that entry; the others are not opened | host unit test |
| S4 | P3 | The host's own actions on a `.cor` (install, update, delete, convert) update the table entry at once | host unit test of each action's path |
| S5 | P3 | A start of F8 > Setup checks the table against the card (size and date of each `.cor`) and re-reads what changed (Alex: "or when I restart the wizard") | host unit test |
| S6 | P1 | The table's RAM: bytes per entry and for `CM_CORES` entries, from the struct sizes, written in §5 (no "free" claim: where the bytes come from) | §5 |
| S7 | P1 | Board: F8 > Setup, the whole run: the cores are read at most once; F8 > Cores and ROMs opens without "Reading cores" when nothing changed | board step (Alex) |

## §3 Decision

- D1 (Alex, 2026-12-17): one core table in RAM, read once, for everything in the host that reads the cores; updated only when a `.cor` changes or the setup
  starts. In 0.3.4. Host app only.

## §4 Out

- The core apps: they never read other cores.
- The boot menu's own list and its identity check (hashes, `changed`), unless it reads names or ROM rows through `CmFs` too: then it reads from the table
  like the others. Checked while building: it does not (it reads through `cor_probe` over `FileSource` / `StartFs`). The only other `CmFs` user, the
  Config overlay's patch list (`host_core_cfgov.cc`), only lists folders; it keeps `hostfs_cm()`. The `.txu` survey reads the cores through its own
  `open`, not `CmFs`: out.

## §5 Decisions taken while building

- D2: the table is a `CmFs` in front of the real one (`coretable.h` `CoreTable`, `host_cores()` in `coretable.cc`). `hostui.cc` hands it to F8 > Cores
  and ROMs (`cm_env_ref`, :1545) and to the setup (`wiz_env_ref`, :1605); nothing else in the host asks a `.cor` through `CmFs` (§4). `cm_scan`,
  `cm_rom_list`, `read_picture` and the System Mode apply ask it as they asked the card before; their code is unchanged except for the progress (D7).
- D3: an entry is keyed by medium and file (`/<medium>/cores/<file>.cor`, case ignored) and holds the size and date of the `.cor`. The table checks itself
  with the listings every user already makes: a listing of `/` drops the entries of a medium that is not listed (a stick taken out); a listing of
  `/<medium>/cores` drops an entry whose `.cor` is not in it or has another size or date (`CoreTable::check`). No extra `stat`. The date is the FAT
  date and time (`date << 16 | time`, never 0) in both the listing (`HostCm::list`) and the read (`hostfs_stat`). A path that is no `.cor` of a
  `cores/` folder is passed to the card.
- D4: one read per `.cor`: `CmFs::core_read` (new, `coremaint.h:47`) gives the name, the ROM rows and the shared settings out of one open
  (`HostCm::core_read`, `hostfs.cc:327`: one `FileSource`, one `cor_probe`, record 6 read once and parsed once by `cm_read_record`). Before, every
  `core_name`, `core_roms` and `core_setting` opened and probed the file again.
- D5 (start or first use, measured): the table fills at the first part that asks, not at the host start. The numbers: T239.6 S10 (ue2emu,
  `docs/specs/T239.6-host-on-sdk.md:378`): "reading the cores 2.2-2.4 s (about 105-115 ms per .cor: two `cor_probe` opens, the roms/ and saves/
  listings)"; T297 (`docs/specs/T297-start-from-flash-power-cycle.md:232`): "the read of about 3.5 MB at about 240 KB/s". Record 6 of today's 20
  cores (compiled from `cores/*/app/desc.toml` with `tools/descrec.py`, 2026-12-17): 507 to 31962 bytes, 122034 bytes together, i.e. about 0.5 s at
  240 KB/s for the records alone, plus one open and probe per `.cor` (about half of the 105-115 ms above). A fill at the start would add about 1-2 s to
  every start for 20 cores, also to the starts that only start a core (Alex's simple-start rule: a start must not get noticeably slower). At first use
  the start costs nothing: menu simulator, `--first-start --keys UP`: no `[host] core table:` line before the first key. The first part that needs the
  cores pays one read per `.cor`, which it paid before too (two or three times). No new board timing was taken; S7 shows the board.
- D6: the shared settings (`coreapp/src/hostshare.h`, today one row, System Mode with PAL, NTSC, PAL-60, NTSC-50) are kept per entry as a bit per value
  with the core's store and the setting's default label (`CmShare`, `CM_SHARE` = 1 row). A setting the host does not share, or a row past `CM_SHARE`, is
  asked of the `.cor` each time (only the setup's System Mode step asks today). `test_coretable` checks that the table has no more rows than `CM_SHARE`.
- D7: a `.cor` the table holds is no step of "Reading cores" (`CmFs::core_known`): `cm_scan` counts and steps only the cores it reads
  (`coremaint.cc:702`, `:810`), `cm_rom_list` likewise (`:921`), `read_picture` too (`host_core_wiz.cc:166-171`). F8 > Cores and ROMs with nothing
  changed shows no "Reading cores"; "Comparing ROM files" stays as it was.
- D8: the host's own actions name the path they wrote or removed to the table (`coretouch.h` `core_touched`, a hook the table installs; header only, so
  the action units link nothing new): the file browser's copy and move (`fo_run`: target, and the source of a move), its delete (`hc_fo_delete_run`), the
  conversion of a `.cfw` / `.ue2` (`fw_convert`, after the rename) and Unzip (the zip's folder). A `.cor` the table holds is read again at once; a `.cor`
  it does not hold is read when a part asks; a folder drops every entry below it. A `.txu` install writes the flash and power-cycles the board: the table
  is gone with the RAM. A `.cor` written from outside (FTP, REST, a PC) is found by D3. Not caught: a `.cor` replaced from outside by one of the same size
  and the same FAT date and time (2 s steps; a board without a set clock writes one fixed date) until something else of it changes or the host restarts.
- D9: a table that is full (`CM_CORES` = 64 entries, as many as a scan reads) answers from a spare entry that no lookup finds: that `.cor` is read at every
  ask, the answers stay right. No memory for an entry's rows: the entry is not kept and the `.cor` answers as one that cannot be read; the next ask reads it
  again.
- RAM (S6), RISC-V sizes (`riscv64-elf-g++ -march=rv32imac -mabi=ilp32`, `sizeof`): `CtEntry` 212 bytes; `CM_CORES` x 212 = 13568 bytes;
  `sizeof(CoreTable)` 13792 bytes (64 entries, the spare, the vtable pointer, the card and the counter). Static: `host_cores()` holds it as a function
  static, so the 13792 bytes are `.bss` of the host image (they move the image end; the RISC-V build's link and `cor_pack.py`'s region check see them).
  Heap, per kept entry: the packed ROM rows (5 x 4 bytes per row plus the role and the names): today's 20 cores 0 to 1322 bytes (pet 1322, c128 944),
  6356 bytes together, plus the allocator's block header per entry. Heap, only while one `.cor` is read: `CmCoreRead` 6604 bytes, the record buffer (its
  size, at most `DESCREC_MAX_SIZE` 128 KiB; 31962 bytes for the C128 today) and one `DescRecord` (103144 bytes) for the parse; the last two were taken
  for every `core_roms` and `core_setting` call before. `CmEntry` stays 72 bytes (the new `mtime` sits in the padding before `size`).

| # | Evidence |
|---|---|
| S1 | `tests/hostapp/test_coretable.cc` over a card that counts reads per `.cor` (5 `.cor` on SD and USB0, one without a record): "T319 S1: cm_rom_list over 5 .cor: reads per .cor 1 1 1 1 1, asked of the card directly 0, entries 5"; "T319 S1: c128 System Mode PAL-60: store "C128 Settings", default "PAL"; rows 11 (c128), 14 (pet), 4 (trx)" (the answers equal the card's own, row by row); "PASS: 0 failed". PASS |
| S2 | Unit: "T319 S2: setup run + F8 page twice: reads per .cor 1 1 1 1 1 (direct 0); Reading cores steps: System Mode 5, ROM tour 0, F8 0, F8 again 0". Menu simulator (`MENUSIM_HOST_TREE=wiz tools/menusim/run.sh --host --mode 720p --edid %T_wiz/edid60.bin --first-start`, keys RETURN x22 (the whole setup), DOWN x10, RETURN, ESC, RETURN (F8 > Cores and ROMs twice)): 20 `.cor` in the tree, 20 lines "[host] core table: /SD/cores/<core>.cor read (n reads)", all during the System Mode step, none twice, none after "[host] setup: ended"; the page shows all cores with their ROM rows. PASS |
| S3 | Unit: "T319 S3: changed size, changed date, new, removed, stick out: reads 8 in all (5 + 3), c128 read 1 time(s), entries 4". PASS |
| S4 | Unit (table): "T319 S4: touched .cor read again at once (read 2 times then), deleted dropped, a folder drops what is below it, the next list read 5". The actions' own units, the hook recorded: `test_fwconvert.cc` (the converted `/SD/cores/vendor.cor` named once; a failed read names nothing) "test_fwconvert: 0 failed"; `test_txp_host.cc` (a copy names its target, a delete names the deleted file) "test_txp_host: 197 checks, 0 failed"; `test_hostzip.cc` (Unzip names the zip's folder) "test_hostzip: 49 checks, 0 failed". PASS |
| S5 | Unit: "T319 S5: setup start after a date change and a new .cor: 2 steps, reads 7 in all (5 + 2)". PASS |
| S6 | The RAM paragraph above; the 64-bit sizes from the unit: "T319 S6: sizeof(CmEntry) 72, sizeof(CtEntry) 224, CM_CORES 64 entries 14336 bytes, sizeof(CoreTable) 14584 (pointer 8 bytes); per read on the heap: CmCoreRead 6936; packed rows c128 944, pet 1322, golden 497 bytes". PASS |
| S7 | Pending: Alex's board step (F8 > Setup, the whole run; then F8 > Cores and ROMs again). The console shows one "[host] core table: ... read" line per `.cor`. |

Not run (brief, 2026-12-17): the RISC-V build and the whole test suite (`tools/dev.sh`), left to the coordinator. Run once by hand: `test_coretable`
(new, in `tests/hostapp/run.sh`), `test_coremaint` and `test_wizard` (over the changed `coremaint.cc`), `test_fwconvert`, `test_txp_host`,
`test_hostzip`, and the first block of `run_fmt.sh` (`hostfs.cc` compiles and links, "test_mediasniff: 25 checks, 0 failed").
