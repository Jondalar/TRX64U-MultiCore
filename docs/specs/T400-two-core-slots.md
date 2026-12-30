# T400 — The flash holds the bitstreams of the two cores used last, and a start of either writes no bitstream

**Status:** PROPOSED (2026-12-30).
**Repo:** TRX64U-MultiCore: the host application only (`legacy.cc`, `corerec`, `corecopy`, `flashhealth`, `boot.state`, the F8 flash page). No gateware, no ESP32, no core, no SDK.
**Number:** T400.
**Origin:** Alex, 2026-12-30 (translated): "Flash wear levelling. A/B with LRU eviction, done. Two persistent bitstream slots. Cache hit: IPROG directly, no write access at all. Cache miss: overwrite the slot unused for the longest time. Verify the
bitstream, then IPROG. No persistent metadata updates on cache hits. ... No ESP32 changes, no additional gateware use, no DFX, no new technical construction site. Provided the flash space is enough, this is the most pragmatic solution. And the
large-core architecture stays untouched." #573.
**Depends on:** T358 (the record at the end of the slot), T327 (reserved slots). Follows #422.
**Milestone:** M3.
**Architecture:** open.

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
  | the drive (`flashregion.h`: from 0x400000 / 0x580000 to 0xFE8000), before FAT and directories | 3048 | 2664 |
  | bitstream slot, each | 536 | 935 |
  | application slot (T327 D6, the default) | 512 | 512 |
  | recovery copy | 297 | 297 |
  | **two bitstream slots and the rest** | **1881** | **2679: does not fit** |
  | what is left for settings, libraries and lists | 1167 | - |

  What is left is not free: settings, `registry.u2a`, `netdrives.u2a` and the lists live there too when the settings are in the flash.
- **P4 Which slot is older.** The host starts anew after every power cycle and remembers nothing. A note written at every start would be wear of its own.
- **P5 The programs of stock firmware.** A stock firmware (and an own core with `Core program = Flash`) needs its program in the flash too. There is one application slot; with two bitstreams it can belong to only one of them.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | Cores A and B, program on SD, started in turn ten times: after the first start of each, no sector of either slot is erased or written. | wear measurement `tests/hostapp/emu_t422_wear.sh`, extended | emulator |
| S2 | P2 | A, B, then C: C replaces A (used longer ago), B still starts without a copy. A, B, A, then C: C replaces B. | unit test | `tests/hostapp` |
| S3 | P2 | A, B, C in turn, 30 starts: every start copies, and no sector is erased more than 15 times. | unit test over the counted flash | `tests/hostapp` |
| S4 | P4 | A start from a slot causes no write that would not happen today: the written sectors of S1 are compared with 0.4.0's for the same starts. | wear measurement | emulator |
| S5 | P4 | `boot.state` is missing, names no slot, or is wrong: the start works; at worst the wrong slot is replaced. An empty or invalid slot is always taken first. | unit test | `tests/hostapp` |
| S6 | P1 | The power goes at any flash operation of a copy into one slot: the other slot still starts its core, the torn one is never believed. Negative controls. | unit test with cuts (as T358 S3) | `tests/hostapp` |
| S7 | P5 | Stock firmware, own core, the same stock firmware: its bitstream is found, its program is found when nothing replaced it. Two stock firmwares in turn: only the program is copied, never a start with the other one's program. | unit test, emulator | `tests/hostapp` |
| S8 | P3 | A drive without room for the second slot (full, split, or an XC7A100T with today's sizes): one slot, exactly as today, no message at a start; F8 says why there is one. | unit test | `tests/hostapp` |
| S9 | P3 | An update or a larger application slot needs room: the second slot is given up first, before anything is compacted; it is made again when there is room. | unit test | `tests/hostapp` |
| S10 | P1 | Update from 0.4.0: the core in the flash still starts without a copy. Back to 0.4.0 and forward again: no start of a wrong core. | unit test | `tests/hostapp` |
| S11 | P3 | F8 flash page: both slots in the map with the name of their core; "Delete the core copy" removes both. `ux-review` PASS. | emulator | by hand |
| S12 | P1 | Commodore core, Amiga, Commodore, Amiga: the third and fourth start show no copy; the time is noted. | board | Alex |

## §3 Decision

- **D1 Two slots, the first one stays where it is (Alex).** Slot A is `/Flash/legacy/fullcore.bit`, slot B is `/Flash/legacy/fullcore2.bit`, the same size, one run of clusters each, written in place. Nothing is moved at the update. An older host
  knows A only and leaves B alone.
- **D2 Each slot says what it holds.** The record of T358 D1 at the end of the slot, unchanged: identity with the SHA-256 of the bitstream, address, CRC. A start asks A, then B. Two versions of one core are two different cores.
- **D3 A hit writes nothing for the bitstream (Alex).** IPROG goes to the slot's address. Two writes of today stay as they are, both outside the slots: the one-shot record of a start with the program in the flash (T297 D8), and `boot.state` when the
  core started last changes (it lies on the SD card or stick when the settings do).
- **D4 The older slot is found without a write of its own (Alex: "no persistent metadata updates on cache hits").** With two slots the least recently used one is simply the one not started last. `boot.state` gets the line `slot=A|B`. It is written only
  together with a write that happens anyway, or after a copy, never because of a hit alone. A core started from the File Browser is not recorded there today, so its hit can leave the line old: the cost is one copy too many, never a wrong start.
- **D5 A miss (Alex).** An empty or invalid slot first, else the older one. Order as T358 D1: destroy the slot's record, write, write the record last. Every page is read back while it is written, as today; a page that stays wrong stops the start.
  `Check the core copy` (T297 D17) compares the whole slot in addition, for the slot in use.
- **D6 One application slot.** It belongs to the slot whose record names it. When a stock firmware's bitstream is there and its program is not, only the program is copied. Before the program slot is written, the record that names it is changed so that it no
  longer claims it. What lost: a second application slot (512 clusters more for a case that only two stock firmwares in turn have).
- **D7 The second slot is a guest.** It is made only when it fits in one run beside all the other slots and at least 64 clusters stay for small files. The drive is never compacted for it. When an update, the recovery copy or a larger application slot
  needs the room, B goes first.
- **D8 No setting.** Two slots where they fit, one where they do not.

## §4 Out

- More than two slots: no room on either part.
- The one-shot record's erase at every start with the program in the flash (1 sector). At the rated 100,000 erases and 10 starts a day about 27 years.
- The ESP32 loading the bitstream, partial bitstreams (T358 §4, T359): not touched (Alex).
- Compressed bitstreams, which would make the slots smaller: not looked at.

## §5 Decisions taken while building

(none yet)

## §6 Questions for Alex

- **Q1 The XC7A100T.** Alex, 2026-12-30 (translated): "maybe it helps to have one slot with the application and one without?" Proposed from it: **slot B holds either the second bitstream or the application** of the core in slot A, and the XC7A100T has no
  application slot of its own. Two of our cores (program on SD): two bitstreams, changing writes nothing. A stock firmware: its bitstream in A, its program in B; the other core is copied again at its next start. Sum: 2 x 935 + 297 = 2167 of 2664
  clusters. With one application slot beside two bitstream slots (D6) it does not fit there. In the architect review.
- **Q2 The release.** 0.4.1 or later.

## §7 To check in the architect review

- `bootstate_apply` in released cores and hosts must ignore the new line `slot=`.
- `flashhealth` has a fixed list of three slots (`FH_SLOTS`); every user of it.
- The size of the drive in clusters after FAT and directories on an XC7A100T (3041 of 3048 measured on the 50T).
