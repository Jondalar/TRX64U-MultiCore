# T342.04 — Apply independent updates from a clean Git checkout

**Status:** PROPOSED (2026-12-21, Alex). Part of [T342](T342-developer-platform.md). See the epic for dependencies, delivery order and test conventions.
**Repo:** Foundation and adopting core repositories.

## §1 The problem

- P1. A template merge couples unrelated product changes.
- P2. Local HDL, scripts and workflows may diverge, be renamed or disappear.
- P3. Existing forks have per-core locks, overrides and incomplete provenance.

## §2 Scenarios

Foundation test_updates.py. Use disposable Git trees, two kit snapshots, two SDKs, a script and a workflow. Commit fixture customisations first. Compare file hashes, executable bits, staged content, HEAD and pins before and after each operation. Only the test driver acting as the developer may stage, commit or restore files.

| ID | Solves | Action and observable result |
|---|---|---|
| S1 | P1 | Publish updates to all products. outdated and diff return 0 and leave the tree untouched. Update only the CPU. SDK, scripts, workflows and unrelated HDL remain byte-identical. |
| S2 | P1 | Request SDK B needing a new provider. Preview the minimal combined plan, reject it, then accept it. Only the approved set changes and a repeated update is a no-op. |
| S3 | P2 | Edit the first CPU function locally and a distant function upstream. After update both changes compile. After the developer commits, a second upstream release merges against the last accepted upstream bytes. |
| S4 | P2 | Change the same line differently in the committed CPU and upstream. Include an SDK change in the plan. Report the conflict and proposed versions, exit nonzero and leave the entire project unchanged. Manually reconcile the line to match incoming, commit and retry. The SDK and CPU provenance now advance. |
| S5 | P2 | Exercise committed delete/edit in both directions, a diverged binary, a missing or corrupt base and a new path occupied by an ignored file. Each blocks the plan before writes. A moved upstream file appears as deletion and addition. No rename inference is required. |
| S6 | P2 | Try applying with no HEAD, staged changes, unstaged edits and a non-ignored untracked file separately. Each stops before writes. Preview remains available on a dirty checkout. From clean HEAD apply a change, deletion and addition. Follow the printed Git recovery steps and verify clean status and original bytes. |
| S7 | P3 | Adopt a two-core legacy fixture with overrides, changed workflow and shared SDK. Compare staged source hashes and compile order before and after. The other core retains its effective inputs and build path. |
| S8 | P3 | Missing original template or ambiguous ownership during adoption leaves files unmanaged and listed. Repeating adoption makes no duplicate copies. Rollback returns to a working legacy build. |

## §3 Decision

Use trx64mc-cli with outdated, diff ID, update [ID ...] and adopt --core ID. Selectors are catalog IDs, sdk, tools and ci. A bare update shows available choices and asks for selection. Support one invocation with explicit selections, --dry-run, --json and --non-interactive. Require explicit acceptance of additions beyond the selected set. Print old/new versions, required services, exact changed paths and local divergence. Never update on build. CLI upgrades are separate pipx operations.

Keep exact sdk.pin and executable project configuration separate from optional per-core source history. Use one TOML file per scope, e.g. cores/atari800/trx64.sources.toml and a root trx64.sources.toml for shared scripts. One owner per destination. Example values below are placeholders.

~~~toml
schema = 1
[[source]]
id = "cpus/cpu-6502-skibo"
release = "kit-1.0.0"
repository = "trx64-mc/sdk-foundation"
commit = "<full immutable commit>"
archive_sha256 = "<64 hex digits>"
[[source.file]]
from = "blocks/cpus/cpu-6502-skibo/cpu6502.v"
to = "rtl/cpu/cpu6502.v"
sha256 = "<hash of pristine upstream bytes>"
~~~

Include notice files. Each selection retains its own snapshot. No project-wide kit upgrade. Pin template groups independently even when shipped in one tools release. Project paths are repository-relative. Missing history disables managed updates only. Preserve attribution separately. Reject overlapping writes, traversal and links escaping the root.

### Git precondition

