# T278 — A MultiCore Vivado lane can be built on a rented Hetzner server instead of the builder: chosen by hand, published as the builder publishes it, and no server is left running

**Status:** IN WORK (since 2026-12-27; decided 2026-12-01: Alex answered Q1-Q9 and took D2-D9 over; D12 changes the scope).
**Repo:** TRX64U-MultiCore — CI (`.github/workflows/`, `ci/`), the builder repository `TREX/trx64mc-builder`; TRX64-Ultimate's Hetzner Vivado path as the reference:
its spec U27 (`docs/specs/U27-vivado-hetzner-switch.md`), branch `u27-hetzner` at 1ca6182, not on its `main` yet.
**Number:** T278 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-01 (translated): the TRX64U-FW session writes a spec beforehand so that TRX64-Ultimate's Hetzner Vivado path can also be used at MultiCore; how MultiCore scales he decides with the MultiCore session (D1). MultiCore made the frame.
**Author:** the TRX64U-FW session (drafts §1, §2, §3 proposal); decisions are Alex's, recorded quoted.
**Depends on:** T239.1 (D11 the builder's poll, D14 trust, D21 the environment `bitstreams`, D27 two heavy slots); T239.5 (the matrix; D25 the first red job ends
the run); T276 (P2 entry names once, P4 stale claims, P5 the fork slot); T239.2 not needed (Q1 b, Q2 c: the host stays on the builder); U27 on
TRX64-Ultimate's `main`.
**Milestone:** M3 (the `TODO.md` row T278).

Sources read for the numbers: MultiCore `integration` e52e977f4, builder `origin/main` c058906, TRX64-Ultimate `u27-hetzner` 45ee98e (1ca6182 changes docs and a comment only), the runs and releases named.

---

## §1 The problem

**Who.** Alex, who waits for a run's bitstreams and shares a room with the builder; the MultiCore pipeline, whose fetch jobs wait at the environment
`bitstreams`; TRX64-Ultimate and Kawari, which share the builder's slot 0. Alex for TRX64-Ultimate (U27 §1, 2026-12-01): *"wenn der Builder voll ist oder
ich ruhe brauche im Arbeitszimmer, dann Hetzner"* (when the builder is busy or the room needs quiet, Hetzner).

**What they try to do.** Get the gateware entries a push is missing, built and published, without the builder.

**What happens today.** The dispatcher writes `work-order.json` (`ci/order.py`). The builder polls every 5 minutes (builder `.gitea/workflows/pull.yml:7`),
checks trust (T239.1 D14), recomputes the keys with the trusted ref's key code, claims, and dispatches one `build.yml` job per lane: `host` (host, aux and the
reference core), `core:<id>`, `large:<id>` (builder `pull/order.py:82-89`). It publishes `bit-<entry>` (`pull/publish.py`) and approves `bitstreams`; the jobs
`host-bits`, `bits` and `collect` wait there (`matrix.yml:531`, `:601`, `:1043`).

