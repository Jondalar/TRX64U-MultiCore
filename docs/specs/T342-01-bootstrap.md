# T342.01 — Create an independent core with trx64mc-cli

**Status:** PROPOSED (2026-12-21, Alex). Part of [T342](T342-developer-platform.md). See the epic for dependencies, delivery order and test conventions.
**Repo:** Foundation and CoreExample.

## §1 The problem

- P1. A developer needs a working starting point without forking CoreExample.
- P2. Humans and coding agents need the same reproducible choices and actionable diagnostics.
- P3. A reference project must expose broken public tooling without becoming an upstream dependency.

## §2 Scenarios

Foundation test_bootstrap.py, temporary directories and a locally built wheel. Use 05 for the real build.

| ID | Solves | Action and observable result |
|---|---|---|
| S1 | P1 | Install the wheel with pipx in isolation. Deny access to CoreExample. Run init with Standard and CI disabled. A source tree, app, tests, local scripts and pins exist. No remote, vendor branch or workflow is created. |
| S2 | P1 | Choose Custom, select a CPU and supply a local provider. Only selected components and declared requirements are imported. Missing wiring is listed before build. |
| S3 | P2 | Replay saved answers with identical release inputs into a second empty directory. Compare generated relative paths and file hashes excluding Git metadata and caches. They match. |
| S4 | P2 | Cancel before confirmation, target an occupied path, or supply an invalid ID in batch mode. No existing file changes and no account or repository is created. JSON identifies the field or path. |
| S5 | P3 | Generate Standard in an isolated CI job, run its tests, then run CoreExample through the same public commands with locally modified scripts. Neither reads the other's checkout. |

## §3 Decision

Ship the Python entry point trx64mc-cli from Foundation. Support installation from a wheel with pipx. Public package publication requires the release owner's approval. Start with these commands.

~~~sh
trx64mc-cli init
trx64mc-cli init --answers answers.toml --non-interactive
trx64mc-cli doctor --json
~~~

Prompt for core ID, display name, supported board/part, Standard or Custom, components, app choice, CI and Git initialisation. Reuse existing ID and target validators. Standard provides a minimal working full design with a visible app and a test. Default to local builds, paid services off, publication off. Custom can start with externally supplied HDL and app. Never promise that arbitrary chip selection connects signals automatically.

Use a versioned answers TOML with schema=1, id, name, target, profile, components (array of catalog IDs), app, ci, git and exact kit, sdk (when used) and tools versions. Save resolved choices without credentials. Answers replay creation only. Later edits use project files and 04. Show a plan, validate collisions, stage before writing and create Git only if selected. No automatic commit or push. Document that managed updates require a clean Git checkout with an initial developer commit. Building works before that commit.

Retain trx64.toml for project settings, existing per-core descriptors for build inputs and sdk.pin where applicable. Add only the source provenance in 04. Include a short README, local commands, troubleshooting, optional Registry instructions and agent guidance. doctor checks tools, caches, unresolved requirements and paths without provisioning. JSON output uses schema, status, checks and next_steps. Exit 0 for success or notices, 1 for failed checks, 2 for invalid input. Prompts stay off stdout in JSON mode.

CoreExample is a standalone playground. Use the public CLI and add its demo logic as normal developer changes. No template generation from its main branch, no upstream fetch or path ownership rule in generated projects.

## §4 Out of scope

Automatic machine porting, forced GitHub hosting and bootstrap through CoreExample.

## §5 Decisions while building

Pending implementation review. Record evidence against the scenario IDs above.

2026-12-21, Claude. Foundation #13 merged (`c25c948`), the 01 side of the staged build is `bc678a7` in #15.

- S1-S4: `python3 -m unittest discover -s tests/platform`, 158 tests OK on Python 3.13 and 3.11 (S1 runs on 3.11 and in the CI).
- S5, generated half: the CI job `standard-from-checkout`, and a real build on Linux: Standard `mycore` from the kit of `ac979bc`, SDK 0.7.3,
  `restore`, lint and four project tests, then `bash tools/build.sh` with Vivado 2024.1, exit 0: WNS 0.225 ns, WHS 0.052 ns, 29477 of 29477
  nets routed, 13241 LUTs, 26.5 block RAM tiles; `mycore.cor` 3188111 bytes, `tools/check_cor.sh` exit 0. The C++ app test did not run on that
  machine (no host compiler).
- Open: the generated `.cor` on a board, the CoreExample half of S5 (pilot).
