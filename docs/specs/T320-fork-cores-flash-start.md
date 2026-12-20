# T320 — A large core built from core-example starts with Core program = Flash: it carries the core's boot ROM, not the host's

**Status:** BUILT 2026-12-17 (PR #405, the plan fix PR #407), shipped in release 0.3.4 (2026-12-17); core-example's sync merged (core-example #13, tag
`v0.1.5`). Open: S4 on the board (a fork rebuilt with the core's ROM, Core program = Flash), asked of #392's reporter. Before: PROPOSED (2026-12-17, Alex,
#392); BUILT 2026-12-17 (branch `t320-core-bootrom`; core-example branch `bootrom-core`), S4 pending the board.
**Repo:** TRX64U-MultiCore — the boot ROM source and its packages (`host/bootrom/`, `host/bootrom_core_pkg.vhd`), the freshness check
(`tools/check_bootrom_fresh.sh`), the bench `host/sim/flash_boot`, the core guide. trx64-mc/core-example — the sync (`tools/sync_manifest.toml`,
`tools/sync_from_multicore.py`) and `docs/upstream/layout.md`.
**Number:** T320 (registry: the table in `TODO.md`).
**Origin:** [#392](https://github.com/Jondalar/TRX64U-MultiCore/issues/392); Alex, 2026-12-17 (translated): "ok, then that must be fixed, urgently."
**Depends on:** T290 (the boot ROM's fast start), T297 D8/D16 (the setting Core program), T279.1 (core-example and its sync).
**Milestone:** M3.

---

## §1 The problem

A fork author builds a large core from trx64-mc/core-example (Rick's Intellivision, the GameBoy and GBA forks). Alex starts it from the host menu. With
Settings > Core program = `SD card` it starts. With `Flash` the screen stays black.

The chain, read in the code of `origin/integration` (`ed70e2096`):

1. Core program = `Flash`: the host application arms a one-shot fast-start record and the ESP32 cycles the power (`legacy_fast_oneshot`,
   `host/app/lib/legacy.cc`).
2. The host's boot ROM, `fast_start()` in `host/bootrom/bootrom.c`: copies the core's application to DDR2, writes `FS_MARK0` = 0x54535446 ("FTST") at
   0xFF40 and `FS_MARK1` = ~"FTST" at 0xFF44, the boot magic 0x1571BABE at 0xFFFC and the entry at 0xFFF8, and issues IPROG to the core's bitstream.
3. The core's bitstream runs its own boot ROM. A fork's is the host's ROM: core-example's sync copies MultiCore's `host/bootrom_pkg.vhd` (blob
   `f03cee30ae`) into `blocks/host/bootrom_pkg.vhd` (manifest `[block.host]`). Its `main()` checks the full marker first: `fs_failed = 1`,
   `FS_MARK0 = 0`, boot magic = 0, console "Fast start failed". It does not jump. The flash boot of the host application needs the flash bitstream's
   build stamp, which is not the core's: "Not this bitstream's flash", then "Waiting for JTAG image." for ever.
4. Core program = `SD card`: the running host application stages the application and writes only the boot magic, no marker. The same ROM jumps.

MultiCore's own large cores carry older copies, `cores/<id>/mono/host/bootrom_pkg.vhd`: blob `fbd3547c7e` (the ROM before T265, snapshot of
2026-11-12: amiga, amiga1200, c128, c264, c64scpu, cpc, diag, neogeo, nes, pet, snes, zx, zxnext) and blob `886c4cff07` (vc20: the T265 guard ROM of
`670bff8fd`). Neither knows the marker; both jump on the boot magic. Rick's CP/M core (built in this tree's style) carries vc20's ROM and starts from
`Flash`; his Intellivision carries `f03cee30ae` and hangs.

Parts:

- **P1** One boot ROM source gives a ROM that a core can carry: no fast start, no marker rule, the boot magic taken on both ways, the JTAG load and
  requests kept, never the host application from the flash.
- **P2** The host's ROM stays as it is.
- **P3** core-example's sync gives every fork the core's ROM, also at every later automatic sync.
- **P4** A fork core rebuilt with it starts with Core program = `Flash` on the board.
- **P5** The docs say which ROM a fork carries and why.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | The core's ROM takes the boot magic with the full marker in DDR2 (the flash way) and without it (the SD way); the marker words stay as they were. Control: the host's ROM with the same DDR2 state does not jump (T290's fall-back rule). Also on the core's ROM: no flash boot without a hand-over, and trxdbg's request (boot a staged image) works | `host/sim/flash_boot/run.sh`: cases `core_flash_way`, `core_sd_way`, `host_flash_way`, `core_no_magic`, `core_request` (build `core` of the bench, `host/bootrom_core_pkg.vhd`) | `ci/sims.txt` tier 2 (`flash_boot`), by hand here (GHDL in a container) |
| S2 | P2 | `host/bootrom_pkg.vhd` is byte-identical to integration's | sha256 before and after `tools/build_bootrom.sh` | by hand, §5 |
| S3 | P3 | A core-example sync against the MultiCore commit puts the core's ROM into `blocks/host/bootrom_pkg.vhd`; `--check` is clean after it; core-example's lint is green | `tools/sync_from_multicore.py <commit> --multicore <checkout>`, then `--check`, `ci/lint.sh tree`, `ci/lint.sh core:example` (core-example) | by hand, §5 |
| S4 | P4 | A fork core rebuilt with the synced ROM starts with Core program = `Flash` (its menu comes up), and still with `SD card` | board: Rick's Intellivision or the GameBoy core | board session (Alex) |
| S5 | P5 | MultiCore's core guide (section 5 "The boot ROM"), core-example's `docs/upstream/layout.md` (Blocks), the source header of `bootrom.c` and `PROVENANCE.md` say which ROM a fork carries and why | review of the diff | this branch |

No negative control beyond S1's: the core's ROM writes no flash and persists nothing (T174 D5.4). The control in S1 shows the bug itself.

## §3 Decision

- **D1 (coordinator, 2026-12-17, from #392): one source, two packages.** `host/bootrom/bootrom.c` gets the switch `TRX_FASTSTART` (default 1). 0 leaves
  out `fast_start()` with its helpers and defines, and the marker rule in `main()` (the `fs_failed` block and the `fast_start()` call).
  `host/bootrom/Makefile` builds it beside the bench's noguard ROM into `host/bootrom_core_pkg.vhd` (package name `bootrom_pkg`, so it is a drop-in).
- **D2 (read in `main()`): the core's ROM keeps the guard, the stamp-checked flash boot, `guard_recover` and the JTAG requests.** On a core they never
  start the host application: the flash boot needs the flash bitstream's USR_ACCESS stamp to equal the running one (`host/top.v` `USR_ACCESSE2`, the
  stamp is the build's TIMESTAMP), and a core is another build. The request path's `guard_info` serves `trxdbg boot check` on a core as on the host.
  With them the core's ROM is byte-identical to vc20's copy (§5), the ROM that Rick's CP/M starts from `Flash` with. Lost: a smaller ROM without them,
  which no board has run.
- **D3 (coordinator): MultiCore's own large cores keep their copies.** They work; moving them is not part of this.
- **D4: core-example takes the core's ROM under the host's name.** A block file of the manifest may be `"<source>=<name>"`; `[block.host]` names
  `"bootrom_core_pkg.vhd=bootrom_pkg.vhd"`, so `host/gideon_vhdl.tcl` (`bootrom_pkg.vhd`) reads it unchanged. The automatic sync
  (`ci/sdk_pin_push.py`, T303 D10; removed by T334 D3: the foundation's release job moves the pin alone, the sync runs by hand) runs core-example's own script and manifest from its `main`; MultiCore has no copy of either. So the change lives
  in core-example and holds for every later sync.
- **D5: the freshness check compares content, not history.** `tools/check_bootrom_fresh.sh` was red when the last commit of `host/bootrom/` came
  after the last commit of `host/bootrom_pkg.vhd`. D1 changes the source and leaves the host's package byte-identical, so git has no package commit
  to show. Every `make` now writes `host/bootrom/packages.sha256` (the inputs: `Makefile`, `crt0.S`, `bootrom.c`, `linker.ld`, `mkpkg.py`,
  `host/app/lib/faststart_rec.h`; the three packages). The check runs `sha256sum -c` on it: red for a source changed without a rebuild, and for a
  package edited by hand or not committed. It also works in a shallow checkout.
- **D6 (Alex, 2026-12-17, translated; D1 moved the host key though the host's package stayed byte-identical):** asked whether the host key should
  count only the package and not its source: "Yes, then go, otherwise it takes 1-2 hours again." `host/bootrom` moves from the `host:` section of
  `host/layers.txt` to `ignore:`; the host builds from `host/bootrom_pkg.vhd`, which stays in `host:`. D5's check (`tools/check_bootrom_fresh.sh`,
  lint) keeps every package built from the sources. The list change moves the host key once: the host and the DFX cores routed against it
  (apple2, atari800, coleco, ddt_novic, defender, ti99) build once; the large cores' keys read nothing under `host/`. Later source changes that
  leave the host's package as it is build nothing.

## §4 Out

- The copies of MultiCore's own large cores (D3).
- The host's fast start and the host application: unchanged.
- The forks themselves: each fork merges core-example's tag that has the sync, or puts the core's ROM in `cores/<id>/override/host/bootrom_pkg.vhd`
  until that merge (core guide section 5, core-example `layout.md`). Nothing is pushed into a fork from here.
- The source `host/bootrom/` stays in the host key (`host/layers.txt` `host:`, `contract/host_pin.txt`); see §5 "Host key".

## §5 Decisions taken while building

### 2026-12-17, built (branch `t320-core-bootrom` from `origin/integration` `ed70e2096`)

- **The build is reproducible.** `tools/build_bootrom.sh` (u64-build-env, Apple `container`, `nice -n 15`) on the unchanged source gave the committed
  packages byte for byte: `host/bootrom_pkg.vhd` sha256 `58bba7ff21c9c542bf1f8635c40905f32f3324e029b09c280abfd90d4db36f1e`,
  `host/sim/flash_boot/bootrom_noguard_pkg.vhd` `8f11e77ce60daefe3c0a9d5becfc2cc2c5ae218d27b3926f938bd12b55c6d317`.
- **S2 (proven).** After D1, the same build: `host/bootrom_pkg.vhd` `58bba7ff21c9c542bf1f8635c40905f32f3324e029b09c280abfd90d4db36f1e` (equal to
  `git show origin/integration:host/bootrom_pkg.vhd`), the noguard package unchanged. Sizes: host ROM text 5928 bytes, core ROM text 4141 bytes.
- **The core's ROM is vc20's.** `host/bootrom_core_pkg.vhd` sha256 `6fbb8b0b8faf2496da72c8ba6d8bbf4381859fba259d85edcadc0c888057408b` = blob `886c4cff07`
  = `cores/vc20/mono/host/bootrom_pkg.vhd`. `git diff 670bff8fd ed70e2096 -- host/bootrom/bootrom.c` holds only T290's additions, and D1 takes out
  exactly those; the compiler gives the same bytes.
- **S1 (proven).** `sh host/sim/flash_boot/run.sh` (GHDL 5.0.1 in the `a8-ghdl` container, 2 CPUs, `nice -n 15`; all 32 cases): `ALL PASS`. The new
  lines: `core_flash_way` "the core's application ran (marker B0B0CAFE)", "boot magic cleared", "flash not read (0 bytes)", "no fall-back rule",
  "marker words as they were: 54535446 ABACABB9"; `core_sd_way` the same with "00000000 00000000"; `host_flash_way` (control, the host's ROM) "no
  jump, waits (waiting)", "fall-back rule: magic cleared", "failed form of the marker left for the host application"; `core_no_magic` "status 5",
  "no flash boot, waits (waiting)"; `core_request` "status 1", "source 2", "booted from DDR2, memory equals the image". The 27 cases of T15 and T265
  pass unchanged on the host's ROM (`guard_time`: 72935 us with the guard, 71552 us without).
- **S3 (proven against `92ab5029`, the first commit of this branch).** core-example branch `bootrom-core` (`3c93c15c`, from its `main`
  `e6d295c`): `tools/sync_from_multicore.py 92ab5029da4c3d07d07cda5f2ea227c82352d0ac --multicore <this checkout>` "sync: MultiCore 92ab5029da4c, 225
  files, 13 to change" (11 `FROM` files, `blocks/host/bootrom_pkg.vhd` and the core guide copy); `blocks/host/bootrom_pkg.vhd` sha256
  `6fbb8b0b...` (the core's ROM), `blocks/host/FROM` lists `"bootrom_pkg.vhd (from bootrom_core_pkg.vhd)"`. `--check` after it: "0 to change", exit
  0. `ci/lint.sh tree`: "lint tree: green" (FROM files, ownership, new_core, build scripts, syntax). `ci/lint.sh core:example`: "lint core:example:
  green"; its stage `build/example/stage/host/bootrom_pkg.vhd` has sha256 `6fbb8b0b...`. A sync against `ed70e2096` (no core package) stops:
  "path 'host/bootrom_core_pkg.vhd' ... not in 'ed70e2096...'". So core-example's branch merges only after this repository's `main` has T320,
  and its sync is redone against that `main` commit (by hand; the `sdk-pin-push` named here was removed by T334 D3).
- **S5 (done):** `docs/dev/core-guide.md` section 5 "The boot ROM" (title of section 5 extended), `PROVENANCE.md` (Boot ROM row), the header of
  `host/bootrom/bootrom.c`; core-example `docs/upstream/layout.md` (Blocks: the host row and the paragraph "The boot ROM"), the manifest's comment.
  core-example's copy of the core guide (`docs/upstream/multicore/core-guide.md`) gets the new section with the next sync after the merge.
- **S4 (pending, board):** the fork's pipeline builds the `.cor` once the fork has the core's ROM (core-example's tag with the sync merged, or the
  override). On the board: Settings > Core program = `Flash`, start the core from the menu: its menu comes up. Then `SD card`: it starts as before.
- **Host key.** `host/bootrom` (the source folder) is a `host:` entry of `host/layers.txt` and pinned in `contract/host_pin.txt`. D1 changes
  `bootrom.c` and `Makefile` and adds `packages.sha256`, so the host key moves although `host/bootrom_pkg.vhd`, the one file `host/build.tcl` reads
  of it, is byte-identical: the pipeline builds the host once more and the partial cores against it. `tools/host_pin.sh --update` is in the commit
  (T94 D13: a host change needs Alex's go). `host/bootrom_core_pkg.vhd` is an `ignore:` entry: no host build reads it.
- **Bench input.** `ci/sims.deps` `flash_boot` lists `host/bootrom_core_pkg.vhd`. `tb_flash_boot.vhd` writes one more line, `FSMARK` (0xFF40,
  0xFF44); `run.py` reads it.
- **The integration run of PR #405 was red at the package (run 50115546949).** D6 moved the host key, and the builder built the host and the six DFX cores
  (all nine entries published). The plan, however, reads changed paths. `host/bootrom` and `host/layers.txt` are in no section it plans for. The plan
  therefore named no host, and the package took the base's `.cor` of apple2, atari800, coleco, ddt_novic, defender and ti99. Those carry the old host key,
  and `cor_pack.py check --host-key 5cff6b9a` refused all six. Fix: `ci/targets.txt` row `host/layers.txt -> host`, because the file names the host key's
  inputs. Measured with `ci/plan.py make --base 130a51925` in the CI image: without the row, host False and dfx []; with it, host True and dfx apple2,
  atari800, coleco, ddt_novic, defender, null and ti99.
  Side effect: every edit of `host/layers.txt`, a comment too, now plans the host and every DFX core (lanes and packages, no Vivado while the key is
  unchanged). Open and not fixed here: moving a path out of the `shared:` section moves every large core's key (`mono_specs`), and nothing plans the
  large cores for it. Their packages are not checked against a key, as the DFX ones are by `--host-key`.

### 2026-12-17/18: release 0.3.4 and core-example

- Release 0.3.4 (`main` `5e6bd9df9`, 2026-12-17) carries `host/bootrom_core_pkg.vhd` (PR #405, merge `70bc5f1f1`) and the plan fix (PR #407, merge `3027f166e`).
- **core-example (S3 on its `main`):** the branch `bootrom-core` (`c1e2ec04d6`, "The sync takes MultiCore's core boot ROM as blocks/host/bootrom_pkg.vhd")
  merged as core-example #13 on 2026-12-17 22:09 UTC (merge `c5ef4ffd`), after this repository's `main` had T320 and after the SDK pin push of the release
  had synced core-example to `5e6bd9df` (`6960dbf144`, "Sync from TRX64U-MultiCore 5e6bd9df, sdk.pin sdk-0.6.6"). Read on `c5ef4ffd` (2026-12-18):
  `blocks/host/bootrom_pkg.vhd` sha256 `6fbb8b0b8faf2496da72c8ba6d8bbf4381859fba259d85edcadc0c888057408b` (equal to this repository's
  `host/bootrom_core_pkg.vhd`), `blocks/host/FROM` lists `"bootrom_pkg.vhd (from bootrom_core_pkg.vhd)"`. Tag `v0.1.5`, release `example-v0.1.5`
  (2026-12-18 01:54 UTC; run 50204432467 of the tag push: success, 01:50:05-01:54:39 UTC). A fork takes the core's ROM when it merges that tag, or with
  the override until then (§4).
- **S4: open.** It needs a fork rebuilt with the core's ROM and started with Core program = Flash; asked of #392's reporter on 2026-12-18 (#392 stays open).
