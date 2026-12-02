# T279 — Three gateware skills: the Artix-7 and the hardware, MultiCore for us, building a core from outside

**Status:** PROPOSED (2026-12-02). Design with Alex in progress; D1-D6 decided.
**Repo:** TRX64U-MultiCore (skills 1 and 2, the wiki link); TRX64-Ultimate (skill 3).
**Number:** T279.
**Origin:** Alex, 2026-12-02, after the T259 D30 night (the host did not route; the lessons were in no skill), translated: "We need a skill for how one
does RTL/gateware in general for the Artix-7 and the hardware, and which tricks are proven. Then we need one for us, for MultiCore and its
architecture and further development, and one for 'outside', when I want to build or improve a core. That one has to understand DFX / large core."
**Depends on:** nothing.
**Milestone:** M3.

---

## §1 The problem

- **Two skills share the name `fpga-gateware`.** The one Claude Code loads in this repository is the user-level copy (`~/.claude/skills/fpga-gateware`):
  TRX64-Ultimate's version (Gitea CI, NAS paths, `designs/`, `pb_l1` 13,000 LUT of floorplan B2). The repository's copy
  (`.claude/skills/fpga-gateware/SKILL.md`, last changed 2026-11-21), which `CLAUDE.md` names, is shadowed by it.
- **The repository's copy knows the DFX core** (host frozen, host pin, the edge, the decoupler) **but not the large core**: no host copies
  `cores/<id>/mono/host/`, no `FROM`, no `build_mono.tcl`. `docs/dev/core-guide.md` explains both kinds; no skill points there.
- **The lessons of 2026-12-01 are in no skill:** a host change must not carry one core's feature (the A1200's format 2 in `host/av_rgb.v`:
  `pb_l1` 81.88 %, no route; 81.43 % routed; `pb_l1` holds 17,400 LUT); a host file has twelve large-core copies (`FROM`, the T234 byte
  identity, D9-7 bench paths); the first red job cancels the run but not the builder's Vivado job; `ci/lint.sh <group>` takes the group as
  its argument.
- Parts: P1 the general skill (the Artix-7 XC7A50T, the board, proven RTL and Vivado practice); P2 the MultiCore skill (architecture,
  floorplan, host and copies, contract, CI, further development); P3 the skill for building or improving a core from outside (DFX and large core).

## §2 Scenarios

To be written with Alex before the skills are built.

## §3 Decisions

- **D1 (Alex, 2026-12-02):** three skills: (1) RTL/gateware in general for the Artix-7 and the hardware, with the proven tricks; (2) MultiCore,
  its architecture and further development, for us; (3) "outside": building or improving a core, understanding DFX and the large core.
- **D2 (Alex, 2026-12-02, translated: "1+2 here into the repo. 3 must go to FW into the repo but be linked in the wiki here"):** skills 1 and 2
  live in this repository; skill 3 lives in the TRX64-Ultimate repository and the wiki of this repository links to it.
- **D3 (Alex, 2026-12-02, translated: "FW / Kawari is our blueprint at the moment"):** the blueprint for skill 3 is TRX64-Ultimate and its
  Kawari core (`TRX64-Ultimate-Kawari`, `trx64uk.cor`, a core built outside this repository for MultiCore).

- **D4 (Alex, 2026-12-02, translated: "And they need 1 too"):** TRX64-Ultimate and the Kawari core need skill 1 as well. By Alex's copies
  rule (2026-11-08, "make copies!"), each of the two repositories carries its own copy of skill 1, with a header line naming this
  repository's file as the source; the source is maintained here.

- **D5 (Alex, 2026-12-02, translated: "Most of all I would like the slim example project, a test-picture core with everything needed (large
  core) and the SDK, build locally, pipeline blueprint - trx64-core-blueprint - and that set up cleanly"; confirmed "Jo"):** the way in for
  outside core builders is a repository `trx64-core-blueprint`: a test-picture core as a large core with everything it needs, the SDK, a local
  build and a pipeline blueprint. Reason (Alex, pointing at zdooder's question in discussion #195, 2026-12-01, whether partial cores can be built
  against the release without the host checkpoint): "I think others will find it hard."
- **D6 (Alex, 2026-12-02, translated: "yes, we put the .dcp into the release please. Gideon is no problem, and Xilinx we publish anyway and have it
  in the provenance already; if they have a problem with the open-source project they will say so"):** the host's routed checkpoint
  (`static_routed.dcp` of the host's cache entry, the host with the core partition empty) is published with the release, from 0.3.0 once the RC
  phase is done (Alex's answer in #195, 2026-12-02), so a DFX core can be built outside against it. A DFX core fits only the host it was built
  against; independence is the large core.

## §4 Out

Nothing decided yet.

## §5 Build

Not started.
