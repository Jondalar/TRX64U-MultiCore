# T357: an outside pull request that changes gateware can get a green run

**Status:** PROPOSED (2026-12-24, Alex: "Create a todo for the topic and put both parts in, please", translated). No release planned yet.
**Repo:** part A: TRX64U-MultiCore and its builder; part B: trx64-mc/core-example (pipeline and docs), from there all core repositories.

## §1 The problem

Someone outside sends a gateware fix. Whatever they do, the run is red, and the maintainer would have to merge without a proven bitstream.

- **Part A, MultiCore.** The builder publishes the bitstreams of an outside commit only if the commit did not change the build scripts, because the content
  keys do not cover them (T239.1 D26). `ci/` and `tools/` hold build, tests, lint and packaging side by side, so it compared all of both. But our lint demands
  a line in `ci/sims.txt` for a new bench, and a change of Gideon's sources needs its patch in `tools/patches/gideon`. Seen on #475 (T340), then #500.
- **Part B, the core repositories.** All 15 cores in `trx64-mc` build on rented servers (`[vivado] host = "ephemeral"`). A pull request never reaches such
  a server (`ci/dispatch.py` sets the host to `none`), on purpose: foreign code would run there. A changed gateware has a new key, no release holds its
  bitstream, and a missing bitstream with host `none` is red. `CONTRIBUTING.md` says the bitstream comes after the merge. Pull requests that change only
  the app are not affected.

**Done at once for part A (2026-12-24, Alex: "Yes"):** the builder leaves the bench lists and the Gideon patches out of the comparison (`Mirror.NOT_BUILD`
in its `pull/keys.py`). Any other difference is reported right after the approval, and nothing is built. That list is kept by hand.

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | A | An outside pull request with a gateware fix, its bench and its patch gets its bitstreams and a green run | the run of #500 after the change |
| S2 | A | An outside pull request that changes a build script is told so after the approval and is not built | unit test of the builder (exists) |
| S3 | A | A build that reads a script outside the build folder is red | a check in lint |
| S4 | A | The move into the build folder changes no content key: no bitstream is built again | the dispatcher's plan of the moving commit |
| S5 | B | The maintainer has read an outside pull request and starts its bitstream; the pull request's next run finds it and is green; its author did nothing | one such pull request in a core repository |
| S6 | B | Before that, the pull request says "waits for the maintainer's bitstream", not only red | the same pull request |
| S7 | B | No code of a pull request runs on the rented server before the maintainer has read it | `ci/check_workflows.py`; the host stays `none` for pull requests |

## §3 Decision

- **Part A:** one folder holds everything the bitstream build uses (Alex: "in the long run everything that is build is isolated in one folder, right?",
  translated). The builder compares that folder and nothing else, and `Mirror.NOT_BUILD` goes. Open: its name, and which helpers of `tools/` go with it
  (`core_toml.py`, `vivado_lib.tcl` and others are read by the build and by other stages).
- **Part B:** the maintainer reads the pull request, pushes exactly that commit as a branch of the core repository, the push builds and publishes the bitstream
  under its content key, and the pull request's run is started again. By the code this works today; it has not been tried. To do: try it once, the message of
  S6, and the way described in `CONTRIBUTING.md` and `docs/upstream/pipeline.md`. Later perhaps one button for push, build and restart.

## §4 Not in it

Decided with Alex when the spec is refined.

## §5 Built

- 2026-12-24, part A: the narrower comparison and the early message are live on the builder. A new run of #500 is started; it waits for the approval.