- Capacity: `CI_HEAVY_SLOTS` 2 (builder `pull/config.py:77`). Slot 0 (`heavy.lock`) is shared with TRX64-Ultimate and Kawari (builder README, "Several
  sources"). A stopped build's claim held its slot up to 11 h (`pull/config.py:78`) until T276 P4.
- Size: a full package is 22 gateware entries in 20 lanes. Run 46647474121, artifact `entry-names`: `host`, `aux`, 6 `core-` (c64ref made by the host
  lane, 5 DFX cores), 14 `mono-` (one `large:` lane each); the 2 `imp-` entries come from TRX64-Ultimate's releases.
- Vivado per lane on the builder, 8 CPUs ("maximum of 8 CPUs" in every log below); the sum of the release's `*.steps.txt`:

| Entry (release in `Jondalar/trx64mc-builds`) | Vivado |
|---|---|
| host, one place/route pass (`bit-host-cb0938426e4e2688`) | 9:02 |
| host, three passes (`bit-host-2d6806d6f27e7a8b`) | 40:22 |
| DFX core null (`bit-core-null-8c1c2c91fed47a45`, `-3a927a1feef8d01b`) | 2:11, 2:05 |
| large cores of commit 4c1e03ba: c264 / c128 / snes / neogeo / amiga1200 | 6:02 / 8:17 / 8:31 / 10:22 / 23:09 |
| the 12 lanes of commit 4c1e03ba together | 2:22:14 |

- Worked example 1: run 46668041090 (4c1e03ba). Dispatcher done 14:34:20 UTC. The builder published its 13 entries between 15:20:36 (host) and 16:35:46.
- Worked example 2: run 46427070183 (PR #193, 14 core entries). Dispatcher done 13:22:28 UTC; entries published 13:35:48 to 15:25:38; the 14 `Bitstream`
  jobs left `bitstreams` at 15:25:45. A stopped NeoGeo claim held one of the two slots (T276 P4).

**Why it matters.** A dozen lanes cost a run about two hours of waiting. The builder is one machine in Alex's room. One lost slot halves it. Three repositories
take turns on slot 0.

**The reference: TRX64-Ultimate, U27 (2026-12-01).** One lane (`bits:c64_basic`), one server per repository, the Hetzner project `gh-trx64-ephemeral`
(shared with Kawari), the snapshot 460825305 (`vivado-env:2024.1` with the builder's image ID, 105 Vivado cache entries of TRX64-Ultimate, 9.88 GB,
EUR 0.14 a month; U20 §6 F-b).
- Run 46702376841, green end to end: the server taken again (made 17:10:58 UTC by run 46699901713), `hz_vivado` 17:24:39 to 18:04:44 (40 min), c64_basic
  Vivado 27:26 (sum of `c64_basic.steps.txt` in `fw-bit-c64u-3db636b51bf15e4f`; pass 1 failed placement, the fallback pass `AltSpreadLogic_high`
  placed and routed, `=== impl pass (AltSpreadLogic_high): WNS 0.050 ns` in its log), published in the builder's form, fetched by
  `bits`. The keeper deleted the server at 18:06:16, its minute 55: one started hour, EUR 0.1378.
- Parity, run 46684299220: e50aee6 built on the server against the builder's `fw-bit-c64u-35b133af40eab0e3`: WNS and LUT/FF/BRAM/DSP equal for all three
  designs; the configuration data equal except 8 bytes in c64_basic (USR_ACCESS timestamp and CRC) (U27 §7 table).
- Speed: Vivado on a CCX23 uses at most 4 CPUs although `vivado_build.sh:55` sets 8 threads (`c64_basic.vivado.log` of `fw-bit-c64u-3db636b51bf15e4f`,
  line 3597: "maximum of 4 CPUs"); the builder uses 8 (`fw-bit-c64u-35b133af40eab0e3`, line 3615). The same commit e50aee6: 56:23 on the CCX23, 37:16 on
  the builder (U27 §5). U20 §6 F-b: CCX23 1.5 times the builder's time, CCX33 (8 dedicated vCPU) 1.3 times.
- Start: a new server's runner is online 77 to 85 s after the create request (runs 46675690374, 46699901713); a server taken again, at once (46679526421).
- A failure seen: run 46699901713 was cut inside `place_design`. The "Server state" step of run 46702376841 shows why: `apt-daily-upgrade.timer` ran at
  17:17:05, `unattended-upgrade` ran, the runner service was started again at 17:21:20. The user data now switches both off (`user-data-runner.sh:47-55`).
- Cost of the first day: two servers, three started hours, EUR 0.4134 net (U27 §7). Prices per started hour, net, nbg1: CCX23 EUR 0.1378, CCX33
  EUR 0.2219 (U20 §6 F-b). GitHub-hosted jobs cost nothing here: both repositories are public.
- Tests: `ci/ephemeral/test_dryrun.sh`, 119 checks against simulated Hetzner, GitHub and clock (`--fake` worlds; U27 §4).

**What is different for MultiCore** (facts; the choices they raise are §3 "Open for Alex").
1. 20 lanes, not one. A lane is one Vivado run of 2 to 40 minutes on the builder (table above).
2. A DFX core lane is routed against its host's `static_routed.dcp` (`ci/bitstream_layers.sh:139`). That file is never published (builder
   `pull/publish.py:6`, `:63`). The builder starts a core lane only when the host entry is `DONE` in its own cache (`pull/poll.py:287-298`): a host built
   elsewhere leaves the builder unable to build that host's cores. T239.2 D1 (Alex, 2026-11-19) allows publishing the checkpoint; T239.2 is parked.
3. The builder publishes only names it computed with the trusted ref's key code (README "How a poll decides" 4; `key drift`). U27's publisher checks the
   entry against the commit's own `ci/keys.sh` (U27 §3 `hz_publish`).
4. The first red job cancels a MultiCore run (T239.5 D25; the `stop-*` jobs and the "first red job" steps of `matrix.yml`). U27's keeper runs with
   `always()` (U27 `pipeline.yml:104-108`); its behaviour under such a cancel is unproved.
5. `heavy_lock required` refuses a Vivado run under CI without its lock files (`ci/lib.sh:350-353`); `CI_HEAVY_LOCK` and `CI_HEAVY_SLOT_DIR` move them.
6. MultiCore's Vivado cache (`TRX_CACHE`, default `/cache/multicore`, `ci/bitstream_layers.sh:64`) is on the builder; the snapshot holds TRX64-Ultimate's.
7. The project's dedicated-vCPU limit is recorded as 8 in `.github/workflows/ephemeral-b.yml` (header) and U20 §6 F-b, to be confirmed in the Hetzner console. It is 16 since Alex had it raised (Alex, 2026-12-27).
   TRX64-Ultimate's CCX23 takes 4; U27 §5 plans Kawari's CCX23 for the other 4.
8. The same as TRX64-Ultimate: the Actions policy allows only a SHA-pinned list without `actions/create-github-app-token` (API, 2026-12-01: 9 patterns,
   `sha_pinning_required` true); `pipeline.yml:61` passes `secrets: inherit`, so U27's missing-secret failure (run 46673922522) cannot happen here; the
   builder takes a published entry as done (`pull/poll.py` `advance`) and leaves a published release as it is (`pull/publish.py:145-149`).

**Parts (MECE).**
- **P1 The switch.** Alex chooses where a run's missing entries are built, without editing a file, and every run says where.
- **P2 The server's life and cost.** Made or taken again, owned by one repository, deleted when idle at the end of a paid hour, also after a red or
  cancelled run; capacity of the Hetzner project.
- **P3 The build on the server is the builder's build.** Same image, options and result (parity); nothing on the server stops it; MultiCore's lock and cache.
- **P4 MultiCore's lane order.** The host before its DFX cores, the host's routed checkpoint where a core is routed; large cores without it.
- **P5 The hand-back.** Entries published in the builder's form; the waiting jobs take them; the builder neither rebuilds them nor blocks the run.
- **P6 Trust and secrets.** No fork code and no secret on a server; tokens short-lived; the names of what is published.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Proof (run, report line) | Where it runs |
|---|---|---|---|---|
| S1 | P1 | After the switch to `hetzner`, the next push's summary begins "Vivado: Hetzner", its builder work order holds none of the Hetzner entries, and the builder builds none of them; after the switch back, a run is as today. | The dispatcher summary and `work-order` artifact of both runs; the builder's poll log for each run id. | pipeline runs |
| S2 | P2 | A server made for run A is taken again by run B inside its paid hour (no create), and deleted at its minute 55 when idle, with its runner registration. | `hz_start` summary "Taken again"; keeper summary "… started hours … EUR …" and "No server of Jondalar/TRX64U-MultiCore is left". | two pipeline runs; dry run (mark, reuse, guards) |
| S3 | P2 | A run that holds a server goes red and is cancelled by T239.5 D25: the keeper still deletes the server at its mark. | A scratch-branch run with a lint failure on purpose; its keeper summary; `hcloud.sh list` with the repository's selector empty afterwards. | pipeline run |
| S4 | P2 | A MultiCore server and another repository's server run at the same time; no create is refused with `resource_limit_exceeded`. | The `hz_start` log of a MultiCore run while TRX64-Ultimate's server is up; the project's limit in the Hetzner console. | pipeline run, console |
| S5 | P3 | A commit the builder has published, rebuilt on the server, gives per lane the same key, WNS, LUT/FF/BRAM/DSP and configuration data after the sync word (any differing byte named, as c64_basic's 8). | The `hetzner-parity` table (`vivado_parity.py`) against the `bit-<entry>` releases. | one run with `parity.txt` |
| S6 | P3 | Nothing on the server stops a build: the longest MultiCore lane finishes. | `hz_vivado` "Server state": apt timers off, the runner service `NRestarts=0`, started once since boot. | pipeline run |
| S7 | P3 | MultiCore's lock and cache work on the server. | `hz_vivado` log: "heavy lock held: slot 0 of …"; the `TRX_CACHE` entry count at start and end. | pipeline run |
| S8 | P4 | A run that changes the host and DFX cores: each core built on the Hetzner path is routed against the host of that run. | `manifest.json` of each `bit-core-<id>-…` release: `host_key` = the run's host entry; `static_diff` and `pr_verify` reports pass. | pipeline run |
| S9 | P4 | A run that changes only large cores builds them with no host checkpoint anywhere. | The run's job list (no host lane on the server) and its `bit-mono-…` releases. | pipeline run |
| S10 | P5 | Entries built on the server are published in the builder's form; `host-bits`, `bits` and `collect` fetch them with `ci/fetch_bits.py` unchanged; the builder builds none of them. | The release assets (`bit-<entry>`, no `*.dcp`, `reports.tar.gz`, `SHA256SUMS`); the fetch jobs' logs; the builder's poll log. | pipeline run |
| S11 | P5 | An entry already published (by the builder or an earlier run) is left as it is. | Dry run against a fake GitHub API; a re-run's log "already published". | dry run, pipeline run |
| S12 | P6 | A fork's pull request never reaches a server: with `VIVADO_HOST=hetzner` it is built by the builder's fork slot (T276 P5) after Alex's approval; the job-started hook fails any job that is not a push or dispatch run of `pipeline.yml`. | Dry run (hook cases; the label rule's selftest in `tools/check_workflows.py`); a fork pull request's job list without `hz_*` jobs. | dry run, fork PR run |
| S13 | P6 | No token is printed; the server gets only a one-hour registration token; the App's tokens are minted per job. | Dry run "no token in any log"; the run logs. | dry run, pipeline run |

Kind of test: CI logic, so dry-run tests against simulated APIs and a simulated clock (U27's `--fake` worlds), plus real runs. No negative controls: nothing
here is a flash or persistence operation (T174 D5.4).

## §3 Decision

- **D1 (Alex, 2026-12-01, translated): the scope.** *"Write a spec beforehand, so that it can also be used at MultiCore … how MultiCore then scales is NOT
  for you to solve, I do that with the session directly."* This spec gives the problem, the reference path, what a repository needs to join and what differs
  for MultiCore. Alex answered MultiCore's questions on 2026-12-01, one at a time to the TRX64U-FW session
  (Q1-Q9 below, each answer under its question).

**Taken over from U27** (decided 2026-12-01 for TRX64-Ultimate and, by U27 D3, Kawari). For MultiCore Alex, 2026-12-01: *"Alle übernehmen"* ("take them
  all over"): D2-D9 apply.
- **D2 The switch, by hand** (U27 D1, Alex: *"Also am liebsten umschaltbar"*; *"von Hand ist ok, aber halt so dass ich Laie das finde und verstehe"*).
  Actions → "Vivado: Builder oder Hetzner" (`vivado-host.yml`) writes the repository variable `VIVADO_HOST`; unset is `builder`. Every run's summary says
  where Vivado runs and how to switch.
- **D3 A server's life** (U27 D2, Alex: *"die Runner bleiben 55 Minuten oben vor dem Abreißen, wenn ein neuer Lauf kommt und die 60-Minuten-Grenze
  überschritten wird, dann wieder bis 1h55m"*). A mark is creation + 55 min + k hours; runs inside the paid hour take the server again; it is deleted only
  idle at a mark (`vivado_server.py:61-72`). The keeper is a job of `pipeline.yml` beside the matrix (U27 D5); the hourly sweep (`vivado-sweep.yml`, runs
  from `main` only) and the server's power-off cap (360 min, U27 `matrix.yml:159`) are the net.
- **D4 A server belongs to one repository** (U27 D3, Alex: *"ein Server pro Repo"*). Label `repo=<owner>.<name>`; every take, teardown and sweep selects by
  it. MultiCore's repository holds 1-4 servers at a time (Q3).
- **D5 No pull request on a server** (U27 D4, from the code). `hz_*` jobs run only for `push` and `workflow_dispatch`; the runner has one random label and no
  default labels; the job-started hook refuses the rest (`user-data-runner.sh:66-83`). A fork's gateware stays with the builder's fork slot (T276 P5).
- **D6 The builder's release form** (U27 `hz_publish`, from the build). For MultiCore: `bit-<entry>` as `pull/publish.py` makes it (draft, every digest
  compared, `SHA256SUMS` last, no `*.dcp`, reports in one `reports.tar.gz`). The fetch side stays as it is.
- **D7 Parity before trust** (U27 D9, the TRX64U-FW session). Before a server's failure is taken for the design's, a known-good commit is built there and
  compared with the builder's release (`ci/ephemeral/vivado_parity.py`).
- **D8 Tokens** (U27 D7, from the build). `ci/ephemeral/apptoken.sh` mints the GitHub App's installation tokens (JWT signed by openssl, the key in a mode-600
  temporary file); `vivado_server.py` mints again after 45 min (`:61`). The server never sees a Hetzner or App token.
- **D9 Vivado's progress live in the step log** (U27 D8, Alex 2026-12-01): `ci/ephemeral/vivado_follow.py`.
- **D10 (Alex, 2026-12-21, translated), more Hetzner.** "We should also use the Hetzner runners more then. Because then it is quieter here at my
  place." The core repositories of the organisation trx64-mc (the forks, the repositories of T336 and T337) build their Vivado entries on Hetzner
  (`trx64.toml [vivado] host = "ephemeral"`, core-example's path); MultiCore's own lanes stay on the builder until this spec is built (Q7).
  The organisation needs, once, from Alex: the App `trx64-hetzner-vivado` installed on trx64-mc (all repositories), the secrets `HCLOUD_TOKEN`
  and `EPH_APP_KEY` and the variable `EPH_APP_ID` at the organisation, for all repositories.
- **D11 (Alex, 2026-12-21, translated: "2 yes"), the organisation has an App of its own.** Not TRX64-Ultimate's `trx64-hetzner-vivado` made public, but a
  new private App owned by trx64-mc, `trx64-mc-hetzner-vivado` (ID 6326929): no webhook, repository permissions Administration: write (runner
  registrations) and Metadata: read, installed on trx64-mc for all repositories. TRX64-Ultimate keeps its App. Set the same day: the organisation's
  variable `EPH_APP_ID` and secrets `EPH_APP_KEY` (the App's key) and `HCLOUD_TOKEN` (a token `trx64-mc` of the Hetzner project that holds the Vivado
  snapshot), all for every public repository (the free plan gives organisation secrets to public repositories only); the publisher App and the secrets
  `REGISTRY_APP_KEY`/`REGISTRY_SSH_KEY` from three selected repositories to all. atari800, apple2 and ddt_novic switched to `host = "ephemeral"`.

- **D12 (Alex, 2026-12-27, translated): MultiCore leaves the builder.** "No builder activity any more from now on. You are welcome to connect Hetzner as in the other repositories already,
  then the noise here is gone"; and on switching the builder off: "but only after you have rebuilt that cleanly". So: every MultiCore lane that is left (host, aux, diag, for both FPGA parts)
  can be built on Hetzner, by the same code as the core repositories (`ci/ephemeral/`, `host = "ephemeral"`), in the same Hetzner project and with the same snapshot; a run needs nothing from the
  builder, neither a build nor the release of an environment. It replaces Q1 b), Q2 and Q5 b): the cores have their own repositories, no partial bitstream is left (T284). The builder path stays
  in the code, chosen by the switch of D2.
