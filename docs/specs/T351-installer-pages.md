# T351 — The installer talks to a person like a BBS: what happens, a few questions, a summary, one progress bar

**Status:** IN PROGRESS (2026-12-28: the look of D18 and D19 built and played through in the emulator, section 5; S11 PASS by Alex 12-28, `ux-review` PASS with its findings repaired; open: S13 and the board parts of S7 and S12, Logiker's logo (D7), and one comparison of S8/D5 that could not run).
**Repo:** TRX64U-MultiCore — the first installer (`trx64host_update_<version>.ue2` / `.cfw`), `vendor/gideon/software/application/update_u2p/update_trx.cc`, its character set, `tests/updater`. No gateware, no `coreapp/` or `uicore/` code.
**Number:** T351.
**Origin:** Alex, 2026-12-22 (translated): "How much would we have to bend to open up the installer (ue2/cfw) too for 0.4.0? ... we could make a PETSCII TRX64 logo, ask a few parameters, something like: do you want to take your settings along? shall the running firmware be the default at boot? onto which device do you want to install? And that in 'nice' ... one should be able to play it through with the emulator." After the drafts: "Yes of course 0.4.0 ... and that even looks good already!" Issue #488.
**Depends on:** T135 (the installer), T240 (all cores, folders), T265 (the recovery program and its record), T347 (`menu.cfg`).
**Milestone:** release 0.4.0; built after 0.3.7.

---

## §1 The problem

A person installs MultiCore over a stock firmware. Read from `update_trx.cc` on 2026-12-22:

- **P1 Orientation:** the installer is a scrolling log with popups. Nothing says beforehand what will happen, what is backed up and how to get back.
- **P2 Choices:** the medium is asked in a popup (SD or USB, only when both have room). What starts at power-on is fixed: the old firmware (`default=0`, `direct=1` in `write_boot_cfg`).
  The cores beside the update file are always copied. The settings of the stock firmware stay in their flash pages and are in the backup, but nothing says so.
- **P3 Consent:** two warranty popups come first, before the person has seen what is going to be done; there is no summary before the first write.
- **P4 Progress and end:** each step prints its own counter; an error stands somewhere in the log; the end says only that the machine switches off.
- **P5 More than 32 cores:** the installer's list ends at 32 (`BOOT_ENTRIES`), the host's menu holds 256 since T347.
- **P6 Trying it out:** the emulator runs exist only as headless scripts; nobody can play the installer through by hand.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1 | Welcome and "What happens" show logo, firmware now, package, the steps and the sentence about the settings; every page fits 40 x 25, nothing touches the edge or is cut with the longest names | emulator pictures, `ux-review` |
| S14 | P1 | The text types itself; a key shows the rest at once, and that key answers no question. The next question scrolls the older text away below the logo, never the question itself | emulator pictures and `tests/updater` |
| S2 | P2 | RETURN on every question: medium with the update file, old firmware at power-on, all cores copied. The result on flash and card is that of today's installer | `tests/updater` (`emu_check.py`) |
| S3 | P2 | Each other answer has its effect: the other medium; the boot menu at power-on; no cores copied. A question with one possible answer is not asked | `tests/updater` |
| S4 | P3 | The summary names place, backup, number of cores, power-on choice and what is written, and the warranty sentence. Cancel is selected; Cancel or the menu button writes nothing, neither flash nor card | `tests/updater`, flash and card images compared |
| S5 | P4 | One bar runs from the first backup byte to the last flash sector without going back; "Do not switch off" stands while the flash is written | emulator pictures |
| S6 | P4 | No room, a card that fails, a file that does not copy: the page says that nothing was written to the flash, why, and what to do | `tests/updater` |
| S7 | P4 | A flash step fails three times: the page says what comes next, RETURN starts the old firmware out of the RAM with the flash broken, and from there its own update file installs it again, the flash drive formatted. Control: the copy in the RAM is damaged - it is not started, the page says so | `tests/updater` (the existing fault points); board (Alex) |
| S8 | P4 | A power cut at the existing cut points leaves what it leaves today; control: the existing controls of `emu_t265_record.sh` still bite | `tests/updater/emu_t265_record.sh` |
| S9 | P5 | 40 cores beside the update file: all 40 are copied and are in the host's menu | `tests/updater`, then the host's start |
| S10 | P1-P4 | An update over MultiCore and the restore of a backup use the same pages with their own texts; the question about the settings of a restore stays | `tests/updater` |
| S11 | P6 | One documented command opens the emulator's window at the welcome page; the installer can be played through with the keyboard, for .ue2 and .cfw | by hand (Alex) |
| S12 | P1-P4 | Every page works with the C64 keyboard, a USB keyboard and a joystick alone | emulator; board (Alex) |
| S13 | all | Fresh install over a stock firmware on the board, and the way back | board (Alex) |

## §3 Decision

- **D1 A dialogue like a BBS** (Alex, 2026-12-22: "UX like a BBS dialogue?" - "Yes"), on the C64's own text screen (40 x 25, a colour per character). No LVGL: the installer runs under the stock bitstream.
  - The logo stands on top as on a login screen; below it the text types itself line by line, and the answers given stay on the screen above the next question. A key shows the rest of the text at once.
  - A question shows its answers with their letter, the default selected. Three ways to answer: the letter, the cursor keys and RETURN, the joystick and fire.
  - The summary with the warranty sentence and Install / Cancel, the progress bar and the error pages are still screens of their own, without effects.
  - `CONNECT` at the start and `NO CARRIER` when the board switches off; no more of the modem than that.
  - The contents are those of the drafts in section 6 (steps, questions, defaults, texts); its welcome, "What happens" and question pages become the dialogue of section 6.1.
- **D2 Three questions at most**, each with a default that is safe: medium; what starts at power-on (default: the old firmware); copy the cores found (default: all).
- **D3 The settings are not asked.** The installer does not touch the pages of the stock firmware's settings and they are in the backup; a sentence says so. The question "Restore your settings from the backup?" of a restore bundle stays.
- **D4 The warranty is one sentence on the summary**, above the buttons, and replaces both popups of T135 D9 (Alex, 2026-12-22: "I mean it exactly like that"). Cancel is the selected button.
- **D5 What writes and checks the flash does not change**: order, retries, the recovery program and its record. `install_cores` is split into plan and execution, so that the summary comes before the first write to flash or card.
- **D6 Our own character set.** The installer links its character set (`roms/chars.bin`, 2 KB) and copies it to $0800; it gets one of its own with the graphics characters the logo, the frames, the choice marks and a bar that grows by the pixel need.
  Every added character is drawn by us: the C64's character ROM is not shipped. The stock file stays as it is for the other applications that link it.
- **D7 The logo** is PETSCII and is made by Logiker (Alex, 2026-12-22). Agreed form: the uppercase/graphics set only, screen codes and colours one byte each, at most 40 x 10 (about 36 x 8 is best), one background colour
  for the screen. We redraw the characters it uses for our own set (D6). A plain block logo stands in until it is there; the credit line below it and in the release notes: "Logo by Logiker" (Alex, 2026-12-22).
- **D8 Readable colours:** no red text on blue; warnings are light and stand apart. All text keeps a margin of one character.
- **D9 The list** is written as `menu.cfg` in T347's format with up to 256 entries when the package's host knows it.
- **D11 A flash step that failed three times: the old firmware is started without the flash** (Alex, 2026-12-22, translated: "then the installer should start the original firmware by a soft boot and tell the user before: I start it now, and YOU
  do an original install after that, please, with the flash formatted!"). It replaces "Do NOT switch off" for ever (`stop_failed`).
  - Before the first flash write the installer reads the old application from the flash into the RAM and keeps its checksum. The old bitstream is still in the FPGA, so the application is all that is missing. On failure the
    copy is checked, moved to its load address and entered. No restart of the FPGA: that would read the broken flash. The code exists (Alex: "our softboot.u2a did that too, the code for it is there already"):
    `vendor/gideon/apps/softboot/src/softboot.c`, `copy_and_jump` (no stack, refills the instruction cache) after `machine_handover`; its emulator test is `tests/e2e/firmware/softboot_app_test.py` in the 1541ultimate repository.
  - The page before it: what failed; "Your old firmware starts now from memory. The flash is NOT complete: do not switch off. Install the original update file of Commodore or Gideon now and answer Yes when it asks to format the
    Flash Disk." RETURN starts it. The original updater asks "Reformat Flash Disk?" itself.
  - Over an installed MultiCore the same way starts the old host; its page names the update or the backup.
  - When the copy does not check, the page says so, names the backup and the manual's chapter 14, and offers "Try again".
- **D12 The original update file at hand** (Alex, 2026-12-22: yes): the page "What happens" advises to have the update file of Commodore or Gideon on the SD card or a USB stick before the installation. It is advice, no
  condition: the installer does not look for the file.
- **D10 Built in one piece** for 0.4.0, no stages.
- **D14 The look is open again** (Alex, 2026-12-25, translated: "I am not quite sure about BBS and let Codex make mock-ups on the side"): D1's BBS dialogue waits for the drafts; questions,
  pages and D2 to D13 stay. Nothing of the look is built before Alex has chosen.
- **D15 The look** (Alex, 2026-12-27, with a mock-up made by Alex in Petmate, `T351-installer.petmate`; translated: "there is a mock-up of how it shall look"): it settles D14 and
  replaces D1's BBS dialogue and D7's logo. Black screen; TRX64 in white and MULTICORE in blue in PETSCII on top; one line "Installer <version>" and "Step n / 9"; one bar over
  the full width (green, a grey dither at its tip); below it the step: heading, a short text at the left, the answers at the right, the chosen one green with a check mark.
  The logo, the line and the bar stay on every page; only the six lines below them change.
- **D16** (Alex, 2026-12-27, on the drawings of all nine steps, translated: "it is only a mock ... if you can show the room too, gladly"): the mock-up is the model for the look, not for
  every letter; each medium is offered with its free room. The nine steps: medium, settings, power on, cores, ready (summary, warranty, Cancel selected), saving the firmware, copying the
  cores, writing the flash, installed. A step that does not apply is not shown and not counted. No welcome page: the first question is the first page; D12's advice stands on the summary.
- **D17 (Alex, 2026-12-27, translated: "I want to change the design anyway, so why go on testing the installer?"):** Alex changes the design again, perhaps with a font of its own (256 characters of 8 x 8,
  in the hires text mode with 16 colours or in the multicolour text mode, where a character of colour 0-7 stays hires). The emulator round and the figures of the manual come once, after it.
- **D18 The new look** (Alex, 2026-12-28, translated: "instead of the high logo only 1/4 of the height of the screen ... perhaps MultiCore in a bar with inverted characters? Then more details in
  the text"; of three drafts: "A, but MultiCore 0.4.0"): TRX64 in white stripes, four rows; below it a blue bar with `MultiCore <version>` in inverted characters; the rows below hold more text.
  Drawing: `T351-mock2.png`, made by `T351-mock2.py` (names and numbers are examples). It replaces the logo and the row plan of D15; the nine steps of D16 stay. `F1 back` in the drawing is a
  proposal of Claude, not decided. Mock-ups only so far, nothing built.
  The nine pages as a Petmate workspace: `T351-installer-2.petmate` (own characters as its font). Alex revises the texts there (2026-12-28); building waits for that file.
- **D19 Colour effects, only three** (Alex, 2026-12-28, translated: "only a little of it: make the highlight of the selection clearer; warnings; the rainbow logo at the end sounds cool. No more."):
  the selected answer, the warnings, and once a rainbow through the logo on the page `Installed`. Everything else stands still. Colour RAM only, one colour per character. Proposal of Claude for the
  form: the selected answer is an inverted green bar over the whole row that breathes slowly; a warning goes softly between yellow and white, no hard blinking; while the flash is written the colour
  moves on only between two blocks.
- **D13 Where things live** (Alex, 2026-12-24): the installer asks "Where do you want MultiCore to be installed?" (SD or a USB medium) and "Where shall the settings
  reside?" with two answers: "Flash (/Flash/trx)" and "MultiCore folder (KINGSTON)", the medium just chosen (Alex: "better would be", translated). The first replaces the question for the medium of backup and cores; with the second there are four questions at most (changes
  D2). The settings are MultiCore's own; those of the stock firmware stay untouched (D3). Only media that are there are offered, each by its name with its free space ("SANDISK  USB stick  7.9 GB free";
  Alex: "of course the installer must show the USB stick, with its free space", translated). The pointer: T358 D6, D8.
  A new installation makes the folder `/MultiCore` with `cores` and `trx` in it; when MultiCore is there already in the root of the chosen medium, that layout stays (T358 D12).
- **D22 Accepted** (Alex, 2026-12-28, after playing it in the emulator, translated: "I have the installer in the emulator, that is really good like this! Logiker will surely make us a 'nicer' logo, but like this it is already really good"). Pages, order and texts stay. The block logo ships until Logiker's (D7) is there; the release does not wait for it.
- **D23 Moved, not copied, on the same medium** (Alex, 2026-12-29, translated, after an installation of 0.4.0-rc1 from a USB stick that copied every core on that stick: "that is nonsense, isn't it?",
  "Yes please, it is unbearable otherwise"). When the update file lies on the chosen medium, its cores and applications are renamed into the MultiCore folder: no bytes are copied, no room is needed, nothing is read
  back. The page asks "Move the cores?" and says so. Another medium: copied, read back and compared as before.
  - Before the first move the package folder gets `moved-cores.txt` (`<name in the package>|<path from the root>`, written whole as `moved-cores.new` first). The next run of the same file reads it and finds the cores
    where they are: after Cancel, a power cut, or the stock firmware put back. A core of the list is never moved again (it may belong to an installation in another folder): it stays, or it is copied.
  - No list, no moves: when it cannot be written, or a rename fails, the file is copied as before. `registry.u2a`, `netdrives.u2a` and the `.source` records stay in the package folder and are copied.
  - A core's record follows the core at once, not after the last one.
  - An older core at the target is put aside (`.old`) until the new one is there. One of the same size is compared, not replaced: after a power cut inside a rename both names can stand for the same clusters.
    A file that cannot be moved is copied only when there is room for it. An update file that lies in a folder `cores` moves nothing out of it.
  - Not run: a power cut or Cancel between two moves (read by the review, 2026-12-29).
  - Proof: `emu_t351` `s1_default`, `s9_many` (moved, the list), `s13_again` (the same file again, same folder and SD card), `s13_edge` (older and equal core at the target, no list possible), `s1_long`, `s6_copy`, `s4_cancel` (copied to the SD card).

## §4 Out

- The update inside MultiCore (`.txu`): it runs in the host with its own pages.
- Choosing single cores in the installer: the menu and F5 do that.
- The choice of the board: the installer recognises it and refuses a foreign one.

## Open

- D11: the start of the old firmware out of the RAM works in the emulator (S7 in section 5). The emulator's ESP32 and USB are models; the start on the board is still to be seen (Alex, with S13: it needs a flash write that fails, so only a test build can show it).
- Whether a stock firmware that runs as a core reads its settings from the same flash pages: to be measured before the sentence of D3 promises more than "they are not touched".

## §5 As built

**D20 Alex's texts** (2026-12-28, translated: "I have revised the texts in the petmate file. Please adapt it"): the texts of the pages are the ones of the revised `T351-installer.petmate`. With them:
- the last page says "The machine reboots itself now.": the installer sends the ESP32's restart command (a power cycle) after the five seconds, for the update and the restore too, where it switched off before;
- "F1 back" stands in the hint of the questions, so it is built: the page before with the answer given there; on the first question it leaves like RUN/STOP; it works on the summary too, and its hint stands there since the UX review of 0.4.0 (2026-12-28; the mock-up drew none, so the FPGA type is not on that page).
  The FPGA's name gave way to it on these pages and stands on the others;
- the session's own changes to the words: "Press R in Filebrowser" (the key was missing) and "ends the warranty" (grammar). The page for a medium with an old folder `cores` keeps its first line, "Its folder cores stays in use."

**D21 The first question comes sooner, and the pages say what happens** (Alex, 2026-12-28, on the sums of the old firmware moving into the backup: "yes please, rebuild it like that right away and then also say clearly in the display
what is happening", translated):
- Before the first question only what the questions need: the file is checked (with a percentage, both sums in one pass), the kind and the size of the old firmware are read, media and cores are looked for. The page "One moment"
  shows these three as a list with marks and says that nothing is written yet.
- The sums of the old firmware (for the restore bundle and for its core, `old_sums()`) are made at the start of the backup, in one pass over the flash where it was read twice, inside the bar; the page says
  "Reading your old firmware and computing its checksums.". The menu button cancels after it, nothing is written then.

**State 2026-12-28:** D18 and D19 built (commits `dd582f842`, `b5d054c5b`). Built on GitHub (`tools/dev.sh update`, run 52296765617). One emulator round on run 52284490444's build; what it found was repaired (the menu button, B15)
or was a fault of the test scripts, and only the scenarios concerned ran again, on the second build. Unit tests: run 52284488953 green (`test_regload` 54 checks, 0 failed).

Files:
- `docs/specs/T351-installer.petmate` -> `tools/installer_screen.py` -> `update_u2p/trx_screen.h` (rows 0-11: logo, the bar with the version, frame of the progress bar; `--take` copies Alex's Petmate file with the glyphs it uses, no other character set bytes) and
  `target/u64ii/riscv/update_trx/chars.bin` (D6). `--check` compares, `--render` draws a page dump. The Makefile takes the `chars.bin` of its own folder before `roms/`, so the other applications
  keep theirs.
- The character set is the mock-up's own: shapes in codes $14 to $1B and $80 to $8F are ours, letters stay at their ASCII codes, a selected row is the same glyph with code bit 7 (reverse).
- `update_u2p/trxpages.{h,cc}`: the page functions, no hardware (heading and `Step n / 9` in row 8, the body in rows 12-23, the hint in row 24); `trxtexts.h`: the texts of the pages in one place (a few composed lines
  still stand in `update_trx.cc`); `tests/updater/pages_dump.cc` draws the pages on the Mac.
- `update_u2p/update_trx.cc`: `plan_setup` (questions, nothing written) and `run_setup` (the work) replace `install_cores`; `update_or_restore` is the same for the update and the restore;
  `write_firmware` holds the write, check and retry loop as it was (D5). The lines of the write and check functions go to `say()`: an error page shows the last one.
- D11: `keep_old_app` before the first flash write; `old_app[]` lies in the image's `.bss` behind 0x03800000 and is 0x1E0000 bytes (the biggest application slot); the heap behind it ends at
  0x04000000. `old_app_jump` copies it to the load address of its record (0x00030000 for Commodore and Gideon).

Decisions made while building (by the session, not by Alex):
- **B1** Cancel and Install stand in the row of the heading, not in the last row as in the mock-up: the summary needs all five rows below it (place, power on, D12's advice, two rows warranty).
- **B2** The page of a failed flash step also offers "Try again", in both cases of D11.
- **B3** No copy of the old firmware is kept when a MultiCore core started the installer: the flash then holds the host, and its application does not run on the bitstream of a core. The page offers
  "Try again" and names the backup.
- **B4** A medium with room for the backup but not for the cores is offered; the page of the cores then says that they do not fit.
- **B5** Every refusal leads back to the menu; some switched the machine off before.
- **B6** "Boot menu" is `direct=0` in `boot.cfg`. A `boot.state` of an earlier installation would win over it and is removed, a `menu.new` too.
- **B7** The registry app and the network drives go to the flash drive also when no cores are copied: they belong to the host.
- **B8** The test install of a test package (T53) keeps its line by line view: its report is a list for named testers.
- **B9** The answers of the medium show the name of the volume and its room; the name the medium gives itself stands under the text at the left for the chosen one.
- **B10** The pages show no version of the old firmware before the last page; the names of the drives are the ones of the file browser.

- UX review of 0.4.0 (2026-12-28): the button of "Ready to update" says Update (`TX_UPDATE`), a page with one answer names only RETURN (`TX_FOOT_ONE`), the three summaries have a key hint. Seen in the pages of
  `tests/updater/pages_dump.cc` (`0 FAIL`), not in the emulator.

### The scenarios (D18, D19; 2026-12-28)

Emulator: ue2emu, `--board c64u`, started from Commodore's own 1.1.0 (1.2.1 for the XC7A100T) through its file browser. Scripts: `tests/updater/emu_t351.sh`, `emu_t265_record.sh`, `emu_t512.sh`, `emu_t135.sh`, `emu_t53_100t.sh`.

| # | Evidence |
|---|---|
| S1 | PASS `s1_default`, `s1_long` (a card of three partitions, `/SD/Part2`), `s1_other` (cores for the other FPGA): every page as a picture, nothing cut, nothing on the edge. The independent `ux-review` is open |
| S14 | Gone with D15/D18: the pages do not type themselves |
| S2 | PASS `s1_default`, `emu_t135` s1, s5, s6, s8, `emu_t351` `s2_host` (the host starts, C= held brings the menu with all 23 entries), `s2_gpt`. The preselected place of the settings is now the MultiCore folder (B16) |
| S3 | PASS `s3_other` (the SD card, `Flash`/folder, boot menu, no cores), `s9_many` (one medium: not asked) |
| S4 | PASS `s4_cancel`: RETURN on Cancel, the menu button on the summary (flash, card, stick byte-equal), the menu button while the cores are copied (flash byte-equal) |
| S5 | PASS `s1_default`: the bar never goes back over 150 pictures; `DO NOT SWITCH OFF!` in every picture of the flash step |
| S6 | PASS `s6_noroom`, `s6_unplug`, `s6_copy`, `s6_gone`, `s6_nomenu`, `s6_norec` |
| S7 | PASS `s7_start` (the old firmware starts from the RAM and its own update file installs it), `s7_control`, `s7_ours`. The start on the board is not seen |
| S8 | PASS `emu_t265_record`, 0 FAIL (full, three cuts, four mutants red as they must). PASS `emu_t53` write-protected flash. NOT RUN: `emu_t53` "S6 50T as before" compares with `old50.cfw`, built by the installer before T351; that file is gone and cannot be built here (the script reports FAIL). The new installer's regions equal the package's; no erase, write, verify or guard line changed with D18 |
| S9 | PASS `s9_many`: 40 cores, the host reads 41 entries |
| S10 | PASS `s10_update`, `s10_restore`, `emu_t135` s9, s10, `emu_t53` over MultiCore and the way back on both parts, `emu_t512` 0 FAIL |
| S11 | `tests/updater/play_installer.sh` and `... cfw`, each tried once by script (PLAY_TRY=1) on a new kit, to the host's menu. By hand: Alex |
| S12 | PASS `s12_usbkey`, `s12_joy`; the C64 keyboard in all others. Board: Alex |
| S13 | Board, Alex |

`emu_t53` in all other parts: 100T test install, refusals, install on both FPGAs, the release package with 53 cores for each: PASS.

Found in the pictures, not by a check (all PASS): the pages drawn after the test menu of a test package scrolled up, the logo was gone and headings stacked (a popup of the test menu switches scrolling on again).
Repaired (`ce77d15d3`); `emu_t53` ran again on the new build.

Seen on the first start of the host after an install, C= held: "The USB stick is back. Restart to use its settings and cores." The boot menu forced by C= does not wait for the settings stick (in the emulator it enumerates about 2 s later). Host behaviour (T358), not changed here; more visible since B16.

Installer without its blobs (code, constants, data): 329,232 bytes before T351, 340,328 now (+11.1 KB); the `.ue2` of a release 6.43 MB before, 6.44 MB now. Its image may reach 0x03800000: the largest package possible (both bitstreams, application and recovery program at
their limits) ends at 0x037B2360, 311 KiB below. `.bss` 0.10 MB before, 2.15 MB now (the copy of the old firmware); the heap starts at 0x03A0D25C, 4.9 MB below the hand-over page (0x03EFF000).

Repairs of the earlier rounds:
- **R1** the eighth bit of the character code did not reach the screen (`output_raw` takes seven): the tip of the bar showed letters. It goes as the reverse flag now.
- **R2** the lines `n files left out` and "cores for another FPGA" of the old log had no page: a question for the first, a line on the page of the cores or a question for the second.
- **R3** the FPGA type, which the manual and the release text tell people to read on the installer's screen, had gone with the header: it stands behind the version, `Installer 0.4.0 (50T)` (**B11**, by the session, not by Alex).
- **R4** the name of a stick is written with one space between vendor and product, cut to 14 characters.
- **R5** `tests/hostapp/run_guard_installer.sh` still named the files of the host before they moved to `host/app/lib`.
- **R6** the menu button did nothing: `C64::checkButton()` returns at once in an updater. The installer reads the button's register itself.

### The independent review (2026-12-27) and what was done

Repaired by reading, in the code only; proof: the round after the new look. The tree with them builds (`tools/dev.sh update`, run 52100373192: the `.ue2` of a release 6,445,476 bytes). Unit tests
(run 52100493243): `coreapp` green, `hostapp` red in one unit, `regload`: `REGAPP_ABI` did not follow the change of `setloc.h`; it does now (`tests/hostapp/regabi.py --check` green, the unit not run again).

| # | Finding | Repair |
|---|---|---|
| F1 | A failed flash step over MultiCore told the person to run a vendor's update file and to format the flash drive | Words of its own: this file again, or the backup by the name of its `.CFW`, the file a person can run. MultiCore started this way shows its menu |
| F2 | A GPT stick was no medium: "No SD card and no USB stick found" for a person who started the installer from it | The updater reports a drive that the file manager has mounted (`fm_updater_drive_mounted`), as the host does: a volume without a serial number, the settings then live in the flash. A GPT medium with two or more data partitions stays unseen, as in the host |
| F3 | Boot menu not written and "Go on": the last page still promised the old firmware | It says that the boot menu could not be written, that the MultiCore menu comes up, and to add the cores there |
| F4 | The application in the flash was kept for the start from memory also when another firmware runs than the flash holds | Kept only when both are MultiCore's or neither is (`TRX_ICAP_ID_REG`, `installed_app_marked`) |
| F5 | A recovery program that could not be written was told nowhere | Two yellow lines on the last page |
| F6 | The reason of an error page could be one of an earlier step, or stood behind the file name and was cut away | The line is emptied in front of each step; the reason stands first |
| F7 | The medium was asked for once and never looked at again | Name, serial number and size are compared when the work starts; otherwise a page, nothing written |
| F8 | An existing `menu.cfg` was overwritten | Kept as `menu.bak`, the host's own name for it; the same list again leaves an earlier `menu.bak` alone |
| F9 | Files with names of 64 letters and more were left out without a word | Counted and asked, with words of their own |
| F10 | The host told a missing medium once only (`setloc_said`) | Reset when the medium is back |
| F11 | The sentence of D3 stood on no page | On the page of the settings; "Its settings are in the backup too." while the backup is written, also when that page is not asked |
| F12 | Texts longer than the 35 columns | All fixed and composed texts gone through with the longest values, seven shortened; a long version no longer cuts the FPGA type off the line under the logo |
| F13 | "Flash" and "/USB0" as the places of the settings | "Flash (built in)" and "/USB0/MultiCore"; "MultiCore folder" when a partition's name makes it too long |
| F14 | "host.cfg could not be marked." | Dropped: only the update tour is lost |

Decisions of the session with these repairs, not Alex's:
- **B12** The last page stays for 20 seconds instead of 5 when it has something to warn of.
- **B13** The last page also says when `registry.u2a` or `netdrives.u2a` could not be copied (it was silent since T351).
- **B14** When MultiCore itself started the installer the page offers no start from memory (B3), so F1's "MultiCore starts from memory" can come only from a TRX64 firmware that leaves no hand-over page; `pages_dump.cc` draws it.

Decisions of the session while building D18 and D19, not Alex's:
- **B15** The menu button cancels during the backup and the copying, as the mock-up says ("MENU button cancels"), at the end of the file in work. A small task latches the button every 20 ms while files are read and written and ends before any flash write; without it a short press was lost (`s4_cancel`).
  "Go on" on the page "Not every core was copied" is the newer answer: a press before it cancels nothing any more (review of 0.4.0, 2026-12-28; read, not run).
- `tests/updater/pages_dump.cc` runs as the unit `installer_pages` of `tests/hostapp/run.sh`, `tools/installer_screen.py --check` in the lint (review of 0.4.0).
- **B16** "MultiCore folder" is the preselected place of the settings, as drawn (before: the flash).
- **B17** The FPGA type stands at the right of the hint row (B11's place, behind the version, is gone with the bar).
- **B18** The parts on the flash page are listed in the order they are written: application, bitstream, recovery program (the mock-up has the recovery program first).
- "F1 back" of the mock-up: built with D20.

## §6 Drafts (2026-12-22; numbers made up; D8 not applied yet)

### 6.1 The dialogue (D1)

```text
        [ PETSCII LOGO TRX64 ]
          MULTICORE  0.4.0

 CONNECT 64000

 Hello! You are running
 Commodore 1.1.0.

 I will save it first. Your settings
 stay as they are.

 Where do backup and cores go?
 [S]D card  3.2 GB   [U]SB  7.9 GB
 > SD card

 What starts at power-on?
 [O]ld firmware   [B]oot menu
 > Old firmware

 Found 22 cores. Copy them?
 [Y]es   [N]o
 > _
```

### 6.2 The pages of the first draft

```text
--- 1_welcome ---
|      ** TRX64 Ultimate Updater **      |
|========================================|
|                                        |
|                                        |
|     #####  ####  #   #  ####  #  #     |
|       #    #   # #   # #      #  #     |
|       #    ####   # #  #####  ####     |
|       #    #  #  #   # #   #    #      |
|       #    #   # #   #  ###     #      |
|                                        |
|       M U L T I C O R E   0.4.0        |
|                                        |
|  Installs the TRX64 MultiCore host on  |
|  this Ultimate. Your own firmware is   |
|  saved first and stays one key away.   |
|                                        |
|Firmware now  Commodore 1.1.0           |
|This package  MultiCore 0.4.0           |
|                                        |
|Takes a few minutes. Do not switch      |
|off while it runs.                      |
|                                        |
|                                        |
|                                        |
|   RETURN next    Menu button: cancel   |

--- 2_plan ---
|      ** TRX64 Ultimate Updater **      |
|========================================|
|                                        |
|              What happens              |
|                                        |
| 1  Your firmware is saved (SD or USB)  |
| 2  The cores found are copied there too|
| 3  MultiCore is written to the flash   |
| 4  Your firmware becomes a core: the   |
|    boot menu lists it as 'backup'      |
| 5  The board switches itself off       |
|                                        |
|Your firmware's own settings are not    |
|touched. They are saved with the backup |
|and stay where they are.                |
|                                        |
|Three questions follow.                 |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|   RETURN next    Menu button: cancel   |

--- 3_q1 ---
|      ** TRX64 Ultimate Updater **      |
|========================================|
|                                        |
|   1/3  Where do backup and cores go?   |
|                                        |
|The backup is 4.2 MB, the cores 118 MB. |
|                                        |
| (*) SD card       3.2 GB free  [update |
|                              file here]|
| ( ) USB stick      7.9 GB free         |
|                                        |
|Asked only when both have room.         |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|       Up/Down choose   RETURN ok       |

--- 4_q2 ---
|      ** TRX64 Ultimate Updater **      |
|========================================|
|                                        |
|     2/3  What starts at power-on?      |
|                                        |
| (*) Your Commodore 1.1.0, as before    |
|      Hold C= or fire for the menu.     |
|                                        |
| ( ) The MultiCore boot menu            |
|      Pick a core every time.           |
|                                        |
|You can change this later in the host   |
|(F8, Boot behaviour).                   |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|       Up/Down choose   RETURN ok       |

--- 5_q3 ---
|      ** TRX64 Ultimate Updater **      |
|========================================|
|                                        |
|   3/3  Cores beside the update file    |
|                                        |
|Found next to this file, on SD:         |
|  22 cores, 4 apps (118 MB)             |
|                                        |
| (*) Copy all of them to the card       |
| ( ) Copy none; I add them later        |
|                                        |
|Asked only when files were found.       |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|       Up/Down choose   RETURN ok       |

--- 6_summary ---
|      ** TRX64 Ultimate Updater **      |
|========================================|
|                                        |
|            Ready to install            |
|                                        |
|Saved to        SD:/cores               |
|Backup          TRXBK_20261222_000      |
|Cores copied    22 + 4 apps             |
|Power-on start  Commodore 1.1.0         |
|Writes          bitstream, application, |
|                recovery program        |
|                                        |
|  You leave the warranty of Gideon and  |
|Commodore. The way back: backup, R key. |
|                                        |
|           [ Cancel ]    [ Install ]    |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|     Left/Right choose   RETURN ok      |

--- 7_progress ---
|      ** TRX64 Ultimate Updater **      |
|========================================|
|                                        |
|                                        |
|               Installing               |
|                                        |
|  [ ################................ ]  |
|          50 %    step 3 of 5           |
|                                        |
|  Writing the application to the flash  |
|           sector 212 of 410            |
|                                        |
|                                        |
|           DO NOT SWITCH OFF            |
|                                        |
|last message:                           |
|Copying 14/26 c64-basic.cor             |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|========================================|

--- 8_done ---
|      ** TRX64 Ultimate Updater **      |
|========================================|
|                                        |
|               Installed                |
|         TRX64 MultiCore 0.4.0          |
|                                        |
|The board switches off in 5 seconds.    |
|                                        |
|Next                                    |
| 1  Switch the board on again.          |
|    Your Commodore 1.1.0 starts again.  |
| 2  Hold C= (or fire) at power-on:      |
|    the MultiCore menu. The first start |
|    offers a short setup.               |
|                                        |
|Your backup: SD:/cores/TRXBK_..._000.CFW|
|Way back: manual chapter 14.            |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|========================================|

--- 9_fail_early ---
|      ** TRX64 Ultimate Updater **      |
|========================================|
|                                        |
|    Nothing was written to the flash    |
|                                        |
|The card has no room for the backup.    |
|(needs 122 MB, 40 MB free)              |
|                                        |
|Free some space or use another card,    |
|then run the installer again.           |
|                                        |
|Your firmware is as it was.             |
|                                        |
|RETURN: back to the firmware menu.      |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|               RETURN ok                |

--- 10_fail_late ---
|      ** TRX64 Ultimate Updater **      |
|========================================|
|                                        |
|    The installation did not finish     |
|                                        |
|Step: bitstream (3 tries, not verified) |
|                                        |
|Do not switch off.                      |
|                                        |
|The board still has its backup on SD:   |
|  /cores/TRXBK_20261222_000.CFW         |
|                                        |
|If the screen stays dark after a power  |
|cycle: manual chapter 14 (recovery,     |
|restore bundle, cable).                 |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|                                        |
|========================================|
```

**Board (Alex, 2026-12-29, build d60dcb1a): PASS.** S13, a real installation over the Commodore firmware on the XC7A50T.

**Finding (2026-12-30, from the code and the pictures of s13): open.** A new installation names the FPGA of the board nowhere: `ask()` gives the right end of the hint row to `F1 back` whenever the questions can go back
(`back_on`), which is every question of a new installation. The manual, README and the generated INSTALL.md said that the installer shows it; they are corrected. The page itself can show it again after 0.4.0.
