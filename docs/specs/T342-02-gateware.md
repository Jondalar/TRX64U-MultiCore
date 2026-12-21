# T342.02 — Import editable gateware and retain optional update history

**Status:** PROPOSED (2026-12-21, Alex). Part of [T342](T342-developer-platform.md). See the epic for dependencies, delivery order and test conventions.
**Repo:** Foundation.

## §1 The problem

- P1. Developers need to find usable components and understand interfaces and licences before import.
- P2. Staging and overrides make local optimisation and later removal harder than ordinary source editing.
- P3. Platform services can have multiple implementations.

## §2 Scenarios

Foundation test_gateware.py with a reduced catalog based on blocks/cpus/cpu-6502-skibo/block.toml and a synthetic second provider.

| ID | Solves | Action and observable result |
|---|---|---|
| S1 | P1 | List CPU providers and inspect cpus/cpu-6502-skibo. Show cpu:6502, clock:enable, target coverage, source and the actual licence notice before writing. |
| S2 | P2 | Import into rtl/cpu. Edit cpu6502.v, remove the download cache and run the project's HDL bench. The compiler reads the edited file. No override or Foundation download occurs. |
| S3 | P2 | Detach the CPU, then run outdated and the same bench. Source, notices and build list are unchanged. No CPU update is offered. |
| S4 | P2 | Remove a locally edited component with a shared dependency. Preview lists consumers and edits. Unresolved users block removal. After rewiring, retain shared files and require explicit handling of edits. |
| S5 | P3 | Offer two clock providers. Without a choice report ambiguity. Bind a project-local implementation and run the interface bench. No TREX clock block is added. |
| S6 | P1 | Validate a catalog with a missing notice, escaping path, duplicate destination or cyclic dependency. Report the offending component and path or cycle before import. |

## §3 Decision

Extend Foundation's existing blocks/INDEX.md and block.toml inventory. Use group/name as stable identity. Publish a machine-readable index per immutable kit release. Record source commit and SHA-256, files, licence and licence_files, origin, provides, needs, target support, port/interface documentation, clocks, resets and integration examples. Mark unverified targets explicitly. Reference machines are examples, never implicit dependencies.

~~~sh
trx64mc-cli list
trx64mc-cli show cpus/cpu-6502-skibo
trx64mc-cli add cpus/cpu-6502-skibo --path rtl/cpu
trx64mc-cli detach cpus/cpu-6502-skibo
trx64mc-cli remove cpus/cpu-6502-skibo --dry-run
~~~

Resolve declared requirements within the selected snapshot and local bindings. Show all transitive additions. Ask on ambiguity and stop in unattended mode unless explicitly bound. Validate destination containment including symlinks. Import ordinary tracked sources and notices. Write explicit local source references for supported project formats. For custom build systems report integration steps and request confirmation before claiming readiness. The compiler never reads the update catalog.

Use 04 for history and updates. Removing source checks references, previews exact deletions and preserves unrelated files. Detaching removes only update tracking. Preserve legally required attribution after either operation for retained code. An arbitrary external HDL tree may be integrated by hand without registration. No common TREX HDL block is compulsory.

## §4 Out of scope

Universal HDL wiring, timing guarantees for arbitrary compositions and generic third-party repository synchronisation.

## §5 Decisions while building

2026-12-21, Codex. Partial implementation in [Foundation #7](https://github.com/trx64-mc/sdk-foundation/pull/7), commit `5434d41` on F0 base `42a9bbb`. Ran `python3.12 -m unittest discover -s tests/platform` in the package worktree, exit 0 (30 tests including framework). GitHub platform job passed. The same command on the combined diffs of 5434d41, 3ae7e9c and e9cfcee passed 40 tests, exit 0. Local wheel build included all seven delivery templates. No acceptance claim for pending scenarios.

- S1. Generated kit-0.1.0 locally from the 100 Foundation block manifests and read the Skibo declaration. The CLI fixture verifies provider lookup and notice inclusion. Target-specific interface documentation remains open.
- S2. Dry-run verified mapped destinations and no writes. Real import and build-list integration await 04 apply_import and 01.
- S3. Removed tracking of an edited synthetic module and compiled it locally with iverilog. Repeating outdated awaits 04.
- S4. Refused edited files and a root provider with a consumer in another scope. Removed a pristine file after explicit confirmation. Unknown versions require manual reference review.
- S5. Tested ambiguous, bound and local providers. Physical interface bench pending.
- S6. Tested duplicate files, cycles and missing notices. F0 covers path containment.
- Independent review of 7d54671 found a missed shared consumer. Fixed in 5434d41 with a multi-scope regression.