- **D13 (the MultiCore session, 2026-12-27, from D12): the dev loop leaves it too.** `tools/dev.sh riscv` and `test` run on GitHub's own runners, started by a push to a scratch branch, the results
  fetched back to the same place; the builder and any other ssh host stay possible by an option. Free of cost, the repository is public.
- **D14 (the MultiCore session, 2026-12-27, after an independent review): the two secrets are the environment `hetzner`'s, not the repository's.** Every account with Write could print a repository
  secret from a branch of its own with a changed workflow. The environment takes deployments only from the branches `main`, `integration`, `release/*`, `hw/*` and the tags `v*`, without a reviewer;
  rulesets let only the administrator create, update or delete those refs. The dispatcher cannot see an environment's secrets, so the repository variable `HETZNER_READY=true` says that they are
  entered. A gateware change on any other branch is red at once with "push this as hw/<name>".
- **D15 (the MultiCore session, 2026-12-27, same review): no server without its keeper.** The keeper is a job of the matrix, started together with `hz_start`; a re-run of the failed jobs, which starts no
  keeper, is refused with "use Re-run all jobs".
- **D16 (the MultiCore session, 2026-12-27, same review): `tools/dev.sh` publishes no file by accident.** Changes of tracked files go; an untracked one goes only when it is named.

