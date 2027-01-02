---
name: pr-writing
description: Opening, describing or finishing a pull request for MultiCore. Use before a branch becomes a pull request, before writing or rewriting its title and text, and before calling it ready to merge. Covers what belongs into one pull request, how it refers to issues and specs, what has to be there before the merge, and the form of the text. CONTRIBUTING.md and CLAUDE.md ("Git and CI") stay the rule; a pull request to main is a release and Alex's.
---

# Writing a pull request: from the branch to the merge

`CONTRIBUTING.md` ("Pull requests") is the rule for everybody, `CLAUDE.md` ("Git and CI") for the maintainer's sessions. Where this skill differs from
them, they win. The habits below were counted in the 166 pull requests merged into `integration` from #157 to #577.
Alex is the maintainer (`Jondalar` on GitHub); an answer signed "Clawde (Claude)" was written by his agent.
A **T number** (T405) is the number of a spec. A **board step** is a check by hand on a real board. A **mutant** is a build with a fault put in on purpose.

## 1. Does it belong here

- Base `integration`, from a topic branch. Only release pull requests of the maintainer go to `main`.
- Not taken: a new core (it gets its own repository and a registry entry; #276, #375), lists of games that run (#192), the code of a core that has moved to
  trx64-mc. What must never be in it stands in `CONTRIBUTING.md`.
- **Shared SDK files are copies here.** What `tools/foundation_sync.py` lists in `DIRS` and `FILES` (`coreapp/`, `uicore/`, `app/`, `host-app/`,
  `host/app/lib/`, `vendor/gideon/software/` and more; not `OWN`) comes from trx64-mc/sdk-foundation. Fix it there first; the next sync overwrites a fix made
  only here.
- Before the first line and again before opening: assignees, open pull requests, and recent commits on `integration` **and on the topic branches**. Claim the
  issue as `CONTRIBUTING.md` says. #112 was a good fix, but one for the same fault was already on a topic branch.
- A new feature, a shared interface or a cross-core change is agreed in an issue first ([issue-writing](../issue-writing/SKILL.md)). The project adds the
  spec or invites the contributor to write it ([spec-writing](../spec-writing/SKILL.md)). A small fix or a text correction needs no issue; the text then says what was wrong.

## 2. What goes into one

- One change: one fault, or one spec or a part of it. Most titles name exactly one T number. A large spec comes in parts, each of which works alone (#567).
- Several issues belong together when one spec or one cause covers them (#301: two issues, T292).
- A fault found on the way that the change does not need: named in the text, fixed on its own.
- Bundles are the maintainer's: a release, or foundation work under all cores (`CLAUDE.md`, "Two integration strategies"). Their text has one point per part,
  each with its T number or issue (#574, #577).
- No new CI or test infrastructure unless Alex asks (`CLAUDE.md`, "Priority: deliver fast"). A bench for the changed code is fine (#500).
- It needs another one: say which, and the order of the merges, other repositories included (#484, #574).

## 3. Issue and spec

- Name the issue in the title or the first lines: `(#430)`, `Refs #430`, `Fixes #307`. Part of an issue: say which part.
- A closing word does nothing at the merge into `integration`; GitHub acts on it only for `main`. The issue is closed by hand: usually after the
  release, with the version and the pull request ("Fixed in 0.3.4 (PR #401)"), sometimes after a passed board test or by the reporter after a retest.
- Name the spec with its path or number and the decisions that are built (`T304`, D1-D4). Spec, `TODO.md` and code say the same in the same commit.
- No T number of one's own: a contributor without a spec says so (#284).

## 4. Before it is opened

1. One separate reviewer read the diff against `integration`; the findings are fixed or answered. A few lines of documentation need none.
2. The checks that cover the change ran once (`CONTRIBUTING.md`, "Validation and release"). A bug: the check fails without the fix and passes with it.
   Mutants only for flash and persistence.
3. A changed screen has its `ux-review` PASS. A spec that is built has its architecture PASS.
4. What a user sees changed: the manual has it, or the text says that it is still missing.
5. Third-party code: origin and licence are in `PROVENANCE.md`. Gideon's sources are changed through a patch in `tools/patches/gideon`, not by hand (#500).
6. The commits are small, in English, without `Co-Authored-By: Claude` and without a session line.

A draft is for work that others should see early, or that waits for a board test (#205). Its text says so right after the first paragraph, as a list
**Draft. To do before it is ready for review** (§5). Before opening one, ask of each point whether it can be done now; what can be done now is done first.

## 5. The text

**Title:** what is true afterwards, in words a user or maintainer knows, with the T number in front or the issue behind: `Diag: a panel that switches every LED
line alone (#430)`. Not the activity ("Fix bug", "Update code").

**Body:** half of them have fewer than about 1,300 characters. Bold words and lists are the usual form; headings only for a long one.

1. First sentence: what a user gets, or the fault and when it shows. For a fault then the cause, in one paragraph, down to the line or the signal.
2. The changes, one point each: the effect first, then the file or function. Say what stays as it was when a reader would ask (other cores, old hosts).
3. A change of gateware, or of a file bitstream keys read: which bitstreams are built anew, or "the bitstream is unchanged".
4. **Checked:** the command or the run number with its commit, the result as a number, what a control showed. For a board: which board, which build, what was
   done and what was seen. A measurement stands beside the value before.
5. The review: who or what, the reviewed commit, the most important case, what became of the findings.
6. **Not checked** / **Open:** every gap by name, the board above all, and what it takes to close it (a board, a part, a decision). This part is never
   left out because it looks bad.

**A draft, or one that needs another pull request,** has these after the first paragraph, so that nobody has to search for them:

- **Draft. To do before it is ready for review:** numbered checkboxes. Each has the reason, the action, and "Done when" with a result that can be seen.
- **Before the merge:** steps that come after the review, such as the merge in trx64-mc/sdk-foundation and then the sync of `FOUNDATION`. They never stand in
  the draft list: the other pull request waits for its review too.
- **Merge order:** one order with every pull request the text names, and the reason. If another order works too, say what changes then. Where a point of the draft list depends on another
  pull request, say what becomes of that point if the order is changed.
- A gap that does not keep it a draft stands under **Not checked** only. Each gap stands in one place.
- Name a point by its number or its words, never by its place ("the first two points").

> - [ ] **1. Test together with #593.** Both change `coremaint.cc`. Action: rebase on #593, solve the conflict, run the unit tests and the RISC-V build.
>   Done when: all pass on the combined code.

**Read the finished text once as somebody who knows only the title:** why is it a draft, what is left, what comes first? Then compare its length with the
half above. Results that the spec already has in §5 are linked, not repeated. After a push or a finished check, the text is read again: the list, the
commit it names, and the state of the pipeline.

Plain sentences. No praise, no history of the work, no claim without its evidence. A spec's scenarios may stand as a table with evidence and state (#443).

Example (#478, shortened):

> The first step for #430: find out which FPGA line lights which LED at the P6 header.
> - New panel **LED lines** (`cores/diag/sd/panels/leds.toml`): each line Normal, Low or High. Leaving the panel puts all of them back.
> - App only: the bitstream is unchanged.
> - Spec T345. Tested on the model of the engine (137 checks), reviewed once. Not run on a board yet.

It is short because the change is small. #500 shows a full one: cause, example from the board, numbers before and after, and the command of the bench.

## 6. Ready to merge

- No conflicts with `integration`. If it was merged in, what the merge touched was looked at again.
- The pipeline of the last commit is green. A change of text only has just the public-tree check. A fork's missing bitstream waits for Alex's approval: ask for
  it in the pull request. A job that is red for another reason: name the job and the reason; Alex decides (#500).
- Every finding and every comment is fixed or answered.
- Every scenario of the spec has its proof or stands under "Not checked". An open board step does not stop a merge by itself (#478):
  `CLAUDE.md`, "Priority: deliver fast", allows it when the gap is named. Alex decides.
- Title and text describe the last commit, not the first.

Then say that it is ready. Only Alex merges.

## 7. After the merge

The branch and its worktree go. The open board steps stand in `TODO.md`. The issue is closed when the release is out (§3).

## 8. Learnings

- 2026-12-31 (#576): a spec and two skills in one pull request were two changes; the skills moved to #581.
- 2027-01-02 (#594, trx64-mc/sdk-foundation#42): "This is a draft because of the first two points" pointed at a list in which gaps that keep the draft and
  gaps that do not stood together, without an action. The same text named #593 as a reason for the draft and said that it could be merged later. Hence the
  form of a draft in §5.
- New learnings go here in the change that taught them.