Applying a managed update requires a Git worktree with a committed HEAD and empty output from `git status --porcelain=v1 --untracked-files=all` at the repository root. Reject unresolved Git operations. Explain how to inspect changes and let the developer commit or stash them. Never stash automatically. Ignored build caches are allowed. Never overwrite an ignored destination. Existing managed inputs must be tracked so Git can restore them.

This condition applies to update writes, including combined plans. It does not apply to init, initial import, build, SDK cache restore, outdated, diff or dry-run. Local modifications in a clean tree are the developer's committed differences from the original upstream files.

### Plan and apply

1. Resolve exact releases and 03 requirements. Include consumers of shared pins. Verify each pristine base from cache, archive or origin. Missing or corrupt data stops the plan. Offer a matching archive or detachment.
2. Compare pristine base, committed local content and incoming content by path. Keep local if upstream is unchanged. Take incoming if local equals base. Keep equal results. Treat absence as a value so an unchanged upstream file never resurrects a local deletion. Show path changes as separate deletions and additions.
3. For divergent text use `git merge-file -p LOCAL BASE INCOMING` on temporary copies. Capture stdout. Only exit zero yields an automatic merge. Report conflicts with paths and the marked preview. Report tool errors separately. Divergent binaries, mode conflicts, occupied additions and delete/edit conflicts require human decisions.
4. Any unresolved path blocks the entire selection before project writes. Return a failure and expose the relevant base, local and incoming differences. The developer can reconcile the conflicting hunks in a normal commit and rerun update. For a custom result that still conflicts, offer the exact incoming files and proposed provenance diff for manual integration and review, or detach. Never mark an unresolved update applied. No persistent merge session.
5. Present the complete plan including notices, deletions, tracked paths and newly created files before writing. Retain the list in command output even if a later write fails. After acceptance write the selected working files, then the SDK pin and provenance last. Record pristine incoming hashes, never merged hashes. Report success only after all writes succeed. Leave review, tests and commit to the developer. Never stage, reset, commit, push or change branches.

### Manual recovery

An interrupted write may leave a partial working tree. Stop on I/O errors and report the affected path. Before staging anything, the developer inspects `git status --short` and `git diff`, then restores only affected tracked paths with `git restore --source=HEAD --worktree -- <paths>`, including deleted files, pins and provenance. Review each new path against the plan and remove only confirmed update-created files manually. Verify clean status before retrying. Never run blanket cleanup. If later work exists, preserve it before restoring anything.

**Adoption sequence.** In a disposable checkout, record the old revision, SDK, effective source list, hashes, constraints, overrides, test results and artifact manifest. Read blocks.pin and each blocks.lock row (destination, upstream path, hash). Verify the pinned base, materialise the effective local version with override precedence, retain the pristine hash, and point the selected build at local files. Map template files only from a proven baseline. Preserve custom code and notices. If old paths collide, request mapping. Report shared files before modifying them. Compare compile inputs, run 05 and inspect any changed cache keys. Keep legacy scripts and pins while any consumer needs them. A reviewed migration commit is the rollback boundary. Revert that isolated commit on a test branch and rerun the old build.

## §4 Out of scope

Automatic rename detection, concurrent editing during apply, transaction journals, custom backups, crash rollback, update --continue, update --abort, automatic upstream submissions, unattended conflict resolution, compulsory lockstep updates and destructive cleanup of unknown files.

## §5 Decisions while building

Pending implementation review. Record evidence against the scenario IDs above.

2026-12-21, Claude. Pilot adoption on a disposable copy of core-example `ab7db40` (CLI at foundation `4fea916`, kit made from the pinned commit
`78648da9`, SDK pin 0.7.3), on Linux:

- S7: `adopt --core example`, exit 0: 201 files under source history, 0 unmanaged. With the build scripts copied by hand,
  `bash tools/build.sh --stage-only` stages 212 files, byte-identical (`diff -r`) with the legacy `build_core.sh --stage-only`.
- S8, rollback: after `git revert` of the adoption commit the legacy stage is byte-identical again.
- Update after adoption: a made-up kit-0.2.0 with one changed line in `dma_win.v` and a local line in the same file: merged, exit 0, only
  that file differs in the stage.
- Full build of the adopted copy: Vivado 2024.1, exit 0, WNS 0.458 ns, `example.cor` 3163561 bytes. No board run.