**What a repository needs to join** (from U27's files; MultiCore's form of each is part of the build).
1. The GitHub App `trx64-hetzner-vivado` installed on `Jondalar/TRX64U-MultiCore`: Administration: write (runner registrations), Variables: read and write
   (the switch). It already has Contents: write on `trx64mc-builds`. Secret `EPH_APP_KEY`, variable `EPH_APP_ID`, secret `HCLOUD_TOKEN` (of MultiCore's own project, Q5).
2. Workflows: `vivado-host.yml`, `vivado-sweep.yml`, the jobs `vivado_server` (the keeper, D15), `hz_start`, `hz_vivado`, `hz_publish` in `matrix.yml`.
3. The dispatcher reads `VIVADO_HOST` (`hetzner` only for push and dispatch); `ci/order.py` leaves the Hetzner entries out of the builder's work order. The
   builder approves `bitstreams` at once for an empty work order (`pull/poll.py:158-160`), so the fetch jobs need `hz_publish` before them.
4. The build on the server: `ci/child.sh vivado <lane>` in `vivado-env:2024.1` with `ci/vivado.env`'s options, as builder `pull/build.sh` runs it; lock files
   and `TRX_CACHE` on the server's disk (§1 items 5, 6).
5. The publisher of D6 (U27's `ci/publish_bits.py` knows one `c64u-<key>` entry only).
6. `tools/check_workflows.py` rule 6: MultiCore's tests the word `self-hosted` (`:112`); U27's names `hz_vivado` with its exact label expression and
   requires push or dispatch in its `if:` (U27 `tools/check_workflows.py:49-50`).
7. The snapshot's image is the one the builder's MultiCore row uses (`VIVADO_IMAGE` default `vivado-env:2024.1`, builder README); its cache is MultiCore's (Q8).
8. `ci/ephemeral/test_dryrun.sh` with the `--fake` worlds in `ci/lint.sh tree`.

**Asked Alex** (one at a time, by the TRX64U-FW session, 2026-12-01; his answer under each question).
- **Q1 Which MultiCore lanes may go to Hetzner?**
  a) every lane: the builder builds nothing of such a run; Q2 must be answered.
  b) only `large:<id>` (14 of 20): no host checkpoint leaves the builder; a run with a host change still waits for the builder.
  c) all lanes of a run on one side, by the switch: no run is split between builder and server.
  **Alex: b)** only the large cores (`large:<id>`) may go to Hetzner; the host and the DFX core lanes stay on the builder.
