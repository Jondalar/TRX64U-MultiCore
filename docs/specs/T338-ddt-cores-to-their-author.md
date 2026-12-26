# T338 — DDT's two cores are built by their author in his repositories; MultiCore and trx64-mc no longer carry them

**Status:** PROPOSED (2026-12-21).
**Repo:** DDT's repositories `0x444454/look_ma_no_vic` (DDT Look Ma, No VIC) and `0x444454/mandelbrUlt` (the Mandelbrot demo) by pull request;
`trx64-mc/ddt_novic` (archived afterwards); TRX64U-MultiCore (`cores/ddt_mandel` leaves the tree); the registry (the entries' source repository).
**Number:** T338.
**Origin:** Alex, 2026-12-21 (translated): "for the two ddt please write in the issue that we submit a PR to his repos and he builds them
himself at his place, then we are rid of them." "OK, write the specs, all of it 0.3.7 too."
**Depends on:** T329 (ddt_novic as a core-example repository), T321 (fork kit: an author releases and registers without Alex).
**Milestone:** M3. Release label 0.3.7.

---

## §1 The problem

Two demo cores by DDT (GitHub `0x444454`) are built by us:
- `ddt_novic` (Look Ma, No VIC): a core-example repository `trx64-mc/ddt_novic` since T329, in the registry from there (0.2.1).
- `ddt_mandel` (Mandelbrot, 20 engines): in MultiCore, `cores/ddt_mandel`, `app = "none"`, `delivery = "cfw"`; no lane, its `.cor` job runs
  only when its files change. `ddt_novic` carries copies of five of its files (`cores/ddt_mandel/trx`, T329 D3).

DDT keeps the sources of both demos in his own repositories (`look_ma_no_vic`, `mandelbrUlt`) and already runs a MultiCore core of his own made
from core-example (`0x444454/cbm2-trx64u`).

The parts:
- **P1** Each demo's MultiCore port goes to DDT's repository as a pull request, in the form core-example gives it.
- **P2** DDT builds, releases and registers them himself.
- **P3** We stop carrying them: `trx64-mc/ddt_novic` archived, `cores/ddt_mandel` out of MultiCore, the registry entries point to his repositories.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | A pull request to `0x444454/look_ma_no_vic` holds the port of `trx64-mc/ddt_novic` (core-example tree, its `PROVENANCE.md`), its pipeline green on our side before it is opened. | the pull request and its last run in trx64-mc | GitHub |
| S2 | P1 | A pull request to `0x444454/mandelbrUlt` holds `ddt_mandel` as a core-example tree (made with `tools/new_core.py` from `cores/ddt_mandel`), built flat once (WNS >= 0) and green in a trx64-mc scratch repository before it is opened. | the pull request, `wns.txt` | GitHub, builder |
| S3 | P2 | DDT merged both; his tag publishes the registry entry from his repository. | the registry index | registry CI (DDT) |
| S4 | P3 | `trx64-mc/ddt_novic` is archived; MultiCore holds no `cores/ddt_mandel` (lint, plan, package green); the package carries no `ddt_mandel.cor`. | the branch's run, package listing | MultiCore CI |

## §3 Decision

- **D1 (Alex, 2026-12-21).** Quote above: a pull request to each of his repositories, he builds them, then we drop them.
- **D2 (coordinator).** The pull requests say what he gets and that he owns the builds from then on.

Open, for DDT in the pull request: where the port goes in his repository (a folder of its own beside his demo sources, or a branch).

## §4 Out

- Building or releasing for him after the merge (D1).
- S3 depends on DDT; until he merges, the registry keeps the current entries and S4 waits.

## §5 Decisions taken while building

(empty)

**2026-12-26:** nothing started in his two repositories (last commits in September), both demos are still ours in the registry; his CBM-II core he registered himself (0.2.0, 12-24). Alex (translated): "The demos do not change, I close #471 now, and when he starts on it he should get in touch."
