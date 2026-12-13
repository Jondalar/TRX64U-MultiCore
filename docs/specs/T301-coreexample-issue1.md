# T301 — The notes of CoreExample issue 1 are fixed: the example's build scripts, its l2 bench, the SDK's app flags and a cartridge-console example

**Status:** PROPOSED (2026-12-13, Alex: "put an agent on it").
**Repo:** TRX64U-MultiCore (`docs/dev/sdk-guide.md`) and TRX64U-MC-CoreExample (`tools/`, `cores/example/sim/l2/`). Files that
CoreExample's `tools/sync_manifest.toml` copies from here are fixed here and travel by `tools/sync_from_multicore.py`; the rest of the items are
CoreExample's own upstream paths (`ci/upstream.toml`) and are fixed there, on branch `issue1-fixes`.
**Number:** T301 (registry: `TODO.md`).
**Origin:** Jondalar/TRX64U-MC-CoreExample#1, "Notes from building an Intellivision core with the CoreExample / SDK 0.6.3" (an outside developer).
**Depends on:** nothing.
**Milestone:** M3.

---

## §1 The problem

An outside developer built a core from the CoreExample with SDK 0.6.3 and listed what went wrong. There is no item 8 in the issue.

- **P1 (issue 1)** `tools/build_core.sh` starts `vivado -log "$bd/vivado.log"` before `build_core.tcl` makes `$bd`: Vivado warns `[Common 17-183]`
  and `out/vivado.log`, which the script's errors point to, does not exist.
- **P2 (issue 2)** `tools/build_local.sh` runs `nice timeout 4h build_core.sh` as PID 1 of the container; orphaned Vivado helpers become zombies and
  Vivado waits for ever after synthesis, until `timeout` kills it silently (exit 124). The same tree built in 19 min 38 s with `docker run --init`.
- **P3 (issue 3)** `app/lib/appflags.mk` has `MARCH ?= rv32im`; GCC >= 12 needs `_zicsr` (and `_zifencei`) for the CSR instructions of `appsvc.cc`.
- **P4 (issue 4)** The SDK guide shows no core with a cartridge slot (ROMs, media, pads): only the hooks style without them.
- **P5 (issue 5)** The l2 bench runs from the build cache; Vivado runs from `stage/host`, so a core's `$readmemh` paths relative to `stage/host`
  do not resolve in the bench.
- **P6 (issue 6)** The picture checks of the generated `tb_l2.cpp` are the example's (colour bars, frame counter while frozen); the file does not say
  a new core rewrites them.
- **P7 (issue 7)** `cores/example/sim/l2/unisim.v` models MMCME2_ADV and BUFG only; the host top leaves PLLs free, so a core may use PLLE2_BASE.
- **P9 (issue 9)** `tools/pack_core.sh` line 37 tests the raw `--bit` argument against `$ROOT/*`; a relative `--bit` is refused although the absolute path was made one line above.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | Given a stage without `$bd`, the `vivado` call finds the log's directory | `tests/tools/test_build_scripts.sh` (CoreExample): a fake `vivado` on the PATH writes to its `-log` argument; the run passes only when the file exists | Mac, no Vivado |
| S2 | P2 | The container of `build_local.sh` has an init process; exit 124 prints a line | same test: a fake `docker` records its arguments (`--init` before the image) and a fake `timeout` exits 124 | Mac |
| S3 | P3 | The SDK guide names the build image's compiler as the one the app builds with, and the error of GCC 12 | `grep` of section 2.1 and of the row in section 11 | Mac |
| S4 | P4 | The SDK guide has a section for a cartridge console | `grep` of the section, and every file name it names exists in `cores/coleco/app` | Mac |
| S5 | P5 | `l2.sh` runs the model with `stage/host` as its working directory | `tests/tools/test_build_scripts.sh`: `l2.sh` text holds the `cd` into the stage and passes `bash -n` | Mac |
| S6 | P6 | The generated `tb_l2.cpp` header says the picture checks are the example's | `grep` in the same test | Mac |
| S7 | P7 | `unisim.v` has a PLLE2_BASE that elaborates | `tests/sim/pll_model.sh` (CoreExample): verilator lint of `unisim.v`, then iverilog counts the clocks of a PLLE2_BASE (100/50/25 MHz from x10, /10 /20 /40) | Mac |
| S8 | P9 | A relative `--bit` is accepted | `tests/tools/test_build_scripts.sh`: the function of the check on a relative path in a temp tree | Mac |

## §3 Decision

D1. Items 1, 2, 5, 6, 7, 9 are in CoreExample's upstream paths (`tools/*`, `cores/example/*`): fixed there. Items 3 and 4 are in MultiCore
(`docs/dev/sdk-guide.md` is copied to `docs/upstream/multicore/sdk-guide.md`).
D2. Item 3 is declined (Alex, 2026-12-13, translated: "Why does he not build it with our runner image?! The errors do not happen there"; then
"Yes please" to declining it): the reporter builds in the build image; item 3 came from a check without docker. The app is built with the build
image's compiler only, and the SDK guide says so (2.1 and a row in section 11). `app/lib/appflags.mk` stays as it is: a change to it is an input of
every app lane and would rebuild and retest all of them for an output that stays the same.

## §4 Out

Item 3 is declined (D2, Alex): no change to `app/lib/appflags.mk`. The Intellivision core itself is the reporter's.

## §5 Decisions taken while building

- CoreExample branch `issue1-fixes` (local, not pushed) holds P1, P2, P5, P6, P7, P9, the tests and the lint hook. `ci/lane.sh` had the same
  missing `--init` as `build_local.sh` and is fixed with it. `docs/upstream/example-core.md` names the PLL model, the example's picture checks and the bench's working directory.
- P3: the probe in `appflags.mk` that was built first is dropped with D2; the branch carries only the guide's sentence and row.
- P4: section 4.3 of `docs/dev/sdk-guide.md` describes the ColecoVision's declarations (the smallest complete cartridge console in the tree); it is not a second example core.
- Delivery: CoreExample gets the guide with `tools/sync_from_multicore.py <commit>`.

---
