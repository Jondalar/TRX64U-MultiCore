# T400 — The flash holds the bitstreams of the two cores used last, and a start of either writes no bitstream

**Status:** PROPOSED (2026-12-30).
**Repo:** TRX64U-MultiCore: the host application only (`legacy.cc`, `corerec`, `corecopy`, `flashhealth`, `boot.state`, the F8 flash page). No gateware, no ESP32, no core, no SDK.
**Number:** T400.
**Origin:** Alex, 2026-12-30 (translated): "Flash wear levelling. A/B with LRU eviction, done. Two persistent bitstream slots. Cache hit: IPROG directly, no write access at all. Cache miss: overwrite the slot unused for the longest time. Verify the
bitstream, then IPROG. No persistent metadata updates on cache hits. ... No ESP32 changes, no additional gateware use, no DFX, no new technical construction site. Provided the flash space is enough, this is the most pragmatic solution. And the
large-core architecture stays untouched." #573.
**Depends on:** T358 (the record at the end of the slot), T327 (reserved slots). Follows #422.
**Milestone:** M3.
**Architecture:** FAIL (2026-12-30) on the first draft; PASS with notes (2026-12-31) on this one, the four notes are worked in (D1, D3, D6, D7, S3, §7).

---

## §1 The problem

The FPGA loads itself only from the flash, so the bitstream of a large core must lie there before IPROG. There is one slot for it, `/Flash/legacy/fullcore.bit`. Read from the code and from T358 §5 (emulator, every erase counted):

| Start, today | Erases in all | Most erased sector |
|---|---|---|
| the same core again, program on SD | 0 | - |
| the same core again, program in the flash or a stock firmware | 1 (the one-shot record, T297 D8) | that sector |
| another core, program on SD | 412-415 | 1 |
| another core, program in the flash | 784-795 | 1 |

- **P1 Going back and forth.** Who changes between two cores (C64 and Amiga) copies a bitstream at every change, although both were in the flash a moment ago. It costs the wait of the copy and one erase of every sector of the slot.
- **P2 One place takes all the wear.** Every copy goes to the same sectors.
- **P3 The room.** The flash drive holds more than the bitstream. In clusters of 4 KiB, slots as they are today, recovery copy as on the board on 2026-12-30 (1,215,684 bytes):

  | | XC7A50T | XC7A100T |
  |---|---|---|
  | the drive (`flashregion.h`: from 0x400000 / 0x580000 to 0xFE8000), before FAT and directories | 3048 (3041 usable, measured) | 2664 (about 2657, calculated) |
  | bitstream slot, each | 536 | 935 |
  | application slot (T327 D6, the default) | 512 | 512 |
  | recovery copy | 297 | 297 |
  | two bitstream slots, an application slot and the recovery copy | 1881 | **2679: does not fit** |
  | two slots, the second for a bitstream or a program (D1), and the recovery copy | 1369 | 2167 |

  What is left is not free: settings, `registry.u2a` (64 clusters, twice during an update), `netdrives.u2a` (44), the factory files and the lists live there.
- **P4 Which slot is older.** The host starts anew after every power cycle and remembers nothing. A note written at every start would be wear of its own.
- **P5 The programs of stock firmware.** A stock firmware (and an own core with `Core program = Flash`) needs its program in the flash too. There is one application slot; with two bitstreams it can belong to only one of them.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | Cores A and B, program on SD, started in turn ten times: after the first start of each, no sector of either slot is erased or written. | wear measurement `tests/hostapp/emu_t422_wear.sh`, extended | emulator |
| S2 | P2 | A, B, then C: C replaces A (used longer ago), B still starts without a copy. A, B, A, then C: C replaces B. | unit test | `tests/hostapp` |
| S3 | P2 | A, B, C in turn, 30 starts: every start copies, and no sector of a slot is erased more than 15 times (`boot.state` changes with every core, as today). | unit test over the counted flash | `tests/hostapp` |
| S4 | P4 | A start from a slot causes no write that would not happen today: the written sectors of S1 are compared with 0.4.0's for the same starts. | wear measurement | emulator |
| S5 | P4 | `boot.state` is missing, names no slot, or is wrong: the start works; at worst the wrong slot is replaced. An empty or invalid slot is always taken first. | unit test | `tests/hostapp` |
| S6 | P1 | The power goes at any flash operation of a copy into one slot: the other slot still starts its core, the torn one is never believed. Negative controls. | unit test with cuts (as T358 S3) | `tests/hostapp` |
| S7 | P5 | Stock firmware X, own core, stock firmware Y, X again, with a power cut at every flash operation: no start ever takes a program that is not its own, also with two programs whose first 4 KiB are the same. Negative control. | unit test with cuts | `tests/hostapp` |
| S8 | P3 | Slot B is smaller than a bitstream (an XC7A100T updated from 0.4.0, a full or split drive): one slot, exactly as today, no message at a start and no fault on the F8 page. | unit test | `tests/hostapp` |
| S9 | P3 | An XC7A50T updated from 0.4.0: slot B grows from 512 to 536 clusters at the first boot where there is room, and the core in slot A still starts without a copy. | unit test | `tests/hostapp` |
| S10 | P1 | Update from 0.4.0: the core in the flash still starts without a copy. Back to 0.4.0 and forward again: no start of a wrong core. | unit test | `tests/hostapp` |
| S11 | P3 | F8 flash page: both slots in the map; "Delete the core copy" removes both. `ux-review` PASS. | emulator | by hand |
| S12 | P1 | Commodore core, Amiga, Commodore, Amiga: the third and fourth start show no copy; the time is noted. | board | Alex |