- **Q2 Where does a DFX core lane on Hetzner get its host's routed checkpoint?**
  a) the server builds the host lane first and keeps the checkpoint on its disk: it never leaves the server; the builder cannot build that host's cores.
  b) T239.2's published checkpoint (D1 allows it): T239.2 is unparked first; every place can fetch it.
  c) host and DFX core lanes stay on the builder: Q1 b.
  **c)**, by Q1 b: the question does not arise.
- **Q3 How many servers does MultiCore hold at a time, and how many lanes run in parallel?**
  a) one server, lanes one after another: the run's Vivado time is the sum of its lanes.
  b) several servers per run: the run takes about its longest lane; more vCPUs (Q5) and more started hours.
  c) one larger server with several lanes in parallel: one boot; Vivado's CPU use per lane on that type is not measured.
  **Alex (translated):** *"I'd like that optional. Nightlies simply worked through, cheap, however long it takes. When we build as now, in parallel. And
  then use the hour well. So not all in parallel, rather see how it develops and start runners as needed. For example 1-4 in parallel, but keep them busy
  for the full hour each."* So: the nightly run takes one server, its lanes one after another; a push or normal run takes 1-4 servers on demand, each
  filled with lanes for its whole paid hour, not one server per lane.
- **Q4 Which server type?**
  a) CCX23, 4 dedicated vCPU, EUR 0.1378 per started hour: Vivado at 4 CPUs, 1.5 times the builder's time (U20 F-b).
  b) CCX33, 8 dedicated vCPU, EUR 0.2219: 1.3 times the builder's time (U20 F-b).
  c) larger: not measured.
  **Alex: b)** CCX33.
