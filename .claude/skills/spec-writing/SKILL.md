---
name: spec-writing
description: Writing a spec for docs/specs - a new one, a new section, or a rework after a review. Use before the first line of a spec, and again before shortening one. Covers what to read, one spec or several, the problem in parts, the scenarios, decisions with evidence, and the hand-over to the review. The template docs/specs/_TEMPLATE.md stays the form; the gate afterwards is the architecture-review skill, run by a separate agent.
---

# Writing a spec: from the issue to the review

`docs/specs/_TEMPLATE.md` is the form, `CLAUDE.md` ("Spec driven") the rule, `architecture-review` the gate. This skill says how to get to a spec that passes.
Where it differs from those three, they win.
Alex is the maintainer (`Jondalar` on GitHub); an answer signed "Clawde (Claude)" was written by his agent.
A **T number** (T405) is the number of a spec. A **board step** is a check by hand on a real board. A **mutant** is a build with a fault put in on purpose.

## 1. When, and who

- Work starts as a spec. A one-line fix points at the section it repairs instead.
- The project maintains the formal specs (`CONTRIBUTING.md`). A contributor proposes scenarios in the issue ([issue-writing](../issue-writing/SKILL.md)) and
  writes the spec when invited to in the issue, as in #550.
- The number is the next free one from the table in `TODO.md`, never from memory.
- A rework after an answer or a review is writing too: start again at §2, with the new comments.

**One spec or several.** Decide before the first scenario, and again after every rework.

- One spec is one outcome that a user gets and that can be released alone. T374 (makers' firmware in F5) and T379 (patches on it) are two.
- Split when a part is useful without the rest, when the work comes in stages, or when a part waits for something the others do not need. Do not split what
  only works together.
- A rule that several specs need stands in one of them; the others name it ("T412 D3"). Each says in its head which comes before and after it, and
  **Depends on** names them.
- Length is a sign, not a limit. In the specs from T330 on, the part before §5 has a median of 60 lines, and three quarters have at most 87 (counted
  2027-01-01). A text well over that holds a second outcome, or detail that belongs to the build. Look for which, and say so if it has to stay long.

## 2. Read first

1. The template, whole. Recent specs show tone and depth; the template decides the form.
2. Every comment of the issue. List each point Alex made, wishes and doubts included; §7 checks the list.
3. The decisions that bind it: what `architecture-review` §2 names, then grep `docs/specs/` and `docs/adr/` for the subject.
4. The code the spec will change, at a named tag or commit, and the code that does something similar already. Quote file:line that you opened.
5. Who owns each file: some are copies from another repository (`DIRS` and `FILES` in `tools/foundation_sync.py`, `docs/layering-map.md`). Name every repository in **Repo**.

## 3. The problem

- The person who asked has one case; the spec solves the kind of case. Name the user by what they do, not by one core. One core may be the evidence, never
  the reason for a rule (`CLAUDE.md`, "Generic app, no per-core code").
- Then the parts P1, P2, ... as the template asks: no overlap, nothing missing.
- A number carries its source: measured (where, when), calculated (from what), or not known (what settles it).
- Alex's words are quoted, translated and with the date. An answer written by an agent on his account is named as that. No remarks about people.

## 4. The scenarios

- Before the design, in the template's form: Gherkin for the behaviour, the table for the proof. Every part has a scenario, every scenario solves one part and
  names its test or its board step.
- An open core menu freezes the core on the generic app; there is no overlay over a running one (T104, Alex 2026-10-20).
- `Then` is something a person or a program can check: a text, a number, a file, a picture. "Works" and "as fast as today" are none.
- Negative controls only for flash and persistence operations.
- A scenario that is meant to become a feature of `tests/ui` uses the steps of `tests/ui/steps.py` where they exist, one step per line; `runner.py` knows
  `Feature`, `Background` and `Scenario`, no outlines and no tables. New steps are listed once with what they do, and every line is compared with the steps
  by a script, not by eye. The runner drives the core app, not the host (T247): a scenario that cannot run yet says so.
- All other scenarios are free text, which is the usual case. They are still read by people who do not know the page: one action or one check per line, and a
  key or a name of the screen is explained where it first appears ("U (Update all)", not "U").
- A changed screen names the `ux-review` with its pictures as proof.

## 5. The decisions

- Each says what is built, why, and in one line what lost. What Alex did not decide is marked "proposed".
- Write against the rules A1-A10 of `architecture-review` §3 while deciding, not only at the review. Check these first: every function is
  an operation of the one interface (A1), use what is there (A2), old core on new host and new core on old host (A6), what a refused step or a power loss
  leaves behind (A7).
- Judge by its §0: a hobby system, the smallest thing that works. "Refused with a message" is a full answer to a rare case. The exact care for every single
  file operation belongs to flash writes, saves and whatever keeps a board from starting.
- Walk the change once from every client down to the hardware, and once for each kind of core it meets. Each walk ends in: works, left out (§4 of the spec says
  so), or a gap to close.
- §4 of the spec lists what is left out; Alex decides that beforehand. A choice left to the builder goes into §5 when it is made.
- Questions to Alex: only what he alone can decide, one line each, with a proposal, yes/no or 1/2.

## 6. Rework and shortening

Before it, note the P, S and D with their numbers and limits; after it, compare. Repetition may go. A scenario, a limit or a decision goes only on purpose.

## 7. Hand-over

First go through §1 to §6 again, point by point, with the finished text beside it. Reading this skill before the draft does not replace that.

1. Each point of Alex's from §2 has a place in the spec, or its §4 says why not.
2. The row in `TODO.md`, its Open cell at most 120 characters; `python3 tools/check_todo.py`, `python3 tools/check_public_tree.py`, `git diff --check`.
3. The maintainer's session commits the text to `integration`; a contributor opens a pull request ([pr-writing](../pr-writing/SKILL.md)).
4. `architecture-review` by a separate agent, which gets the path and the branch and nothing about what the author hopes to hear. Findings, second look and the
   `**Architecture:**` line go as its §1 and §5 say.
5. Then Alex's open questions, then the build. No code before the PASS.

## 8. Learnings

- 2026-12-31 (T405): the first text was built around one core, because the person who asked works on it. It had to be reworked for every core.
- 2026-12-31 (T405): the form was taken from the newest specs instead of the template, and shortening dropped limits and left a new rule without a scenario.
- 2026-12-31 (T405): two points of the issue, a choice per core and patches, were first answered too thinly. The list in §2 exists for that.
- 2026-12-31 (T405): the first draft of this skill made that spec's own habits a rule for all (scenarios that `runner.py` parses). Before a habit becomes a
  rule, count how many specs keep it.
- 2027-01-01 (T405): one spec of 278 lines held three outcomes. Nothing here asked about length or a split; the answer on #576 asked for a small set. Now T412, T405, T411.
- 2027-01-01 (T412): a scenario said "U does not install 1.1.0", and nobody outside F5 knows U. "Free text" had been read as "no rules".
- 2027-01-01 (T405, T412, T411): this skill was read before the draft and not gone through after it. Places in the code without a line, points not marked
  "proposed" and a dropped scenario were found only when the user asked. The walk from every client (§5) was skipped as well: the review found that the
  pair of T411 could be updated at power-on but not in F5.
- New learnings go here in the change that taught them.
