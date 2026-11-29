# T273 — Every core's F5 Input tab has the same structure and the same wording; what only one core has stands in its block

**Status:** DECIDED (2026-11-29, Alex): D1-D4; building on branch t273.
Open (one line, as in the TODO table): Decided 11-29 (D1-D4: one INPUT tab per core from the TOML); building on branch t273
**Repo:** TRX64U-MultiCore — the cores' UI TOML (`cores/*/app/desc.toml`), the base UI TOML (`coreapp/base_ui.toml`), the compiler (`tools/descrec.py`).
**Number:** T273 (next free in `TODO.md` after T272).
**Origin:** plan item D3 of 2026-11-28 ("input section alike in every core"). Alex, 2026-11-29 (translated): "Apart from the game consoles it should
basically be the same. PET is a bit special still, where you may want to map the joystick onto keys. What I had in mind: always the same structure,
same wording, core-specific additions depending on the core. A table of what per core in the spec?"
**Depends on:** T226 (the pad's "Map buttons" rows on the Input tab), T269 (the 1351 mouse of the C128 and the SuperCPU), T212 (F5 = machine, F7 = app).
**Milestone:** M3.

---

## §1 The problem

Read from integration `de9f93a51` (`cores/*/app/desc.toml`, `coreapp/base_ui.toml`, `coreapp/src/baseset.cc`, `coreapp/src/menutree.cc`).
F5 shows a tab INPUT only when the core has a row or a task in group `input` (menutree.cc: "input" = F5's Input tab).

- **P1 Placement.** INPUT exists in 6 of 17 cores (amiga, amiga1200, neogeo, nes, pet, snes). `Joystick ports` stands in the core's first tab in 12 cores,
  never in INPUT. `Pad map` stands in the first tab of neogeo, nes and snes, but in INPUT on the PET; its "Map buttons" tasks stand in INPUT everywhere.
- **P2 Wording.** One function, several names: the c264's `Joystick ports` says `Joystick 1 = port 1 / Swapped`, every other core `Normal / Swapped`;
  the Amiga's task is `Map port 2 buttons`, the consoles' `Map buttons, pad 1`; the Amiga's mouse rows are `Mouse sensitivity` / `Mouse acceleration`,
  the base rows of the C128, the SuperCPU and the Next `Mouse cursor sensitivity` / `Mouse cursor acceleration`.
- **P3 Two places for the mouse.** The Amiga's mouse rows stand on F5 INPUT (its own rows); the C128's, the SuperCPU's and the Next's on F7 under the
  heading "Input" (`base_ui.toml`, route `appinput`). The same setting of the machine's mouse in two areas, and two headings named "Input".
- **P4 Nothing keeps it.** A new core names its own label and group; nothing refuses a joystick row outside INPUT or a second name for it.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1, P2 | Each core of §3 D2 with an input row: F5 → INPUT shows the blocks in the order of D1 with the names of D2, nothing else | `tools/menusim/run.sh <core> --keys F5,...` picture per core, opened by the coordinator | Mac, menu simulator |
| S2 | P1 | The core's first F5 tab holds no joystick, pad or mouse row any more | the same pictures, first tab | Mac, menu simulator |
| S3 | P3 | C128, SuperCPU, Next: F7 shows no heading "Input"; their mouse rows stand on F5 INPUT | menusim F7 and F5 pictures | Mac, menu simulator |
| S4 | P2 | A stored value survives the move: `Joystick ports = Swapped` saved before the update is still Swapped after it | menusim with a settings file from before | Mac, menu simulator |
| S5 | P4 | `descrec.py` refuses a core TOML whose row of D2's common keys has another label, other values or another group | `tools/test_descrec.py` (unit, happy path and the refusal) | CI lint |

## §3 Decision

**D1 (Alex, 2026-11-29: "always the same structure, same wording, core-specific additions depending on the core").** F5 → INPUT has four blocks, always in
this order; a block without a row is left out, a core without any input row has no INPUT tab:

1. **Ports:** `Joystick ports` (Normal / Swapped).
2. **Controller:** `Pad map` (Default / Custom), the tasks `Map buttons, pad 1` and `Map buttons, pad 2`.
3. **Mouse:** `Mouse sensitivity` (1-16), `Mouse acceleration` (Off / Adaptive).
4. **Keyboard:** only rows of the core's own.

In each block the common rows come first, then the core's own rows of that block.

**D2 (Alex, 2026-11-29, translated: "Fits. I love the declaration through the TOML, that is how I imagined it."; before it: "The swap of 1 & 2 should
always be there, shouldn't it?" - where a swap changes something, §4). The table per core.** Bold: changed against today.

| Core | Ports | Controller | Mouse | Keyboard |
|---|---|---|---|---|
| Amiga 500, A1200 | **Joystick ports** | own: Map port 2 to USB controller, Port 2 acts as, **Map buttons, port 2** | Mouse sensitivity, Mouse acceleration | – |
| Apple II | **Joystick ports** | – | – | own: **CAPS LOCK** |
| Atari 800 | **Joystick ports** | – | – | – |
| C128 | **Joystick ports** | – | **Mouse sensitivity, Mouse acceleration** (from F7) | – |
| C16 / Plus/4 | **Joystick ports (Normal / Swapped)** | – | – | – |
| C64 SuperCPU | **Joystick ports** | – | **Mouse sensitivity, Mouse acceleration** (from F7) | – |
| CPC | **Joystick ports** | – | – | – |
| Neo Geo | **Joystick ports** | **Pad map**, Map buttons, pad 1 / pad 2 | – | – |
| NES | **Joystick ports** | **Pad map**, Map buttons, pad 1 / pad 2 | – | – |
| PET | – | Pad map, Map buttons, pad 1 / pad 2 | – | own: Keyboard mapping, Pad / joystick up, down, left, right, fire |
| SNES | **Joystick ports** (new: the pad service's `pad.port`, `coreapp/src/pad_ops.cc`, no core uses it yet) | **Pad map**, Map buttons, pad 1 / pad 2 | – | – |
| ZX Spectrum | own: **Joystick port 1, Joystick port 2** (interface) | – | – | – |
| ZX Spectrum Next | **Joystick ports** | – | **Mouse sensitivity, Mouse acceleration** (from F7) | – |
| VC-20, diag, ddt_novic | no input row: no INPUT tab | | | |

**D3 (Alex, with D2).** The rows keep their keys, so a stored value stays (S4). Moves are `group = "input"` in the core's TOML; the base mouse rows get a
`[[place]]` on F5 INPUT in `base_ui.toml` and the labels of D1. The c264's values become `Normal / Swapped`: index 0 and 1 mean what they meant.

**D4 (Alex, with D2).** `tools/descrec.py` holds D1's common rows (key, label, values, group) and refuses a core TOML that names one of these keys otherwise (S5):
the check sits in the compiler every core's TOML already passes, no new CI step.

## §4 Out

- No `Joystick ports` where a swap changes nothing: the VC-20 has one port and ORs both real ports into it (`cores/vc20/rtl/trx/vc20_core.vhd:226`), the PET's
  five pad keys are the same on both pads and both ports (`cores/pet/app/desc.toml`, padkeys); the ZX names each port's interface in a row of its own.
  Otherwise no row is added that a core has not got today.
- trx64u and trx64g: their menus are TRX64-Ultimate's and Gideon's.
- F7 Hotkeys (`Swap joystick ports` key) stays where it is; the Amiga's hotkey names (WIN / CMD for C=) are plan item D2.
- The F7 rows `Joystick input`, `Mouse as` and the wheel rows stay on F7: no core of this tree names the capability they need (`baseset.h`).

## §5 Decisions taken while building

(empty)
