# T410 — One core for several boards: shared gateware, blocks left out or replaced per board

Status: PROPOSED | 2027-01-01 | asked for by Alex | release 0.5.0 | touches SDK, core template, packer, lint, core app, registry and website

## 1. Problem

One core shall be built for several boards (XC7A50T, XC7A100T, later the Ultimate 64, T375) from one source, with fewer blocks where the chip is small. Alex (2027-01-01, translated): "I expect that we can offer the same core for
the U64 with a subset of the gateware, as it will happen with the 50T and the 100T for other cores in the medium term. We need a generic solution for that."
Today `parts` in `core.toml` names the boards, but every board gets the same blocks, and the 50T and 100T files must hold the same app (`same_app()`, core `tools/trx64cfg.py`).

## 2. Scenarios

- S1 A core without the new entry builds as today: same bitstream keys, same `.cor`. Proof: `ci/keys.py` before and after.
- S2 A core that leaves out a block for one board: that board's bitstream lacks it, only that board's key changes. Proof: keys, and the synthesis report.
- S3 On that board the rows and libraries of the block are not shown, on the other board they are, with the same app. Proof: emulator pictures of both files.
- S4 A `.cfg` saved on the smaller board and loaded on the bigger one still has the settings of the missing block. Proof: unit test of the save, then the emulator.
- S5 A name in `without` that is no block of the core makes lint red.
- S7 A board has its own version of a file: its bitstream is built with it, the other boards with the shared one, and only its key changes when that file changes. Proof: keys, file lists of the builds.
- S8 A change of a shared file builds every board's variant anew, and a board that no longer builds makes the run red. Proof: pipeline run.
- S6 Registry and website show what a board's file lacks.

## 3. Decision

- D1 (Alex, 2027-01-01: "Passt für mich", fine for me) The list is in `core.toml`, beside `parts`, one entry per board; no entry = everything:
  `[target.u64]` with `without = ["<block>", ...]`.
- D4 (Alex to the fork session, 2027-01-01, translated: "I meant something else ... U64 | Shared | Artix7. That has to be possible. So not only exclusion but override too"; and: "What matters is that both still build, so all variants") Leaving
  out is not enough: a board can also put its own version of a file or a block in the place of the shared one. Shared sources stay as they are, every board has its own part beside them, and every variant has to keep building.
- D5 (Alex, 2027-01-01, on how the app learns what a board does differently, translated: "Derive it from the board type.") The app knows which board it runs on and takes clock rate, picture modes, chips, buttons and the like from that. No extra description per core.
- D2 (the same answer) One app for all boards. The list goes into each `.cor` as data, and the app hides the rows.
- D3 (Alex, 2027-01-01, translated) "And yes, that will be 0.5.0. But until then he has to be able to build a PoC and tests on a branch." The fork session builds them on branches of its own; nothing of it goes to `integration` before this
  spec is complete and the architect has read it. The main session owns this spec and the plan.

Proposed, not decided (from the code, nothing built):

- The list enters the bitstream key of its own target only (`CORE_KEYS` in the core's `ci/keys.py`; `core.toml` as a file is not in the key).
- The app strikes the capabilities where it already strikes what the hardware does not answer for (`board_effective_caps()`, `coreapp/src/board.cc`, seven fixed names today). `descrec_has_block()` says yes when the record or the
  linked table has the block, so there the list has to win.
- A block says in `gateware.toml` which capability goes with it; the two lists of names are separate today (block `c64cart`, capability `cartridge`).
- New in the build: switches per target (`defs` is one value for all), and `rtl_check.py` with the target's list.
- A setting of a missing block stays registered while its row is hidden: a save writes only the keys the app knows (`Settings::build()`, `coreapp/src/settings.cc`).

- The notation (from the fork session's T417 §3.5, 2027-01-02; fits D1 and D4, so it is the proposal here too): `parts` says what is built; the optional `[target.<board>]` says only what differs: `without` (blocks), `defs` (switches of
  the build), `replace` (`"<shared file>" = "<board file>"`). No table = everything. No folder whose files win by name. Two additions: a name in `replace` that is not in the core's list of sources makes lint red, as S5 does for
  `without`; and lint names a board file whose shared file has changed since it was made, because nobody would notice a repair that never reaches that board.
- The board type comes from the capability word, bits 29:28 (`CAPAB_FPGA_TYPE`), which every bitstream has: 2 = XC7A50T, 3 = XC7A100T, 1 = Ultimate 64 (T417). The register at ITU 0x2A of the proof of concept is not needed. The field
  has one value left (0).

## 4. Out

- The host for the Ultimate 64 and its pins: T375.

## 5. Built

Nothing of this spec yet. PoC of the fork session for the Ultimate 64 (2027-01-01, as reported, not checked here):

- Private tools repository, branch `jtag/u64-sample`: da8132f, the original 3.16 started from a core slot with its app from the DDR2, one run on the board, works. dc864d3 plus a fix that is not committed: the whole C264 through Quartus
  synthesis, estimate 15,946 of 18,480 ALM (86 %).
- Same branch, e867c34 (folder `pinmap/u64/c264` = the column of the Ultimate 64): the C264 runs on the board with the unchanged app of its package, `READY.` captured at 576p50. Keyboard, menu, sound and drive not checked.
  Details and measurements: [T375](T375-u64-cyclone.md), "C264 runs on the board".
- What differs for the app and not only for the chip, so a list of missing blocks is not enough: the CPU clock is 60 MHz while the app has 100 MHz compiled in; only 576p50 and 480p60 exist, the app's 1080p default is refused and its
  log still says 1080p; another sound chip and no clock chip, their set-up goes unanswered; one button, no hot plug and no EDID yet.
- A few shared files are still patched by a script in the copy that is built (clock constants, things Quartus 18.1 cannot read). For the real thing they need parameters or a file of that board.
- trx64-mc/c264, branch `poc/u64-cyclone`, local, no source change. The PoC replaces by name: a file of the Ultimate 64 with the same module name takes the place of the shared file in that board's file list.

## 6. Open

- A board without an SD slot (Alex on the Ultimate 64, 2027-01-01, translated: "there is no SD reader at all, yet it says SD everywhere"). The table of the proof of concept has no mark for it, so the applications treat the slot as there and empty: the chip
  `SD` in the top bar is fixed (`hc_chips`, `host_core_rows.cc`), as is `SD` in the media lists (`filemgr.cc` `g_chips`, `svclists.cc`), and help texts and messages name the card. Nothing needs a card: the MultiCore folder, settings, patches and reports can be on a
  USB stick. Wanted: one more mark in the table; then no chip, no row, no wait for the card, and texts that name the USB stick only.
- Where the one table of boards lives (where the type is read from: §3, proposed) (D5): architect. The proof of concept (reported by the fork session, 2027-01-01, not reviewed or merged) has an answer to start from: one byte in the ITU, offset 0x2A,
  0 = C64 Ultimate / Elite II (also a bitstream without the register), 1 = Ultimate 64, and one table in the SDK, `host-app/software/system/board_info.h` (sdk-foundation, branch `feat/board-from-bitstream`). Details: T375, last section.
- A cut made with `defs` is no block, so the app would not learn of it (T417's architect, 2027-01-02). Proposed: the list in the `.cor` also takes such names, and lint checks them against a list of known names. Needed for the PET without the
  SuperPET model and for the Amiga 500, not for the C264 and the VC-20.
- Where in the `.cor` the list lies, and what an older host or app does with it.
- Whether the registry needs a field of its own or reads the list from the `.cor`.
