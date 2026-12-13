# T304 — Each Gideon firmware keeps its own settings, although they all share the one flash store

**Status:** PROPOSED (2026-12-13, Alex, sprint refinement 0.3.3). Design decided (D1-D3); scenarios written, nothing built.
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