## §3 Decision

- **D1 Two slots, B holds a bitstream or a program (Alex's idea for the XC7A100T, "one slot with the application and one without"; the architect: one rule for both parts).** Slot A is `/Flash/legacy/fullcore.bit`. Slot B is today's
  `/Flash/legacy/fullcore.app`; it is made as large as a bitstream (536 clusters on the XC7A50T, 935 on the XC7A100T) where there is room, or as large as the application setting when that is more (D7). No new file and no fourth slot: `flashhealth`, the F8 map and the web page keep their structure.
  What lost: a third slot, which does not fit on the XC7A100T and needs a second set of rules.
- **D2 What goes where.** Program from the SD card (the default for our cores): the bitstream goes into A or B. Program in the flash (a stock firmware, or `Core program = Flash`): always the bitstream in A and the program in B, as 0.4.0 does.
  *Cost:* a stock firmware and another core in turn are copied at each change, as today.
- **D3 Each slot says what it holds.** The record of T358 D1 at the end of the slot. **Only A's record ever names a program.** Before a slot is written its own record goes, and A's record too when it names that slot as its program; the slot's own record is
  written last. So no record can outlive the program it names, with power cuts and older hosts included: every host since 0.3.8 destroys A's record before it writes. An older host leaves `fullcore.stm`: while that file is there, both records are zeroed before it is removed. The CRC over the first 4 KiB alone is not enough: two builds of diag have the same.
- **D4 A hit writes nothing into the slots (Alex).** IPROG goes to the slot's address. Two writes of today stay, both outside the slots: the one-shot record of a start with the program in the flash (T297 D8), and `boot.state` when the core started last
  changes. With the settings on the SD card or stick the second is no flash write.
- **D5 The older slot is found without a write of its own (Alex: "no persistent metadata updates on cache hits").** With two slots the least recently used one is the one not started last. `boot.state` gets the line `slot=A|B`, written together with `last=`
  or after a copy, never because of a hit alone. Every host since 0.3.8 ignores an unknown line there. A core started from the File Browser is not recorded today, so its hit can leave the line old: the cost is one copy too many, never a wrong start.
- **D6 A miss (Alex).** A slot without a valid record first, else the older one; while A names B as its program, A is replaced. The fast-start record is cleared before the first write, as today. Every page is read back while it is written; a page that stays
  wrong stops the start. `Check the core copy` (T297 D17) compares the whole slot in addition; a hit whose comparison fails is written again into the same slot, never into the other one, so that no damaged slot keeps its record.
  "A valid record" means the full test of a start (address, length, first 4 KiB), not only that a record is there.
- **D7 The large B is a wish.** B counts as a bitstream slot only when it is large enough. The application setting stays the wanted size everywhere it is used today; the wish is one extra value, used only in `fh_ensure`: B is made last, first at
  the wish, then at the setting, and the step that enlarges a slot uses the wish. So B never takes the recovery copy's room, and F8 never asks for more room than the setting needs. Without a run for the wish the board behaves as today. Nothing is compacted or deleted for it. A freshly formatted
  drive gets both slots at once. An XC7A100T in use keeps its 512 clusters until the person runs `Delete the core copy`, `Compact` and restarts, with no stock firmware started in between (that makes B at 512 again); the manual says so.
- **D8 No setting.**

## §4 Out

- More than two slots: no room on either part.
- The one-shot record's erase at every start with the program in the flash (1 sector). At the rated 100,000 erases and 10 starts a day about 27 years.
- The ESP32 loading the bitstream, partial bitstreams (T358 §4, T359): not touched (Alex).
- Compressed bitstreams, which would make the slots smaller: not looked at.

## §5 Decisions taken while building

(none yet)

## §6 Questions for Alex

- **Q1 One rule or two.** 1 = D1 and D2 on both boards (proposed): changing between our cores writes nothing, a stock firmware in turn with another core copies as today. 2 = three slots on the XC7A50T, so that this change is free of copies there too, and the
  two-slot form only on the XC7A100T. Then: programs only beside A all the same, `FAT_PINS` 4 to 5 (the fourth pin is the marker of a cut rewrite), and 256 clusters kept free for updates.
- **Q2 The release.** 0.4.1 or later.

## §7 What the build has to touch (from the architect's review)

- `corecopy.cc`: `cc_have`, `cc_begin`, `cc_finish`, `cc_drop` know slot A only; they take the slot as an argument, their callers too (`make_slot`, `fh_delete_core_copy`, `fh_write_slot`, the drop after two failed checks in `legacy.cc`).
- `make_slot` for B drops A's record only when that record names B's program; else S9 fails.
- `legacy.cc` `write_file` and `Writer` choose the size by the file's name; they and the "small" text of F8 stay as they are, because the setting stays the wanted size (D7). The help text in `host_core_rows.cc:1377`.
- `slot=` needs a write of its own after a copy: `bootcfg_set_last` writes nothing for an unchanged or unlisted core. It goes only in the part of `bootstate_format` with `last=`: the other part is the key of the menu picture (`hostui.cc:5868`).
- Manual 8.16.8, `docs/c64u-flash-layout.md`, `tools/release_notes_mc.py:608`.
