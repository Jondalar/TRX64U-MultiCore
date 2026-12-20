# T284 — From 0.4.x every core is a large core: the host has no partition, and it refuses a partial .cor

**Status:** IN PROGRESS (2026-12-19, Alex: "Dann los", D6): built as one bundle on `t284-large-host`. PROPOSED 2026-12-04 (Alex):
D1 is Alex's decision, announced in discussion #233; §5 is the list of every place that changes.
**Repo:** TRX64U-MultiCore — the host's gateware (floorplan, partition, decoupler), the host application, the core application
and SDK, the cores that are DFX today, tools, CI, documentation. TRX64-Ultimate (`trx64u.cor`) is large already and not
touched from here.
**Number:** T284 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-04, discussion #233 "Removing Partial Cores as of 0.4.x" (quoted in D1), after a day lost to a host
that did not route (T283 D4). Then, translated: "read #233, into the documentation, the architecture, everywhere we do the
partial and large thing ... open a spec for it here, and keep a list there of everywhere we have to touch".
**Depends on:** nothing. 0.3.x (RC3, T283) still ships with DFX cores.
**Milestone:** M3.

---

## §1 The problem

The multi-core line started as one host (layer 1) with a DFX partition (layer 2): a core is a partial bitstream for
`pb_l2`, loaded through the ICAP under the running host, connected through the 247-port contract (`contract/`). Large cores
(`cores/<id>/mono/`, a full bitstream started by IPROG, ADR-0058) came later for what does not fit.

What it costs today, measured:
- The host is routed with the reference core `c64ref` in `pb_l2`. A host change rebuilds every DFX core (`ci/plan.py`:
  host change = all DFX lanes). The host of 2026-12-04 did not route at 81.5 % of `pb_l1` (T283 D4, run 47308793658) and took
  a day of Vivado runs; the same design routed on 2026-12-01 by luck.
- The floorplan splits the device: `pb_l1` 19,400 LUT, `pb_l2` 12,000 (T283 D4). A core that does not fit `pb_l2` becomes
  large anyway (ADR-0063).
- The contract fixes what a core can reach of the host; changing a machine core needs a contract change and a host rebuild.