- **Q5 Where do MultiCore's dedicated vCPUs come from, while the recorded limit of 8 is planned for TRX64-Ultimate's and Kawari's CCX23?**
  a) Hetzner raises the shared project's limit: one project, one snapshot, one token.
  b) a project of its own: its own limit, token and snapshot (storage EUR 0.0143 per GB and month, U20 §6 F-b).
  c) share the 8: a MultiCore create fails while the other two hold servers.
  **Alex: b)** a Hetzner project of MultiCore's own: its own limit (to be requested), token and snapshot.
- **Q6 Is there a cost ceiling?**
  a) none: every started hour is paid; keeper, sweep and power-off cap are the net.
  b) a monthly ceiling checked before a create: above it the run builds on the builder or fails.
  **Alex: a)** none; the keeper at minute 55, the hourly sweep and the power-off cap are the net.
- **Q7 Does the builder stay primary for MultiCore?**
  a) builder by default, Hetzner by the switch (as TRX64-Ultimate, D2).
  b) Hetzner by default, the builder by the switch.
  c) Hetzner only for MultiCore: the builder keeps TRX64-Ultimate, Kawari and the fork slot (D5).
  **Alex: a)** the builder by default, Hetzner by the switch.
- **Q8 Which Vivado cache does a new MultiCore server start with?**
  a) the shared snapshot as it is: MultiCore's IP and out-of-context checkpoints are built cold on every new server.
  b) a snapshot with MultiCore's cache entries: warm from the first lane; a snapshot to refresh by hand (`ci/ephemeral/snapshot.sh`) and to pay per GB.
  **Alex: b)** the snapshot carries MultiCore's Vivado cache from the builder; refreshed by hand with `snapshot.sh`.
- **Q9 Which key code names what a server publishes?**
  a) the commit's own `ci/keys.sh` (as U27): no trusted-ref step on the Hetzner path.
  b) the trusted ref's key code, as the builder does: a commit that changes key code cannot publish a wrongly named entry into the shared builds repository.
  **Alex: b)** the trusted ref's key code, as the builder does.

## §4 Out

- (D12 took the host lane in; no DFX core lane is left, T284.)
- A Vivado cache of MultiCore's own in the snapshot (Q8 b): D12 says the same snapshot as the core repositories, so the first build is cold for MultiCore's IP.
- A cost ceiling (Q6 a).

## §5 Decisions taken while building

**D13, the dev loop on GitHub (built 2026-12-27; the decisions here are the session's).**
- `tools/dev.sh build|test|riscv|update|integrate` makes one commit of the working tree (a copy of the index, `git write-tree`, `git commit-tree`; index and branch of the caller stay
  as they are) on top of the merge base with integration, so the parent is the base of "changed" and no unpushed commit of the caller is published. The file `.dev-run` in that commit holds
  the mode and its options (`ci/dev_run.sh env` takes known names and plain values only). The push to `dev/<branch>` runs `.githooks/pre-push` as every push does.
- D16: the commit takes `git add -u` on the copy of the index (changes of tracked files, and what the caller staged). An untracked file that no ignore rule names is listed and stops the run; `--add PATH`
  takes one file or folder, `--untracked` all, both list what goes. `tools/dev.sh` runs `tools/check_public_tree.py --rev` on the commit itself and refuses to push without that check or without the
  pre-push hook. Test: `tools/test_dev_sh.py` (a throw-away repository, a stand-in for `gh`), in `ci/lint.sh`.
- `.github/workflows/dev.yml` runs `ci/dev_run.sh` in the matrix's build image: `ci/trxapps.sh`, `ci/apptests.sh`, `ci/render.sh`, and for `update` `ci/fetch_bits.sh` and the children `collect`, `package`, `update`.
  `pipeline.yml`, `public-tree.yml` and `ci-images.yml` leave `dev/**` out, so nothing else starts and the builder, which reads the runs of `pipeline.yml` only, sees nothing.
- `tools/dev.sh` follows the run, prints its red lines, takes the artifact `dev` home, deletes the ref (with a lease: not when a newer run has moved it) and all but the newest cache of it.
- `update` is new: the installer and both `.txu` with the published bitstreams of the tree's keys, and the installer's builds for the emulator (`tests/updater/mk_t53_pkgs.sh` with its fixture, and the
  real parts as `both.cfw` and `50t.cfw`). It needs every gateware entry of the tree published; a missing one is red with its name. It makes no `.cor` of diag (its matrix lane does).
- Limits: the version string shows the scratch commit, not the caller's; GitHub restores no cache of `integration` for a `dev/` ref (the tests take integration's test cache from its artifact, T300 D1),
  so the first run of a branch compiles everything. `DEV_HOST=<ssh host>` keeps the ssh way for every mode but `update`.
