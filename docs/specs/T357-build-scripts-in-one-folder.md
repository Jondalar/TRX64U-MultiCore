# T357: everything the bitstream build uses lies in one folder

**Status:** PROPOSED (2026-12-24, Alex: "in the long run everything that is build is isolated in one folder, right?", translated). No release planned yet.

## §1 The problem

- `ci/` holds the build of the bitstreams, the tests, the lint and the packaging side by side; `tools/` holds helpers of all of them.
- The builder only builds bitstreams. It publishes what it built for an outside commit only if that commit did not change the build scripts, because the
  content keys do not cover them (T239.1 D26). It cannot tell build scripts from the rest, so it compared all of `ci/` and `tools/`.
- Our lint demands a line in `ci/sims.txt` for every new bench, and a change of Gideon's sources needs its patch in `tools/patches/gideon`. So every outside
  gateware fix with a bench went red, whatever its author did: pull request #475 (see T340), then #500.

**Done at once (2026-12-24, Alex: "Yes"):** the builder leaves the bench lists and the Gideon patches out of the comparison (`Mirror.NOT_BUILD` in its
`pull/keys.py`). Any other difference is reported right after the approval, and nothing is built. That list is kept by hand; this spec makes it unnecessary.

## §2 Scenarios

| # | Scenario | Proof |
|---|---|---|
| S1 | An outside pull request with a gateware fix, its bench and its patch gets its bitstreams and a green run | the run of such a pull request |
| S2 | An outside pull request that changes a file of the build folder is told so after the approval and is not built | unit test of the builder |
| S3 | A build that reads a script outside the build folder is red | a check in lint |
| S4 | The move changes no content key: no bitstream is built again | the dispatcher's plan of the moving commit |

## §3 Decision

One folder for the bitstream build; the builder compares that folder and nothing else. Open: its name, and which helpers of `tools/` go with it
(`core_toml.py`, `vivado_lib.tcl` and others are read by the build and by other stages).

## §4 Not in it

Decided with Alex when the spec is refined.

## §5 Built

Nothing yet.
