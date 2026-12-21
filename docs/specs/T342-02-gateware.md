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

Pending implementation review. Record evidence against the scenario IDs above.
