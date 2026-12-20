# T334 — Every large core is built from one maintained set of gateware building blocks, and a generator makes a new core from them

**Status:** PROPOSED (2026-12-20, Alex). Design not started: §2 and §3 are agreed with Alex one question at a time before any code.
**Repo:** TRX64U-MultiCore (where the building blocks are kept) and `trx64-mc/core-example` (how they reach a core in its own repository).
**Number:** T334 (registry: the table in `TODO.md`).
**Origin:** Alex, 2026-12-20, after the core-example sync stopped at `host/app_input.v` (T284): "ok, then it stays like that. First item
for 0.3.7: Gateware Building Blocks and Core Generator" (translated). Before that, the same evening (translated): the core-example is the
template and at the same time the distribution channel, so that a core gets the basic gateware building blocks and the SDK by an update;
"What we did not do is set up a gateware kit from which all large cores draw. But that would be the second step, we only deferred it."
**The picture (Alex, 2026-12-20, issue #458, translated):** "What I imagine under the gateware kit is relatively simple. Everything we have built so far in
gateware, sorted by classes or groups, and then a Python script, or we make another proposal, whatever is better, I have no idea, whatever helps, so that one can
say, as a human and also as an LLM: I want to port a core here, it needs the following things and it brings the following things. And then, in a kind of
onboarding, I would suggest as heuristic and deterministic as possible, the gateware building blocks are put together. And with that a first Vivado can be
tested, to see whether it works. The rest from then on is the business of the person or the LLM who builds in the fork repository. And with that I ask myself
whether that should not be the master repository, or the master for everything, and our host also draws its building blocks from there. That would be, I think,
the cleanest solution for everything."
**Depends on:** T284 (large cores only, flat host), T279.1 (core-example: P-4 host copy and blocks, P-8 upkeep, D3, D6), T164 3a Q1
(copies instead of links), T303 (the SDK pin push into the example).
**Milestone:** 0.3.7.

---

## §1 The problem

A large core is one full bitstream: the parts every core needs (HDMI and the A/V port, DDR2, the RISC-V system with the menu app, USB,
network, buttons, pins) and the core's machine, which the top-level file `top.v` instantiates as the module `layer2`
(core-example `blocks/host/top.v:1677`: `layer2 l2 (`).

- **P1 No maintained home for the large-core host.** T284 G2 (b21b5ca1b, 2026-12-19) took the `layer2` instance out of MultiCore's
  `host/top.v` (976 lines, no `layer2`), because the menu bitstream holds no machine, and deleted 8 host files that served it
  (`app_input.v`, `c64_text.v`, `cart_fill.v`, `dfx_decouple.v`, `pktport_host.v`, `portlock_clk.v`, `reu_ddr_map.v`, `uci_unit.vhd`); 9 more
  changed for the menu (`top.v`, `ultimate_sys.vhd`, `hdmi_out.v`, `pins.xdc`, `gideon_vhdl.tcl`, `av_rgb.v`, `pix_layer.v`, `rv_dcache.vhd`,
  `rv_icache.vhd`). 47 of the host files the example takes are unchanged since 2fa7d7f0. A top with the `layer2` instance now exists only as
  copies: 14 in MultiCore (`cores/{amiga,amiga1200,c128,c264,c64scpu,cpc,diag,neogeo,nes,pet,snes,vc20,zx,zxnext}/mono/host/`) and one in
  the example (`blocks/host/`, as of MultiCore 2fa7d7f0). A fix to a shared part reaches none of them by itself.
- **P2 The distribution channel is cut for the host block.** The example's `tools/sync_from_multicore.py` took `blocks/host/` from
  MultiCore's `host/` (T279.1 P-4); since T284 it stopped there. Core-example PR #25 keeps `blocks/host/` and `blocks/contract/` as they are
  until this spec gives them a source; `common`, `gideon`, `icepi`, `tools` and the SDK keep flowing.
- **P3 A new core is a copy of the example.** `tools/new_core.py` of the example copies `cores/example/` under a new name. What a
  "core generator" makes beyond that (which blocks, which machine skeleton, repository and pipeline) is not decided.
- **P4 The gap that caused P2.** T284's list of every place that changes (§5 of T284) had no row for the example's sync, although
  T279.1 names T284 D1 as a dependency; the reader of `host/` outside MultiCore was not checked.

## §2 Scenarios — what proves it is solved

Open: agreed with Alex before the design.

## §3 Decision

- **D1 (Alex, 2026-12-20).** The first item of 0.3.7. Until it is built the example keeps its host block as of 2fa7d7f0 ("ok, then it
  stays like that", translated).
- **D2 (Alex, 2026-12-20, translated).** The SDK and the gateware building blocks go into an SDK foundation repository from which all others draw
  (the MultiCore host, the core-example, the forks), "so that we do not always have all the gateware building blocks in the forks". The cost of working in
  two repositories falls on us: "basically only we do that".
- **D3 (Alex, 2026-12-20, translated), the order.** "Will you create the repo? Then sort the SDK and the gateware building blocks from MC in there, then build
  the fix for the SDK, and the FW session should get the SDK from there. And after that we switch over step by step. CoreExample then also gets the SDK
  from there, and with that the forks get it at the update to upstream main." The fix is T335's.
- Idea (Alex, 2026-12-20, translated): "maybe we can find out from the registry or the forks what other gateware building blocks are there".

Open questions, asked one at a time:
- Where the building blocks live: decided, D2.
- What the onboarding asks and what it produces (the script or another tool).
- Whether MultiCore's 14 `mono/host/` copies move onto the blocks.

## §4 Out

Nothing decided yet.

## §5 While building

Nothing yet.