Alex (#233): the partition "causes constraints and it blocks me from updating machine-cores".

Parts:
- **P1 Host gateware.** No partition: no `pb_l1`/`pb_l2`, no decoupler, no partition contract, no reference core, no null core
  in the host's flash image. The host becomes a full bitstream with the menu.
- **P2 The DFX cores.** vc20, atari800, apple2, coleco, defender, ti99, ddt_novic are DFX today; each becomes a large core or
  leaves the release set.
- **P3 Host application.** A core starts by IPROG only. A partial `.cor` (a manifest without `kind = "large"`) is refused with
  a message that says why.
- **P4 Core application and SDK.** No ICAP and decoupler path ("Reload core", `coreapp/src/partial.cc`); the SDK builds large
  cores only.
- **P5 Tools and packaging.** `cor_pack.py pack` (DFX), host key, contract checks, ICAP loaders, the host pin.
- **P6 CI.** No DFX lanes, no reference-core routing, no rebuild of cores on a host change.
- **P7 Documentation.** Every document that describes partial cores as current.
- **P8 Release and users.** 0.3.x is the last line with partial cores; old `.cor` files on users' cards are refused in 0.4.x.
- **P9 Cuts across.** Start time and flash writes per core start (every start goes through the flash scratch file
  `/Flash/legacy/fullcore.bit`, `docs/c64u-flash-layout.md`), and build time (a whole-device Vivado run per core).

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | the host builds as one full bitstream: no pblock, no partial, no `l2` instance in the netlist | Vivado log of the host job (no `=== T79` pblock lines, no `write_bitstream -cell l2`) | CI bitstream |
| S2 | P2 | a large core starts from the host menu and shows its machine (D10: one stands for all) | board, Alex, a photo | board session |
| S3 | P3 | a 0.3.x partial `.cor` on the card is not started; the host says it is a partial core from 0.3.x and that 0.4.x needs a large one | host app test unit with a DFX manifest + emulator picture (ux-review) | apptests, ue2emu |
| S4 | P4 | the core app has no ICAP or decoupler call; F8 offers no "Reload core" | grep check in lint (S6) + emulator picture | lint, ue2emu |
| S5 | P6 | a host change plans no core job | `ci/test_plan.sh` case: change in `host/` -> host only | CI lint (plan tests) |
| S6 | P1, P3-P6 | nothing reintroduces the partition: no `pb_l2`, `core_decouple`, ICAP load or DFX pack in code | a lint check (like `tools/check_no_old_core.py`) | CI lint |
| S7 | P7 | no document describes partial cores as current; history stays marked as history | the §5 list ticked, grep of the doc set | review |
| S8 | P9 | start time of a large core and the flash bytes written per start are measured and recorded | board, timed start; host log of the scratch-file write | board session |

## §3 Decision

- **D1 (Alex, 2026-12-04, #233).** "As of 0.4.x the system will no longer support ICAP (DFX Partial loading) .cor and reject
  old .cor files that of that kind." "So anyone out there building cores, you HAVE to move to large cores! The samples are
  trx64-ultimate and the community ones already made by others." Recorded as
  [ADR-0065](../adr/0065-large-cores-only-from-0-4.md).
- **D2 (coordinator).** 0.3.x (RC3 with T283) still ships with the partition; T283 D4's host work goes on for it. T284 is built
  on its own branch line after 0.3.x is out.

- **D3 (Alex, 2026-12-04, G7).** "If it does not build, convert it into a large core please and hang it at the end of the pipeline" (translated). The VIC-20 `vc20` did not route in the 45-minute limit after T283 D4's smaller `pb_l2` (CI run 47354091983); it is converted first, flat like the PET (`cores/vc20/mono/`).
- **D4 (Alex, 2026-12-19).** "Agents go, own repositories on the core-example base" and, for the partial cores, "open todos so that they
  become large cores" (translated). `atari800` (#317), `apple2` (#318) and `ddt_novic` (#319) each become a large core in a repository of
  their own in `trx64-mc`, made from core-example, and released through the registry; not a `mono/` tree here as D3 did for `vc20`.
  MultiCore stops building a core (`pipeline = false`, as T315 D4 did for coleco, defender and ti99) once its repository's release is
  in the registry. Q2 is answered by T315: their author ports coleco, defender and ti99 in their own repositories.

- **D6 (Alex, 2026-12-19, "Then go").** Built now as one bundle on branch `t284-large-host` (integration plus T315 S3, the removal of coleco,
  defender and ti99): gateware and CI (`t284-gw`), host application, core application, tools and the removal of atari800, apple2 and
  ddt_novic (T329 S9, `t284-app`), then the documents (P7). The host is built flat, like a large core; the null core's menu duties move
  into the host as its own module (D5). Merged into `integration` only after T329 S8 (the three cores from the registry pass on the board).

- **D7 (Alex, 2026-12-19, "1").** The large cores' own copies of the old host (`cores/<id>/mono/host/`, 14 cores) keep their decoupler
  signals: dead inheritance in a full bitstream, not a partition. S6's check (`tools/check_no_partition.py`) covers the host, CI, tools and
  the applications and leaves the cores' own trees out. The T284 branch changes nothing that goes into a large core's key, so no large core
  is built again and none needs a new board test.

- **D8 (Alex, 2026-12-19, translated: "The icon for large/partial core can go too. Right?").** The core-type badge of the host's core
  rows (T223 D7: "L" large, "P" partial, `host_core_rows.cc` `ctype`, drawn in `hostui.cc`) is removed, slot included: every core the
  host starts is large, and a 0.3.x partial already says so in its row (`partial core (0.3.x)`, refused).
- **D9 (Alex, 2026-12-20, "Then 1").** For the branch's host run the builder takes the branch's key code: the builder repository's
  variable `KEYCODE_REF` names `t284-large-host` while that run builds (no other run of this repository in that time), and goes back
  to `integration` right after it. The same for the branch's last run before the pull request (2026-12-20).

Open, one at a time:
- **D10 (Alex, 2026-12-20, translated: "and why S2 = every core starts? They are not different at all - if 1 large core starts, they all
  start").** S2 is one large core: every large core starts through the same path of the host, and no large-core key moved (D7).
- **Q1** Which of the seven DFX cores move to large for 0.4.x, which leave the set (ddt_novic never routed, atari800 never on a
  board)?
  Answered (Alex, 2026-12-11, translated): "They stay ICAP but have to move; open issues for 0.3.5, one per core": all six
  remaining DFX cores move, planned for 0.3.5 - #317 atari800, #318 apple2, #319 ddt_novic, #320 coleco, #321 ti99, #322 defender
  (T297 D2). Q2 (who ports the community cores) stays open.
- **Q2** Community cores (coleco, defender and ti99, all by Rick, GitHub OldMan2525): do we port them, or does he?
- **Q3** What the host keeps of the hardware it serves today through the contract (IEC bus, 1541 drive, DMA window, cw window,
  snoop): only what the menu needs, or more?
  Answered (Alex, 2026-12-19, translated: "Definitely 1"): the host keeps only what the menu itself needs. The blocks that serve the
  machine cores (IEC bus, 1541 drive, DMA window, cw window, snoop) leave the host bitstream; every large core brings its own from
  `blocks/`. Before the build, the menu's use of each block is checked in the code (a block the menu does use stays, with the line).
  The check (2026-12-19, read from `origin/integration` c0b901711; utilization of host run pull-50411330661, 20,152 LUT, WNS +0.052):
  the IEC bus, the 1541 drive, `dma_win`, `trx_io`, `trx_sys`, `trx_engine` and `drv_dbg` are not in the host at all, they are in layer 2
  (`c64ref`: 6,565 LUT, 25 RAMB36); `host/build.tcl:107-110` and `host/gideon_vhdl.tcl` only read them (dead reads, no LUT). The host
  holds their host end: the decode in `ultimate_sys.vhd` (`r_cw`, `r_dma`, `r_drive`, `r_gcr`, `r_rom`, `r_sidcv`, `r_iec`) and the edge
  registers in `top.v`. Core-only, they go: that host end, the decoupler (`dfx_decouple.v`), `portlock_clk`, `app_input`, `pktport_host`,
  `c64_text`, `pal_ram`, `reu_ddr_map`, the pad glue of the expansion port, cassette, paddles and SID slots, and `l2`. The menu keeps:
  RISC-V and `ultimate_sys`, DDR2, SD, flash gate, Ethernet, WiFi/ESP, TRNG, USB, keyboards, `bling_io`, `ui_buttons`, the I2C buses,
  `hdmi_out`, `overlay`, `pix_layer`, `av_rgb`/`av_port`, ICAP for IPROG, the clocks.
- **D5 (coordinator, 2026-12-19).** What the null core gives the menu today moves into the host: the ident block at 0x101A0000 (ID, CAPS,
  CAPS2, BUILD, IRQ_EN/IRQ_CAUSE for flip and vsync; `bootrom.c:79-81`, `hostapp.cc:35-44`, `trx_lv_port.cc:74,129,162`), the page-6
  path of the cw window to `pix_layer`, and a free-running 504 x 312 raster on `pix_x`/`pix_y` (`layer2_null.v`), so `vic_scaler` and
  `pix_layer` keep their frame events unchanged. The blocks the check left unclear stay as they are: `mode_ctl`, the audio path
  (`trx_tone`, `trx_gain`, `i2s_out`, HDMI audio packets), `case_leds`, and the board tooling `jtag_dbg`, `rv_dbg`, `con_ring` (the board
  tests use it); `mig_arb` keeps its cpu, `pix_layer` and JTAG clients.
- **Q4** Flash writes per core start (P9): accepted as they are, or a cache that skips an unchanged scratch file?
  Answered by the code: the cache exists since T297 D3. `legacy_flash_have` (`host/app/lib/legacy.cc:443`) finds the core in the flash
  drive by its stamp and starts it with no SD read and no flash write (`LH_HAVE`); only a core that is not there is written. S8 still
  measures the start time and the bytes written.

## §4 Out

- TRX64-Ultimate (`trx64u.cor`) and `trx64g.cor`: imported by pin (`release/imports/`), large already.
- Rewriting the history in done specs and archived notes: they stay as they were written.

## Build state (2026-12-20, night)

- All part branches are merged into `t284-large-host` (gateware, CI, core app, host app, docs, the final pass, D7, D8). Four review
  agents read the whole diff against integration; their findings are fixed on the branch.
- Large-core keys: all 15 mono keys computed with integration's tree and with the branch, in the pinned CI image on the builder:
  equal ("KEYS_EQUAL"). `tools/vivado_lib.tcl` keeps a stale comment (line 186, `ci/bitstream_layers.sh`): the file is hashed raw
  into every large key (D7).
- Open, blocks the host's Vivado run: the builder computes entry names with integration's key code (`KEYCODE_REF=integration`,
  T239.1). Integration's `host_key` needs a `reference:` line in `host/layers.txt`, which the branch no longer has, so the builder's
  key run of this branch fails (`ooc_key: host/layers.txt has no section core:`), and the branch's host name differs from
  integration's anyway. Either the builder takes the branch's key code for this build, or the key code reaches integration first.
  Alex decided: D9.
- Apps (2026-12-20): `tools/dev.sh riscv` ok; `tools/dev.sh test` "apptests ok (tier fast) in 463s". The UX review in ue2emu
  (branch image, 480p/720p/1080p) found two medium points, both fixed: F1 RETURN on a partial row said only "this entry cannot
  be started (see its badge)", and the S3 sentence was cut at 480p. Both places now say `Partial core from 0.3.x: get its large
  version in F5 Download.` (one line at 480p, emulator picture); the render bench checks F1 and F3. Open for Alex: A/S in the F3
  foot on a partial row, the update page's partial line. Not pictured: the core app's F8 (every core has its own app; the
  "Reload core" row is gone from the code).
- Builder (2026-12-20): the first branch run was red in lint (the boot ROM stamp after a comment in `faststart_rec.h`; the
  emulator-kit test's DFX fixture), both fixed. The second run's key run passed with the branch's key code (D9), then the poll
  stopped on every pass (`StopIteration`): `pull/poll.py` of the builder repository took the first `core-` name as the reference
  core, and the flat host has none. Fixed in the builder repository (138ee24, Alex: "Yes ... Do it."): no `core-` name = no
  reference core, the host lane builds host and aux.
- Runs (2026-12-20): 50571363738 (`bd9d5b44a`) built the host `host-8821409e4e96bfff`: WNS +0.118 ns, 12,090 LUT (37 %), 14,834 FF,
  24 of 75 block-RAM tiles; aux and every large core from the cache with unchanged keys (D7). 50597522478 (`0988ba8d6`, the S7 fixes) green,
  every job; `KEYCODE_REF` back to `integration` after each run (D9).

- S7 (2026-12-20): the §5 list is ticked, 48 of 53 rows have a dated commit or a checked "kept"; T4 fixed (9bb2bc019: `tools/core_toml.py` has no "dfx" lane kind); open: C5 (T278's own spec), D9 (needs TRX64-Ultimate, both sides), D12 (private overlay, after the merge), R3 (with the 0.4.0 release); D11's user copy of the skill is TRX64-Ultimate's and stays. Grep of the doc set: four sentences that still said partition or reference core as current are fixed (api.md 6.14.21 and 6.17.8, manual 13, PROVENANCE, layering-map); what remains is marked as history or as the refusal of 0.3.x partial cores.

## §5 Where we have to touch (the list)

State 2026-12-04 (grep of `integration` b59de5df5 for DFX, partial, ICAP, `pb_l2`, reconfiguration; counts are matching files).
Each row is ticked with the commit that does it.

### Gateware (P1, P2)

| # | Place | What changes | Done |
|---|---|---|---|
| G1 | `host/build.tcl` | floorplans A/B, pblocks, `SNAPPING_MODE`, `RESET_AFTER_RECONFIG`, T79 trial switches, `read_checkpoint -cell l2`, the grey-box partial (`write_bitstream -cell l2`, line 490) go; one full build | 2026-12-20: b21b5ca1b (host/build.tcl: one flat full build, no pblock, no partial) |
| G2 | `host/top.v`, `host/dfx_decouple.v` | the `l2` instance, the decoupler, the edge registers (T283 D4 a) go; what Q3 keeps moves into the host | 2026-12-20: b21b5ca1b, 057af7096 (no l2 instance, no decoupler file) |
| G3 | `host/core.tcl`, `host/layers.txt` | the reference core and the `core:`/`shared:` sections | 2026-12-20: 28c337518 (host/core.tcl gone, layers.txt has host:/shared:/ignore: only) |
| G4 | `host/ultimate_sys.vhd` | the buses to layer 2 (drv_io, gcr_io, cw, dma, snoop) per Q3 | 2026-12-20: b21b5ca1b, 057af7096 (layer-2 buses gone from ultimate_sys.vhd) |
| G5 | `contract/` (`layer2_ports.txt`, version, `host_pin.txt`) | the partition contract goes; the host pin (T94 D13) stays or goes with it | 2026-12-20: 28c337518 (contract/ and host pin gone) |
| G6 | `cores/c64ref/`, `cores/null/` | reference core and null core go (`null` builds the host update file today) | 2026-12-20: 28c337518 (cores/c64ref and cores/null gone) |
| G7 | `cores/{vc20,atari800,apple2,coleco,defender,ti99,ddt_novic}/` | each gets a `mono/` tree or leaves (Q1, Q2); `layer2_<id>.v` and `core_sources.tcl` go | vc20 done 2026-12-04 (D3): `cores/vc20/mono/` (core.toml, build_mono.tcl, build.sh, host/ copy of host/ with T283), `core.toml` and `core_sources.tcl` gone (the checker's list is `app/rtl_check_sources.tcl`), `layer2_vc20.v` stays (it is the core); 2026-12-20: c8b1e9fb9, 39313158f (coleco, defender, ti99 gone T315; atari800, apple2, ddt_novic gone T329 to own repositories; `cores/vc20/mono` is the one core left of the seven; its host emulator lane runs as a large lane, bd9d5b44a) |
| G8 | `cores/common/`, `cores/c64u/`, `cores/c1541/` | check who still reads them once no DFX core does | 2026-12-20: 28c337518 (checked: cores/common, c64u, c1541 are read by the host and the large cores via layers.txt; kept) |
| G9 | `host/icap_test/`, host sims of the DFX edge (`host/sim/dma_bus` ...) | go | 2026-12-20: 39ea3e1b3 (host/icap_test and the host-edge benches gone) |

### Host application (P3)

| # | Place | What changes | Done |
|---|---|---|---|
| H1 | `host/app/lib/coreboot.cc/.h` | ICAP load, decouple, contract and host-key checks go; start = IPROG (`cfw.cc`, `legacy.cc`) | 2026-12-20: 2b0fbb856 (coreboot keeps clock and IPROG check) |
| H2 | `host/app/lib/hostui.cc:448` (the large/full test), `coremaint.cc`, `cfw.cc` | a manifest without `kind = "large"` is refused with the S3 message | 2026-12-20: 2b0fbb856, e5ebce81a (COR_ERR_PARTIAL, refused with the S3 text) |
| H3 | `host/app/lib/hostui.cc`, `startcheck.cc`, `legacy.cc` | DFX-only rows, checks and wording | 2026-12-20: bf60a011f, e5ebce81a, dee8ab37f (no host key, contract row or L/P badge) |
| H4 | `host-app/software/io/icap/` | Gideon's ICAP driver: still needed? | 2026-12-20: kept: `io/icap/icap.h` is Gideon's register map for the IPROG loader, no partial-load driver; in `environment.mk` |
| H5 | `tests/hostapp/` (`test_corlarge.cc`, `test_cor.cc`, `test_correc.cc`, `emu_host.sh`, render) | DFX cases go, S3 case added | 2026-12-20: e5ebce81a, 5e4e2480b (DFX cases gone, S3 refusal cases added) |

### Core application and SDK (P4)

| # | Place | What changes | Done |
|---|---|---|---|
| A1 | `coreapp/src/partial.cc/.h` | "Reload core" goes | 2026-12-20: 6031a8853 (partial.cc/.h gone) |
| A2 | `coreapp/src/hw.cc/.h`, `boot.cc`, `cor.cc`, `board.cc`, `ctx.h`, `start.h`, `menutree.h` | ICAP/decoupler access and the partial branch | 2026-12-20: 6031a8853, 2bc52477a (partial branches in boot, hw, ctx, menutree gone) |
| A3 | `coreapp/gateware/host.toml`, `shared.toml` | host-side registers of the partition | 2026-12-20: 2bc52477a (no partition or decoupler block; `icap_*` stays: IPROG) |
| A4 | `tests/coreapp/` (`test_hostkey.cc`, `cor_build.h`, render) | DFX cases | 2026-12-20: 6031a8853, 2bc52477a (DFX cases gone) |
| A5 | `docs/dev/sdk-guide.md`, SDK templates | large cores only | 2026-12-20: 32f0a761e, 7fb5f13e3 (sdk-guide: large cores, nes example) |

### Tools and packaging (P5)

| # | Place | What changes | Done |
|---|---|---|---|
| T1 | `tools/cor_pack.py` (+ `test_cor_pack.py`, `test_descrec.py`) | `pack` (DFX), `contract`, `host_key`, partial record go; `pack-large` stays | 2026-12-20: 7436d5f43 (pack-large only; partial refused by check) |
| T2 | `tools/t79/` (`icap_load.py`, `partial_load.py`), `tools/legacy_boot/` | go or move to history | 2026-12-20: 6031a8853, 28c337518 (tools/t79, tools/legacy_boot gone) |
| T3 | `tools/host_pin.sh`, `tools/check_no_old_core.py`, `tools/rtl_check.py` | per G5; S6 check added | 2026-12-20: 28c337518, 45f318d5e (host_pin.sh gone; check_no_partition.py is the S6 check) |
| T4 | `tools/core_toml.py`, `tools/core_move.py`, `tools/pack_cores_mc.sh`, `tools/sdk_check.sh`, `tools/ue2emu_core.py`, `tools/test_app_build.py`, `tools/test_make_release_mc.py` | DFX branches | open: tools/core_toml.py keeps a dead "dfx" lane kind (lines 18, 28, 131-136); done 2026-12-20: a2f20f45c, 6af363a84 (core_move, ue2emu_core, sdk_check, pack_cores_mc.sh, tests) |
| T5 | `docs/board-tooling.md` | swap and partial-load steps | 2026-12-20: 1093e59a6 (board-tooling without swap and partial load) |

### CI (P6)

| # | Place | What changes | Done |
|---|---|---|---|
| C1 | `ci/plan.py`, `ci/test_plan.sh`, `ci/dispatch.py`, `ci/orchestrate.py` (+ tests) | DFX lanes, "host change = every DFX core", reference core | 2026-12-20: ef7e02d6f, 0ff3e27c3 (no DFX lane, no reference core; host change plans the host only) |
| C2 | `ci/bitstream_layers.sh`, `ci/test_layers_flow.sh`, `ci/bitstream.sh`, `ci/lib.sh` (host key, `T79_*`) | layer flow goes | 2026-12-20: 28c337518, 0ff3e27c3 (layer flow gone, host key of the flat host stays) |
| C3 | `ci/package.sh`, `ci/pack_one.sh`, `ci/base_cor.py`, `ci/targets.txt`, `ci/lane.sh` | DFX packing | 2026-12-20: 5872f3020, 6af363a84 (lane.sh/package.sh pack large cores only; pack_one.sh gone) |
| C4 | `.github/workflows/matrix.yml`, `ci/fetch_bits` tests | DFX jobs | 2026-12-20: caa2b9a71, 971ed9608 (matrix: host, aux, mono-<id>) |
| C5 | T278 (Hetzner runners: "large cores only") | now the whole build | open: T278's own spec (still describes DFX and reference-core lanes; the builder repository was fixed for the flat host, 138ee24) |

### Documentation and architecture (P7)

| # | Place | What changes | Done |
|---|---|---|---|
| D1 | `docs/adr/0065-large-cores-only-from-0-4.md` + `README.md` | the decision | 2026-12-04 |
| D2 | ADR-0055 (ICAP load), ADR-0063 (pb_l1 grows) | marked superseded for 0.4.x | 2026-12-04 |
| D3 | ADR-0058, ADR-0059, ADR-0061 | IPROG for every core; picture path and video out without the partition | 2026-12-20: 765cf2754 (addenda: IPROG for every core, picture path without partition) |
| D4 | `docs/dev/core-guide.md` | the DFX/large choice becomes "large"; note of #233 at the top | 2026-12-04 (note); 2026-12-15 (guide: large cores only, DFX sections removed, core-example as the start) |
| D5 | `docs/dev/core-app-guide.md`, `docs/dev/boundary-trx64u.md` | partial paths | 2026-12-20: 5462955ec, d82f98582 (core-app-guide without partial cores; boundary-trx64u has none) |
| D6 | `docs/layering-map.md` | layer 2 as a partition goes | 2026-12-20: b8f9b88ed (no partition; the 2026-10-16 columns marked history) |
| D7 | `docs/manual/` 03, 04, 05, 08, 09, 11, 13, 16 | partial cores, "Reload core", swap; with the 0.4.x release | 2026-12-20: 3a7d3186a, d6f6637ed, 62a9c82d6 (manual 03, 04, 05, 09, 11, 13, 16: partial cores refused, no Reload core) |
| D8 | `docs/boot-chain-concept.md`, `docs/c64u-flash-layout.md`, `docs/generic-app-requirements.md`, `docs/other-cores.md`, `docs/ultimate-app-hw-spec.md` | partition, null core in flash | 2026-12-20: 98c972177, e3e6afbd6 (no partition, no null core in flash) |
| D9 | `docs/contracts/trx64u-firmware-handover.md` | both sides (TRX64U-FW session) | open: needs TRX64-Ultimate (both sides); still describes the partition: lines 161 (partial bitstream remains), 201-202 (no `partition` block), 229 (no decouple at +0x20) |
| D10 | `docs/ui/` (row audit, checklist) | DFX rows | 2026-12-20: checked: no DFX or Reload core rows in docs/ui; unchanged |
| D11 | `CLAUDE.md`, `.claude/skills/fpga-gateware/SKILL.md`, the user's copy of that skill | tree, floorplan, DFX sections | 2026-12-04 (CLAUDE.md note); 2026-12-20: 49fb0d0b5, 5698e60bf, ea173c97f (CLAUDE.md tree; repo skill rewritten); not changed: the user copy of the skill is TRX64-Ultimate's |
| D12 | private overlay: `.claude/context.md`, the site (arc42, floorplan), the T239.3 page | architecture pictures | open: private overlay, after the merge |
| D13 | `PROVENANCE.md:28` | "the partial bitstream of one core" | 2026-12-20: 2e244e294 (PROVENANCE: no partial bitstream, null core or decoupler file) |

### Release (P8)

| # | Place | What changes | Done |
|---|---|---|---|
| R1 | discussion #233 | announced (Alex) | 2026-12-04 |
| R2 | `release/boards/u64e2.toml`, `release/imports/release.txt` | DFX entries | 2026-12-20: 73eda2af6 (DFX entries gone) |
| R3 | the 0.4.0 release notes | partial `.cor` files are refused; which cores moved | open: with the 0.4.0 release |
