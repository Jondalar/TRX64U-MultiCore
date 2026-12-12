# T299 — A wizard flow runs at the occasion it is written for (a new installation, an update, a core), played by one player in the SDK

**Status:** PROPOSED (2026-12-12), asked by Alex, for 0.3.3; scenarios and design not written yet.
**Repo:** TRX64U-MultiCore — the host application (`host/app/lib/`), the generic core app and the SDK (`coreapp/src`, `app/sdkpkg`), the flow files.
**Number:** T299 (registry: the table in `TODO.md`).
**Origin:** Alex, 2026-12-12, about T294 (translated): "T294: the wizard is a 'config' file plus the 'player', right? What matters to me is
that at a fresh install we have one wizard and at an update we can show and ask other things that relate to it. The cores should be able to use it
too. So an SDK function. Does not have to be 0.3.2, then 0.3.3."
**Depends on:** T294 (the flow file `wizardFlow.toml` and its player in the host, 0.3.2; T294 D9: by itself only after a new installation).
**Milestone:** M3.

---

## §1 The problem

T294 builds one flow (`wizardFlow.toml`) and one player in the host: six steps, shown by itself once after a new installation (D9) and from
F8 > Setup. An update shows nothing, and a core cannot run a flow at all.

Parts:
- **P1 Flows per occasion.** A flow names the occasion it is for: a new installation (T294's flow), an update of the host (from one version to
  another), started by hand (F8). The host picks the flow that fits the occasion.
- **P2 The update flow.** At the first start after an update the host shows and asks what relates to that update: new or changed settings and
  defaults (for example T294 D7's consequence: a host `System` of NTSC 60 Hz now makes cores NTSC), new cores in the package and the ROMs they need.
- **P3 The player as an SDK function.** The core app and every core built from the SDK can run a flow from its own `.cor`/TOML (for example at a
  core's first start: its ROMs, its folders, a setting to choose), with the same step types as the host.
- **P5 Steps that act on the boot menu** (board test of T294, 2026-12-12): show the boot menu, set the auto core, and take the cores into the menu
  (how many there are, which go in). T294's page 5 only explains the boot menu; it changes nothing.
- **P4 One set of step types.** `info`, `picture`, `folders`, `roms` and what P2 and P3 need are defined once and shared by host and cores.

## §2 Scenarios — what proves it is solved

(to write)

## §3 Decision

- **D1 (Alex, 2026-12-12): flows per occasion and the player as an SDK function, for 0.3.3.** Quoted under Origin.
- **D2 (Alex, 2026-12-12): host.cfg names the pending occasion.** Alex (translated): "Can't we set a flag in the config file?" and then
  "Better would be: Wizard = new / update / none." T294 D20 builds the item `[Setup] Wizard` with these three values for 0.3.2: `new` is written by
  the boot that creates host.cfg and plays the new-installation flow; `none` is the default; `update` exists but nothing sets or plays it in 0.3.2.
  This spec decides who sets `update` (P2) and which flow plays it.

- **D3 (Alex, 2026-12-12): the boot menu steps of P5 come with this spec in 0.3.3, not in 0.3.2.** Asked in the board test of T294 (Alex,
  translated: "what the wizard does not do at all is show the boot menu, set Auto, the number of cores / take cores into the menu"):
  extend T294 for 0.3.2 or take them into T299 for 0.3.3? Alex: "0.3.3 with T299".

## §4 Deliberately out

(to decide with Alex)

## §5 Building

(empty)