- Measured on 2026-12-27, each cold, wall clock on the Mac: `riscv` 6:52 (run 52095259487), `DEV_SUITES=hostapp` `test` 14:37 (run 52096099122, "apptests ok (tier fast) in 764s"),
  `update` 10:18 (run 52097692460, all 7 published entries fetched, "bundle PASS"). Not run: `build`, `emu` and `integrate` by this way, the red path, Ctrl-C, a warm second run.

**D12, the bitstreams on Hetzner (built 2026-12-27; no real run yet: it needs the App's installation, the environment `hetzner` with its two secrets, and `HETZNER_READY`). The decisions marked (s) are the session's.**
- **The switch** (`ci/order.py`, `VIVADO_HOST`): unset or `hetzner` = Hetzner, `builder` = as before (D12 reverses Q7 a). `vivado-host.yml` ("Vivado: Hetzner or builder") writes it. With Hetzner
  the work order is empty and `host_missing`, `bits_missing`, `collect_missing` are false, so no job names the environment `bitstreams` (`cor.yml` gets it by the input `builder`).
- **Nothing missing:** no server, no secret read, no job names the environment `hetzner`, on any branch; the run is green. **Something missing** (an entry, an import or the parity build): the dispatcher is
  red at once with the entries' names when the ref is not one of the environment's (`HZ_REFS` in `ci/order.py`: "push this as hw/<name>"), then when `HETZNER_READY` is not `true` (what to enter and where).
- **D14 in the workflows:** `environment: hetzner` stands in `hz_start`, `hz_publish`, `vivado_server`, `vivado-sweep.yml` and `vivado-host.yml` only, each with a condition that is false before
  `HETZNER_READY`: a job that names an environment that does not exist would create it without the branch policy. `tools/check_workflows.py` rule 8 keeps both, the two secrets and that condition.
  Rulesets on 2026-12-27: `main` and `integration` (creation, update, deletion) and every tag were covered, `release/**` and `hw/**` were not.
- **Jobs in `matrix.yml`:** `hz_start` (one CCX33 per run, taken again or made), `hz_vivado` (`ci/ephemeral/vivado_build.sh`: `ci/child.sh vivado <lane>` in the snapshot's image, the lanes one after
  another, a red lane does not stop the next), `hz_publish` (`ci/publish_bits.py`). (s) `hz_publish` runs with `always()`: a finished lane is published even when a later one or another job is red, so the
  next run builds only the rest. (s) `hz_vivado` holds no token that can cancel a run (D8); the job `stop-hz-vivado` does T239.5 D25 for it.
- **Publication** into `bit-<entry>` of the builds repository by the App `trx64-hetzner-vivado` (`EPH_APP_ID` in `ci/pkg.env`), not into this repository: its ruleset lets only the administrator make tags,
  which every release needs. `ci/fetch_bits.py` is unchanged. (s) The imports (`imp-trx64u-*`, `imp-trx64uk-*`) are fetched from the release their pin names and published by the same job, without a server.
- **Trusted key code (Q9 b):** `ci/trusted_keys.sh` computes the names with the key code of `integration` (or the repository variable `KEYCODE_REF`). (s) The dispatcher does it before the server is made, so a
  difference costs three minutes, not an hour of Vivado; the publisher takes only names of the dispatcher's list. The imports are named by the commit's own `ci/imports.py`: their pin fixes the SHA-256.
- **Fork pull requests:** no build and no approval with Hetzner; the summary says that the maintainer has to push the commit to a branch here. (s) The jobs that fetch a missing bitstream are red then. The
  builder's fork slot (D5, T276 P5) serves only with `VIVADO_HOST=builder`.
- **The keeper** (D15) is the job `vivado_server` of `matrix.yml` with the needs and conditions of `hz_start`, so its 340 min count from the server's creation, not from the run's start: `hz_start` 25 min,
  `hz_vivado` 240 min and one paid hour fit. When its time is up it deletes what is idle at once. No job needs it. It keeps its run "in progress" to minute 55, and `ci/promote.py` waits for the integration
  run before main takes its package over: (s) `promote.py` counts a run as finished when the matrix's result job is. The base of a push and the test cache still take completed runs only.
- (s) The hand-over of D3 stays: a keeper that ends for a waiting newer run of its ref leaves the step "A server is left" green, the newer run's dispatcher reads it (`vivado_server.py left`, output `hz_left`,
  early, so also when the dispatcher turns red later) and starts a keeper of its own. That is the one case in which a run with nothing missing names the environment, on a ref that may.
