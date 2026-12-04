# Contributing

TRX64 MultiCore is a hobby project of a very small team. This page says what we take care of and what we do not,
so an issue or a pull request lands where it can be finished. The overview of all cores and their state is
[discussion #66](https://github.com/Jondalar/TRX64U-MultiCore/discussions/66).

## What we support

- **The host system.** The host gateware and the host application: boot menu, update, core folders and the
  multi-boot of the C64U / U64 Elite II.
- **The generic core application** (`coreapp/`). The application a core runs: menus from the core's TOML, media,
  settings, saves. It is the blueprint for building a core of your own; the experimental cores are its example
  implementations.
- **Official firmwares.** Every official firmware (`.cfw`) has to start from the host. If one does not, that is a
  fault of the host.
- **TRX64** (`trx64u.cor`, `trx64g.cor`). It is supported as a core here and standalone. Faults inside TRX64
  belong in its own repository, [TRX64-Ultimate](https://github.com/Jondalar/TRX64-Ultimate); faults in how the
  host starts it belong here.

For these, issues, enhancement requests and pull requests are welcome.

## Experimental cores

The other cores are experimental: Amiga (OCS/ECS), Amiga 1200, Apple IIe, Atari 800 XL, C128, C16/Plus4,
C64 with SuperCPU, ColecoVision, CPC, Neo Geo, NES, PET, SNES, VIC-20, ZX Spectrum and ZX Spectrum Next. They show how a core
is built on the host and the generic core application. They are also an invitation to the community to make
something of them.

**Experimental cores come without any guarantee.** No fix, no answer and no release date is promised.

Report a fault in an experimental core with the form "Experimental core: bug". Testers of the community triage
these reports:

1. A general fault, or a fault in several programs: a tester reproduces it and sets `confirmed`. We take our
   work from these issues, one at a time.
2. Information is missing: the issue gets `needs-info`.
3. A fault in one program or demo only, or with rare hardware: the issue gets `edge-case` and is closed. It stays
   searchable. When more programs show the same fault, the issue is opened again.

The demos and the Port Diagnostics core have no issue form. Use
[Discussions](https://github.com/Jondalar/TRX64U-MultiCore/discussions) for them. A pull request that fixes
a fault is welcome for every core.

## Before you open an issue

- **Install the current release** and try again. If an open issue covers it already, comment there.
- **One fault per issue.** Do not add new findings to an issue that was closed after a fix; open a new one.
- **Read the manual chapter** for the function ([docs/manual](docs/manual/00-index.md)).

## What an issue must contain

We take an issue only if we can reproduce it end to end, exactly as you saw it. The
[forms](https://github.com/Jondalar/TRX64U-MultiCore/issues/new/choose) ask for all of it:

- **Release:** the name from the release page, for example `0.2.0`.
- **Board:** C64 Ultimate or Ultimate 64 Elite II.
- **Core:** in the experimental core form, and how wide the fault is.
- **The exact steps from switching on**, one per line: menus, keys, files.
- **What you expected and what happened.**
- **The report file:** F8, "Bug report". It is in `/SD/report/<date>.txt`, or at `http://<board>/v1/report`.
- **Photos or a short video of the screen**, when the fault shows on the screen.
- **The media you used, by name only:** title, file name and where it came from.

## What must never go into an issue or a pull request

- **No ROMs, Kickstarts, BIOS or firmware files**, no disk, tape or cartridge images, and nothing made from them.
  Name them and where they came from; that is all we need.
- **No official firmware package**, and no part of one.
- **No backup files** the installer wrote (`TRXBK*`). They contain your settings, including the network password.

## Find and claim work

1. Check [issues](https://github.com/Jondalar/TRX64U-MultiCore/issues), [pull requests](https://github.com/Jondalar/TRX64U-MultiCore/pulls), [Discussions](https://github.com/Jondalar/TRX64U-MultiCore/discussions), and `TODO.md` for related work. Read the relevant spec or decision and check recent changes on `integration`. Check again before opening a PR.
2. For a small fix or docs correction, go ahead once you have checked for overlap. If there is no issue and the change is
   small enough to go straight to a PR, the PR is where others can see the work.
3. For a new feature, a shared interface or cross-core change, or work that needs someone else's scarce build or board time,
   agree on scope and validation in an issue first. Ask the core owner about changes to their own core and the maintainer
   about shared changes. State the affected components and the behavior you will demonstrate. Link any existing spec.
   The project maintains the formal specs, so use the issue to propose scenarios when a decision or a new spec is needed.

### Signal that work has started

Before working on an issue, read its latest comments and linked PRs for an active claim on the same scope. If someone
has started that work, coordinate with them on the issue before proceeding. Once you are starting, post a **Started**
comment on the issue with the part you are taking. The GitHub account responsible for the contribution posts the comment,
or authorizes its agent to do so. Add the branch or draft PR link when it is available. Self-assign as well if you have access.

> **Started.** I’m investigating the delay when opening USB folders in the File Browser. I’ll check it on a C64 Ultimate and link
> the PR here when it’s ready.

The issue comment is the shared start signal. Other contributors and agents can look there for the owner, scope, and
latest status. From the CLI, use `gh issue view 123 --repo Jondalar/TRX64U-MultiCore --comments` with the issue number.
If you are interested or waiting for scope agreement, say that and post **Started** when you begin. People who want notifications can [subscribe to the issue](https://docs.github.com/en/subscriptions-and-notifications/concepts/about-notifications#subscription-options).

Check the [core ownership list](https://github.com/Jondalar/TRX64U-MultiCore/wiki/Cores) first when working on a core. The [SDK guide](docs/dev/sdk-guide.md) is the starting point for a separately maintained community core. Check the [core guide](docs/dev/core-guide.md) for the target release line, including the [large-core requirement from 0.4.x](docs/adr/0065-large-cores-only-from-0-4.md).

## Work in parallel

- Use the issue to record the owner, scope, decisions, and any dependency. For larger work, agree on the shared interface and give each slice one owner, an agreed set of files or behavior, and a clear test. Link related branches or draft PRs and state the intended merge order when one depends on another.
- A draft PR is useful when there is a diff to discuss, a specific question, or a test or handoff to coordinate. Keep its description current. Use the existing issue or PR thread for a blocker or a change of plan.
- If you stop or get blocked, update the issue with the branch or PR, what works, and the next step. Say whether you are keeping or releasing the claim. Check in on the existing thread before taking over stalled work, then use that thread to propose or confirm the handoff. If there are competing claims, ask the maintainer to decide.

## Pull requests

Branch from upstream `integration` and open the PR against `Jondalar/TRX64U-MultiCore:integration`. If you have write access, use a topic branch in this repository. Otherwise, use a topic branch in your fork.

For example, in a fresh clone of your fork:

```sh
git remote add upstream https://github.com/Jondalar/TRX64U-MultiCore.git
git fetch upstream integration
git switch -c fix/boot-menu-label upstream/integration
```

With a clone of this repository, use `origin` in place of `upstream` and skip adding the remote. After committing the change,
push with `git push -u origin fix/boot-menu-label` and select upstream `integration` as the PR base.

- Keep one change per PR. Link the issue or discussion, describe the intended outcome, and give the evidence. A reference such as `Refs #123` makes the connection visible. GitHub's closing keywords in PR descriptions apply when the PR targets the default branch, `main`.
- For a core, keep changes local to the core and its app where possible. For changes to the host or shared paths such as `cores/common/` and `contract/`, account for all affected cores and explain what was checked.
- Third-party code keeps its licence ([LICENSING.md](LICENSING.md), [PROVENANCE.md](PROVENANCE.md)). Say where code came from and under which licence.
- **No game compatibility lists**, and no reports that a single title runs: not in the manual, not in the wiki (2026-11-30).

### Independent review

Before pushing code, have a separate agent session or a peer review the diff against its target. Give the reviewer the base and head, the issue or spec, and the test evidence. Ask them to challenge the expected behavior with a plausible failure case, inspect affected callers or cores, and check that the tests exercise the changed path. Address actionable findings or explain why they do not apply before pushing. On subsequent pushes, focus the review on what changed and any earlier conclusions those changes affect. Small documentation edits only need a read-through and the relevant docs checks.

The contributor owns the change and the evidence, including work done by agents. In the PR, record the reviewed commit, who or what reviewed it, the most important case checked, and how material findings were handled. If the reviewer finds no issues, name the case they checked. A few lines are enough.

### Validation and release

Run the checks that cover your change and report the command or procedure, the build tested, the outcome, and any gap. For a reproducible bug, show a focused regression check failing for the expected reason on the base and passing on the fix. Use the cheapest check that exercises the behavior. If you cannot run it, say what remains to be proven.

| Change | Where to start |
| --- | --- |
| Documentation | Read the rendered text, check links and examples, and run `git diff --check`. The Public tree check also runs on docs-only PRs. |
| Host or core app | Start with the relevant native tests, for example [host app tests](tests/hostapp/run.sh) or [core app tests](tests/coreapp/run.sh). Use the [menu simulator](docs/specs/T236-menu-simulator.md) for quick UI feedback and the [UX review](.claude/skills/ux-review/SKILL.md) for changed screens. |
| Gateware, hardware, or a shared contract | Agree on the affected cores or boards and the required simulation, build, and board evidence. Where you need a tester, provide the build or run link, exact steps, and expected result. |

Open the Pipeline summary for your commit to see the selected checks and any pending work. The pipeline chooses work by what changed. When it needs a missing Vivado bitstream, the maintainer approves the build for contributors. If a check is blocked on that approval or hardware, make the specific request in the PR and include the evidence you already have.

The maintainer merges into `integration` and gives a reason if a PR is declined. Changes reach users when the maintainer promotes the tested work to `main` and publishes a release. Use the release notes or the artifact version to check where a fix is available.
