# T410 — One core, fewer gateware blocks on a smaller board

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
- S6 Registry and website show what a board's file lacks.

## 3. Decision

- D1 (Alex, 2027-01-01: "Passt für mich", fine for me) The list is in `core.toml`, beside `parts`, one entry per board; no entry = everything:
  `[target.u64]` with `without = ["<block>", ...]`.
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

## 4. Out

- The host for the Ultimate 64 and its pins: T375.

## 5. Built

Nothing yet. Results of the PoC branches are entered here with branch and commit.

## 6. Open

- Where in the `.cor` the list lies, and what an older host or app does with it.
- Whether the registry needs a field of its own or reads the list from the `.cor`.
