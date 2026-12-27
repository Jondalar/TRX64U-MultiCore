# T342 — MultiCore Developer Platform

**Status:** PROPOSED (2026-12-21, Alex). Architecture brief for review. Implementation requires explicit approval.
**Repo:** TRX64U-MultiCore (contract and acceptance), trx64-mc/sdk-foundation (products), trx64-mc/core-example (consumer), trx64-mc/registry (distribution).
**Number:** T342 in [TODO](../../TODO.md). The six specifications below are work packages of this epic.
**Origin:** Alex, “Golden Path, not Golden Cage.” Related work [#458](https://github.com/Jondalar/TRX64U-MultiCore/issues/458).
**Depends on:** T284 LargeCore, T334 block inventory, T335 SDK releases, T341 harness, T239.4 Registry. Milestone proposed for 0.3.7 planning, no release commitment.

## §1 The problem

Static baseline on 2026-12-21. Recheck paths and versions before implementing.

- P1. CoreExample ab7db40 copies the example via tools/new_core.py. ci/lint.sh rejects byte copies of blocks. tools/build_core.sh stages Foundation sources. A developer cannot simply own those sources and keep the supplied checks.
- P2. Foundation 082106a publishes SDK, tools and hardware tables together via tools/sdk_pack.sh and pushes pins into CoreExample. The example's tools/harness.py fetches Foundation separately. A release, a build and an update have become entangled.
- P3. MultiCore d58e7b5fa already boots a full image by IPROG. The host needs a compatible artifact. Its ability to start a core does not establish that the core uses any particular HDL source.
- P4. CoreExample already has local and rented Vivado builds. Registry c40d298 already verifies signed submissions. Requiring a fork or a TREX-operated builder would add unnecessary dependencies.
- P5. Existing repositories contain edits, overrides and multiple cores. Recreating them from a current template risks losing work.

## Update 2026-12-27: scripts and pipeline come from the CLI again

**Alex, 2026-12-27** (translated): "all repositories shall work with the CLI tool"; asked whether the CLI may update scripts and pipeline again, against the decision of 2026-12-21: "Yes".

- The CLI offers three more components, each with its own version: `repo/tools`, `repo/pipeline` and `repo/stage` (the scripts that are in the bitstream key, never part of another update). The files stay in
  the repository and belong to its author; nothing is updated unasked; own lines survive a three-way merge, and a conflict writes nothing.
- An existing repository: `trx64mc-cli adopt`, then `trx64mc-cli update repo/tools repo/pipeline`; for the XC7A100T then `parts = ["t50", "t100"]` in `core.toml`, in a commit of its own.
- Decided by the MultiCore session: the releases travel inside the CLI (no download); an update deletes a dropped file that nobody changed; `init` takes the same components.
- Pilot: c264, its 50T key and stage unchanged. Checked on copies: vc20, pet, c128, c64scpu, amiga, cpc, nintendo, sinclair. By hand: neogeo, gameboy, msx, atari800, apple2, ddt_novic.

## §2 Scenarios and release evidence

| ID | Solves | End-to-end acceptance | Proof |
|---|---|---|---|
| E1 | P1 | Install the CLI outside any checkout, generate a Standard project, change HDL and CI, build without CoreExample. | 01 S1–S5, 05 S1–S3, clean Linux runner |
| E2 | P2 | Commit a 6502 optimisation, take a compatible CPU fix, defer the SDK, then apply an SDK update with a required service change. Rebuild offline. | 02 S1–S6, 03 S1–S6, 04 S1–S6, isolated fixture and builder |
| E3 | P3 | Package a full bitstream and app, verify the container, start it on the target and observe the app. | 05 S4 and S8, checker and board |
| E4 | P4 | The same project can release independently, then opt into the existing trusted publication process. | 05 S5–S7, 06 S1–S7, simulated APIs and approved trial |
| E5 | P5 | Adopt an old multi-core checkout without changing its local edits or unrelated core. | 04 S7–S8, disposable Git worktree |

## §3 Decisions and delivery order

The earlier T342 vendor-branch draft is withdrawn. This revision replaces [T334](done/T334-gateware-blocks-core-generator.md) D9–D10. Keep developer ownership, selectable components and a guided starter. Drop mandatory upstream-default, SDK copies in Git, template ancestry and centrally managed fork paths. Managed updates start from a clean Git checkout. Use git merge-file for text and Git for manual recovery of tracked paths. Preview added paths separately. No automatic commits or custom transaction engine. Building and initial generation remain independent of this precondition. The new proposal uses immutable source references for optional merges. If the original disappears, building remains possible but automatic merging requires a verified archive.

| Product | Authoritative source and release | Developer owns |
|---|---|---|
| Gateware Kit | Foundation catalog and immutable source snapshots | Imported HDL and wiring |
| App SDK | Foundation SDK releases and matching test assets | Exact pin, app and extensions |
| Tooling | Foundation Python distribution trx64mc-cli and versioned templates | Copied scripts, tests and workflows |
| Contracts | MultiCore reader and layout, published machine-readable descriptions in Foundation | Choice of implementation |
| CoreExample | Standalone demonstration built through the public path | Its own repository and releases |
| Registry | Existing Registry checks, trust files and index | Release hosting and signed submissions |

Keep one Foundation repository. Release kit, SDK and tools independently. No coordinated version bump. Keep current SDK packaging helpers usable while extracting tooling only when needed. A CLI upgrade never edits projects. The Rust trx64-cli name stays untouched.

**Implementation sequence for Claude after approval.** Read local contribution rules in each repository, coordinate #458 and confirm the current SDK and Registry baselines. Start each slice with its scenario fixtures. The commands and schemas in these specs are proposed public interfaces, not existing commands.

1. [02 Gateware Kit](T342-02-gateware.md) and [03 App SDK](T342-03-sdk.md) define catalog and compatibility fixtures. Publish test artifacts locally first.
2. [04 Updates](T342-04-updates.md) defines shared state and safe file operations. Implement initial import and verified restore before [01 Bootstrap](T342-01-bootstrap.md). Then finish update and adoption using the same operations.
3. [05 Build and CI](T342-05-cicd.md) proves a generated project on Linux, then the optional runners. Keep the existing paths operational during migration.
4. [06 Registry](T342-06-registry.md) wraps existing registration and publication. Exercise against fixtures before any live submission.
5. Pilot adoption with a disposable CoreExample copy. Compare clean generation with the adopted project's observable outputs. Only after parity and owner approval retire pin pushes, upstream checks and remote staging for migrated consumers. Offer opt-in migration to Atari800, Apple2, ddt_novic, Amiga, GameBoy and MSX. Never push into consumer repositories automatically.

**Test convention.** Each child names a proposed Python unittest module in Foundation under tests/platform/ unless stated otherwise. Run from Foundation with python3 -m unittest discover -s tests/platform -p 'test_*.py'. Name tests test_s01_… etc. Use temporary Git repositories, a local artifact store, fake GitHub/Hetzner adapters and synthetic licensed fixtures. No production credentials, paid resources or proprietary ROMs in routine tests. Record repo SHA, dependency pins, command, exit result and evidence per scenario. Mark missing builder, board or service evidence pending. A mock cannot close a hardware test. Follow independent review and maintainer gates before pushing, Vivado runs or releases.

## §4 Out of scope

FPGA-only boot, host or flash redesign, new Registry policy, general package solver, centrally operated developer builders, compulsory migration and changes to MultiCore's internal foundation_sync.py. No implementation permission is conveyed by this document.

## §5 Decisions while building

Open for reviewed implementation findings. Record scenario, evidence, decision and affected compatibility range here.