- **A second attempt** (D15): "Re-run failed jobs" does not start a keeper that ended well. `hz_start` (`vivado_server.py guard`) refuses then, before it reads a secret; `hz_vivado` runs only with a label
  of its own attempt, else `stop-hz-vivado` ends the run; both say "use Re-run all jobs". A re-run of `hz_publish` alone works.
- **An API error of one entry** in `ci/publish_bits.py`, or an import that could not be packed, does not stop the entries after it; the job is red in the end with the names.
- (s) A server is taken again only up to its age of 120 min (`EPH_TAKE_MINUTES` 195 less the script's margin of 75): every lane cold may take up to 240 min and the power-off cap is 360.
- (s) The host lane builds host and aux together also when one of them is published; only the missing one is published.
- `tools/check_workflows.py` rule 6 now asks for a GitHub-hosted image on every job but `hz_vivado`, with its exact label expression and the event guard. The copied files name their source.
- `ci/ephemeral/test_dryrun.sh` runs in `ci/lint.sh tree`; the lint image has no jq, so there its shell part (tokens, user data, create) is left out and only a run by hand has it.
- The parity run (D7): a branch `hw/<name>` with `ci/ephemeral/parity.txt`, one line `<full commit> <published entry>`; `1e7e933cd6afa5efa858858378562158183a35f7 host-d579cbe162d0e20b` is the host's. It takes a
  server also when nothing is missing, publishes nothing, and its table is in the job's summary. The file is never merged.

- (s) The keeper job is `continue-on-error`: an outage of Hetzner's API must not turn a green run red, which main and a tag would then refuse to take over.
- Measured without a run, in the build image on this tree with the real builds repository and no secret (2026-12-27): "work order: 0 of 5 needed entries are missing: none", "missing: nothing, no Vivado in
  this run", exit 0, `hz_server=false`, `hz_publish=false`. `ci/trusted_keys.sh` with the key code of `integration` gives host, aux and diag the same names; it does not know the two XC7A100T entries, so
  until the 0.4.0 branch is merged a run of that branch that misses one of those two ends red with that reason (`KEYCODE_REF` is the way out).

| # | State on 2026-12-27 |
|---|---|
| S1 | The switch: `ci/test_order.py` (Hetzner: empty work order, nobody waits; `builder`: as before). Open: real run after the secrets. |
| S2 | `ci/ephemeral/test_dryrun.sh`: lease and reuse, minute 55, 115. Open: two real runs. |
| S3 | Dry run: a server whose run is over is adopted and deleted, the sweep takes an orphan (the sweep runs only once `vivado-sweep.yml` is on `main`); a keeper whose time is up, a second attempt without a keeper. Open: a real red run (whether the keeper's `always()` outlives the cancel of T239.5 D25). |
| S4 | The project's limit is 16 dedicated vCPU (Alex, 2026-12-27), a CCX33 needs 8: two servers fit side by side. Open: two at the same time in a real run. |
| S5 | `vivado_parity.py` on made-up entries (dry run). Open: the real parity run. |
| S6 | Dry run: the user data switches package upgrades and service restarts off. Open: the real run's step "Server state". |
| S7 | Open: the real run's log ("heavy lock held: slot 0 of 1", the count of `TRX_CACHE` entries before and after each lane). |
| S8 | Does not apply any more: no DFX core lane and no host checkpoint since T284. |
| S9 | `ci/test_order.py`: only the missing lanes are in `hz_lanes`. Open: real run. |
| S10 | `ci/test_publish_bits.py`: a host, an aux, a 100T core and an import published to a fake repository and restored by `ci/fetch_bits.py` unchanged. Open: real run. |
| S11 | `ci/test_publish_bits.py`: a published release stays as it is; an API error of one entry leaves the others published. |
| S12 | `ci/test_order.py` (a fork's pull request: nothing built), the hook cases of the dry run, the label rule's and rule 8's self-test in `tools/check_workflows.py`, the refs of the environment in `ci/test_order.py` (D14). Open: a real fork run. |
| S13 | Dry run: no Hetzner token, no App token, no root password in any log; the registration token only in its file and its mask line. Open: the real logs. |

## Found in use, open (2027-01-01)

- **A re-run does not take over the server of its own earlier attempt.** `cmd_keep` (`ci/ephemeral/vivado_server.py`) counts a server as its own when the run number is the same, `closer.close` compares the whole lease with the attempt and refuses ("now held by <run>-1").
  The server then stays until somebody deletes it or the run ends, and the sweep leaves it alone because the run is live. Seen in trx64-mc/c264, run 53180337300: 199 minutes, EUR 0.55; the run shows "cancelled" although its build jobs passed.
  Repair: a server with the same run and an older attempt is adopted (lease set to this attempt), as one of a finished run is; a unit for it. The core repositories hold copies of the file.
