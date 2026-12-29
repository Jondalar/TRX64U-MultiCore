# T373: import ROMs from a folder

**Status:** IN PROGRESS (2026-12-27): built on `host-features-040`, units and emulator pass done; board PASS 2026-12-28 with D6's repair (step `h1_roms`). Open: merge.
**Repo:** TRX64U-MultiCore: host application and its web page.
**Number:** T373 (registry: `TODO.md`).
**Origin:** #516 (host 0.4.0).
**Depends on:** T148 (Cores and ROMs), T239.3 P1-6 (the ROM needs in the `.cor`), T360 (board and page are one operation).
**Milestone:** M3.

## §1 The problem

- **P1.** A person has the ROM files in one folder and must put each into the right `cores/<core>/roms/` by hand, for each core.
- **P2.** On the web page a dialog with a long list shows 7 lines and has no way to the rest.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | A folder with subfolders on SD, USB, flash or a network drive: the list names what each core gets and what is still missing, before anything is copied | `test_romimport`, emulator |
| S2 | P1 | RETURN copies with a bar, each file is read back; `<-` stops; the result list says what each core has | `test_romimport`, emulator |
| S3 | P1 | A Kickstart is taken by size and version, under any name; the same bytes go once | `test_romimport` |
| S4 | P1 | A ROM that two cores need goes to each | `test_romimport` |
| S6 | P1 | What a core's `Auto` starts before the import it starts after it, whatever Kickstarts the folder holds | `test_romimport`, board |
| S5 | P1 | Nothing that is there is overwritten, the originals stay, a second run copies nothing | `test_romimport` |
| S6 | P1 | Two machines use one file name (`kernal`): the file in the folder named as the core is taken; without such a folder none is taken and the list says so | `test_romimport` |
| S7 | P1 | Files dropped on the page `Cores and ROMs` of the web page go through the same list and question | emulator with the page |
| S9 | P1 | A person's own folder with the name of the page's folder: nothing in it is changed or deleted, the page says why | `test_romimport` with two controls, emulator with the page |
| S8 | P2 | A list longer than the dialog scrolls on the page: two buttons, the arrow keys, PAGE UP and DOWN | `views.py`, emulator with the page |

## §3 Decision

- **D1 (ticket #516):** "Pick a folder on SD, USB, the flash or a network drive. Its subfolders are searched, too." "A list first: which cores get what, and what is still missing". "After RETURN the
  files are copied into `cores/<core>/roms/` with a progress bar, and checked." "What a core needs comes from its `.cor` (names, sizes)". "A Kickstart is taken as the Amiga cores take it: by
  size and by the version in the file." "A ROM that several cores need goes to each of them." "Only installed cores count." "A ROM that is there already is never overwritten, and the originals
  stay where they are." "drop ROM files on the page, the same function sorts them."
- **D2 (accepted by the coordinator as built, 2026-12-27):** the key **I** on the page `Cores and ROMs`, not a row of its own: tab 1 has 12 rows, a 13th does not fit at 480p. The page is a list without a cursor.
- **D3 (accepted, 2026-12-27):** a core that takes any Kickstart gets every different Kickstart of the folder, the version its Auto choice wants first, at most 8 (what it reads). A name longer than 39
  characters becomes `kick<version>-<revision>.rom`.
- **D4 (accepted, 2026-12-27; changed the same day after the second review):** files dropped on the page go into `/<drive>/trx64-rom-drop` on the first drive that is not the flash; the import removes
  that folder when it ends. The host knows the folder by a file in it (`trx64-rom-drop.id`, its content is compared). A folder of that name without the file is a person's: it is neither used nor
  emptied, and an empty one is taken. The page can name only the root of a volume, no other folder. Before, the folder was `rom-import`, and a person's folder of that name was emptied.
- **D5:** a page that scrolls says so (`HcPage::scroll`) and what its RETURN does (`HcPage::yes`); the web dialog draws the buttons from that, for every such page.
- **D6 The import never changes what Auto starts** (Alex, 2026-12-28, translated: "that is a really big mess then ... that must not happen"). It changes D3. A core whose folder has a Kickstart gets another one only when `Auto`
  still starts the same file; if the file's own name would come first, it gets the name by its version (`kick40-60.rom`), and if that comes first too, it is left out and the list says how many. An empty folder gets the first
  dump of the core's list; without a list the version Auto wants, its highest revision; two different files of that revision (3.1 (40.68) of the A1200, A3000, A4000) cannot be told apart: none is taken and the list says so.

## §4 Out

Files with unknown names, found by their checksum: #517, built in [T378](T378-rom-checksums.md).

## §5 Built

- 2026-12-26: `romimport.cc` (cores, walk, sorting, copy), `host_core_flow_roms.cc` (the job), the folder pick of the File Browser with its own title and legend, `cores.import` (the page's
  button comes from the declaration), `web.sys.romdrop` and `web.sys.roms`, the drop zone. `test_romimport` 41 checks passed on the Mac with a stub for the record reader.
- 2026-12-27, test round (`emu_host040.py`, 480p and 720p, board and page). Found and repaired:
  - A pick of a folder showed the File Browser's own hints (title line, "F formats this medium as exFAT", "A adds", "Z unpacks"). The keys never acted (`test_hostcore` now asks for every letter and DEL);
    now the title line says what is chosen and the panel what RETURN does. The same for the copy and move pick, the pick of a firmware to inspect, and the rows of the web page.
  - The note of the pick was cut at 480p.
  - A drop on the web page while the board was still reading Cores and ROMs was refused; the page now waits for the board, up to 40 s.
  - After an import the File Browser stays in the folder that was used, so a second import starts there.
- 2026-12-27, second review: D4 as it is now (`hc_roms_drop_*` in `romimport.cc`); a folder that could not be read to its end is used as far as it was read, and the list says so. A drop right after an import could leave its files on
  the drive: the board still read the cores and refused the import. The page now waits for the board before the files and after them. `test_romimport` 50 checks and two controls; `emu_host040.py --only=roms`
  (480p, board and page), with a person's folder of the same name refused and untouched.
- 2026-12-28, board: the import had put five Kickstarts of version 40 beside `AmigaVision.rom` (3.1 (40.68) A1200) into `cores/amiga1200/roms/`. `Auto` takes the first by name of version 40, which was then `amiga-ext-310-cd32.rom`
  (40.60 of the CD32): AmigaVision did not boot. With `Kickstart file` = `AmigaVision.rom` it booted (Alex). No file had been overwritten. Repaired by D6; `test_romimport` 96 checks, 0 failed, with this very folder as a case.
