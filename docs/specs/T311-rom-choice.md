# T311 — A person chooses which ROM file a core loads for a ROM role, instead of the first name found

**Status:** PROPOSED (2026-12-14, Alex). Design decided (D1-D4 2026-12-16); scenarios in section 2 come with the build.
**Repo:** TRX64U-MultiCore — the shared core app (`coreapp/`: the ROM table of the description record, `[[rom]]` rows; the ROM search and the
settings), generic for every core with `[[rom]]` rows (T192 D24: no per-core code), the manual.
**Issue:** [#359](https://github.com/Jondalar/TRX64U-MultiCore/issues/359) (0.3.4)
**Number:** T311 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-14, during the SuperCPU topics of 0.3.4 (translated): "Also, I think one should be allowed to choose the ROMs."
**Depends on:** T289 (VICE's ROM names), T239.3 (the description record, `[[rom]]`).
**Milestone:** M3.

---

## §1 The problem

- **P1 The first name wins.** A `[[rom]]` row lists accepted file names; the core loads the first one it finds in its `roms/` folder. The SuperCPU
  ROM row: `names = ["scpu64.rom", "scpu.rom", "supercpu.rom", "scpu64-v2.04.rom", "scpu64"]` (`cores/c64scpu/app/desc.toml:77`). To compare two
  versions (#347: Elrondo46 runs SuperCPU ROM 2.04, Alex 1.40) a person has to rename files on the card.
- **P2 Every core has it.** The same holds for every role of every core with `[[rom]]` rows (KERNAL, BASIC, character ROM, drive ROMs ...).

## §2 Scenarios

To be written with the design (one question at a time with Alex).

## §3 Decisions

- **D1 (Alex, 2026-12-16, translated: "A, definitely"; asked: where does a person choose the ROM file - (A) in the core's F5, one row per ROM
  role, RETURN lists the files of the core's `roms/` folder, the choice kept per core; or (B) in the host's F8 > Cores and ROMs, per core and
  role):** A. Each `[[rom]]` row of a core is a row in its F5 (machine settings, T212 R4); the choice is kept per core. Generic for every core
  with `[[rom]]` rows (T192 D24).
- **D2 (Alex, 2026-12-16: "A"; asked: which files the list of a role offers - (A) every file in the core's `roms/` folder whose size is one of
  the role's `sizes`, or (B) only the role's `names`):** A. A file of a fitting size is offered under any name (`kernal-jiffy.bin`,
  `scpu64-v1.40.rom`), so two versions are compared without renaming (#347).
- **D3 (Alex, 2026-12-16: "A"; asked: what holds without a choice or when the chosen file is gone - (A) the list's first row "Auto" is the
  default and searches as today (the first known name); a chosen file that is gone falls back to Auto and the ROM check shows it yellow; or
  (B) without a choice as today, a chosen file that is gone stops the core with the missing name):** A. Nothing changes for a person who does
  not choose; a deleted file never blocks the core.
- **D4 (Alex, 2026-12-16: "A"; asked: when a new choice acts - (A) at once: the core loads the chosen ROM through the role's `put_op` and
  resets the machine, as at start but without loading the core again; or (B) at the next start of the core):** A. Two versions are compared
  one after the other.

## §4 Out

## §5 While building
