# T294 — A first start of the host walks the user through picture, folders, ROMs and the menu (setup wizard, part 1)

**Status:** PROPOSED (2026-12-11), asked by Alex for 0.3.2; scenarios and design not written yet.
**Repo:** TRX64U-MultiCore — the host application (`host/app/lib/`), its manual chapters.
**Number:** T294 (registry: the table in `TODO.md`).
**Issue:** [#308](https://github.com/Jondalar/TRX64U-MultiCore/issues/308) (0.3.2 backlog item, Alex 2026-12-11).
**Origin:** #104 (Alex, 2026-11-19, from a question of DDT on lemon64): a wizard on the first boot after install, and from the menu - folder
structure, where the folders are, where ROMs go, which ROMs are missing, how the boot menu and configurations work. 0.3.0's known issues
promised an onboarding for a screen that stays black at 50 Hz (#248). On 2026-12-11 Alex wanted the wizard split (translated: "I would
like to 'split' the wizard").
**Depends on:** T240 (core folders), T292 P3 (#288, Cores and ROMs), T289 (ROM names); part 2 depends on the registry (T239.4).
**Milestone:** M3.

---

## §1 The problem

(to write)

## §2 Scenarios — what proves it is solved

(to write)

## §3 Decision

- **D1 (Alex, 2026-12-11): the wizard is split.** Asked: part 1 for 0.3.2 (at the first start and from F8: check the picture - a screen
  that stays black at 50 Hz is offered PAL-60 or NTSC; lay out and explain the core folders; a ROM check per core, what is missing and
  where it goes; a short explanation of the boot menu and the configs) and part 2 later with the registry (the ROM download setting
  "ask each time" / "always yes" of T239.4 D11, sources, cores from the registry). Alex (translated): "The cut fits, in my opinion."

- **D2 (Alex, 2026-12-11): the picture step reads the screen's modes and offers PAL-60 to the cores.** The wizard is a host
  overlay, so it is always visible (the host menu picks its own mode from the screen, manual 8.1); the 50 Hz problem is the cores'
  `System Mode` (default `PAL`, e.g. C128 and SuperCPU, manual 11.14.2, 11.20.2). Asked: when the screen names no 50 Hz mode, the
  wizard says so and offers to set `System Mode` to `PAL-60` in every core that has it; or no picture step. Alex (translated): "Yes."

- **D3 (Alex, 2026-12-11): the flow is data, a TOML file.** Alex (translated): "I would like it best 'scriptable' by a config item
  (wizardFlow.toml or so)." The host runs the steps a TOML file lists; the steps and their options are written there, not in code.
  Flow, step types and options are discussed after the scope round, with a picture.

- **D4 (Alex, 2026-12-12): six steps in this order.** Asked with a picture (a step strip, the picture step as an overlay page, the TOML):
  welcome, picture, core folders, ROMs, the boot menu and configs explained, done - the practical steps first, the explanation after; against
  four steps without the welcome and done pages, or the explanation first. Alex: six steps. The default `wizardFlow.toml`:
  `info` (welcome), `picture`, `folders`, `roms`, `info` (menu), `info` (done). Each step is one page of the host overlay with its number
  ("Setup 2/6"); the picture showed RETURN on, LEFT back, ESC later (the keys are settled with the page question).

- **D5 (Alex, 2026-12-12): the ROM step lists every core with its state.** Asked with three pictures: every core with a pictogram (green: all ROMs
  found, red: something is missing, with the count), the selected row's missing files (every accepted name, VICE's included, T289) and its folder
  `<core>/roms/` in the foot; or only the cores that miss something, with the file names under each; or one page per core, paged with +/-.
  Alex: every core with its state. The host reads each `.cor`'s ROM rows and looks for the files in the core's `roms/`.
- **D6 (Alex, 2026-12-12): the wizard comes by itself once.** Asked: only at the host's very first start, ESC ends it and it does not come back by
  itself (the last page and the ESC hint say "F8 > Setup starts it again"); or at every start until it was walked to "Done"; or at the first start
  and once after every host update. Alex: once. The F8 entry starts it at any time.
- **Folder step (decided while designing, no question: it changes nothing a person keeps).** The installer makes every core's folder with
  `roms/`, `saves/` and `configs/` since T240 P3; the step shows that layout for one core, says what goes where, and makes the folders of a
  core that has none yet (added by hand after the install), as `make_core_folder()` does: what exists stays.

## §4 Deliberately out

- Part 2 (ROM download setting, registry sources and installs): with T239.4.2 / T239.4.3.

## §5 Building

(empty)
