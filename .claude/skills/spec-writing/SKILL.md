---
name: spec-writing
description: Writing a spec for docs/specs - a new one, a new section, or a rework after a review - from the issue to the pull request. Use before the first line of a spec, and again before shortening or restyling one. Covers what to read, the problem in parts, scenarios in Gherkin that tests/ui/runner.py can read, decisions with evidence, the checks and the hand-over. The template docs/specs/_TEMPLATE.md stays the form; the gate afterwards is the architecture-review skill, run by a separate agent.
---

# Writing a spec: from the issue to the review

`docs/specs/_TEMPLATE.md` is the form, `CLAUDE.md` ("Spec driven") the rule, `architecture-review` the gate. This skill repeats none of them. It says how to
get to a spec that passes, and what went wrong on the way to the ones before. Where it differs from those three, they win.

## 1. Read first

1. The template, whole. It decides the form. Recent specs show tone and depth, but they skip parts of the template: a habit seen in five specs is no rule.
2. Every comment of the issue, not only the first. List each point the maintainer made, wishes and doubts included. The list is checked again at the end (§6).
3. The specs and ADRs of the subject (`grep docs/specs docs/adr`), and two or three finished specs that change the same part.
4. The code the spec will change, at a named tag or commit. A comment or an older spec is no evidence for what the code does. Quote file:line that you opened.
5. Who owns the files: some of them are copies from another repository (`FOUNDATION`, `docs/layering-map.md`). Name every repository in **Repo**.

## 2. The problem

- **Generic.** The person who asked has one case, the spec solves the kind of case. Name the user by what they do ("everybody whose board starts a core
  directly"), not by one core. One core may stand as evidence, never as the reason for a rule.
- Say who has the problem, what they want, what happens today and why it matters. Then P1, P2, ... without overlap.
- People: Alex by name, as the specs do. Others only by the issue's number, unless they want to be named.
- A number carries its source: measured (where, when), calculated (from what) or not known (what settles it). A limit nobody measured is
  provisional, and its measurement is a scenario before the build.

## 3. The scenarios

Before the design, and kept through every rework. Each part has a scenario, each scenario solves one part, each decision has a scenario that would fail without it.

**The Gherkin can run as it stands.** Write what `tests/ui/runner.py` reads:

- `Feature:`, `Background:`, `Scenario:`, and one step per line with `Given`, `When`, `Then`, `And` or `But`. No `Scenario Outline`, no `Examples`, no table, no `When ... Then ...` on one line.
- What all scenarios share goes into the `Background`. The variants of one scenario go into its table row.
- One wording for one step, values in quotes: `the core "demo" version "1.1.0" starts`. Look in `tests/ui/steps.py` first and use the step that is there.
- One step does or checks one thing, and a program can check it. "As fast as today" and "works" are no checks. Made-up ids and versions, no real core.
- List the new steps under the block, each with one line on what it does.

Check it: put the block into a file and parse it. The command lists the steps that do not exist yet; two wordings for one thing show up there.

```
PYTHONPATH=tests/ui python3 - docs/specs/T<NN>-<name>.md <<'PY'
import re, sys, tempfile, runner
text = "\n".join(re.findall(r"```gherkin\n(.*?)```", open(sys.argv[1], encoding="utf-8").read(), re.S))
with tempfile.NamedTemporaryFile("w", suffix=".feature", encoding="utf-8") as h:
    h.write(text); h.flush(); f = runner.parse(h.name)
steps = [s[1] for s in f.background] + [s[1] for _, l in f.scenarios for s in l]
print(len(f.scenarios), "scenarios; new steps:")
print("\n".join(sorted({re.sub(r'"[^"]*"', '"_"', s) for s in steps if not runner.find_step(s)[0]})))
PY
```

**The table** has the template's five columns, with every scenario in it: the test, and where it runs. The main scenarios stand in Gherkin; for them the row says "As above" and adds the variants.

## 4. The decisions

- Each one says what is built, why, and in one line what lost. What the maintainer said is quoted; what is new is "proposed". A spec never sounds as if he had agreed.
- Use what is there: an existing record, function or operation before a new one.
- **Walk the use cases end to end** against the code, one line each: works, left out on purpose (and §4 says so), or a gap. For a core: from the SDK, a whole
  firmware as a `.cor`, from a registry the user added, SD and USB, both FPGA parts, copied by hand, with a patch, a maker's firmware, never opened F5.
- **Files and flash:** write down the files after every single operation and ask what the next start does. Then again with the fault twice in a row, with a
  menu that cannot be saved, and with F5 opened first. Name, size and date do not prove content after a power cut.
- Say what a function writes to the flash each time it runs, also when nothing is new. Caches count.
- The order of checks, every text on the screen and every limit stand in the spec. What is missing there, the builder invents.
- A new rule must not take away what works today, such as F5 replacing a damaged file.
- Questions to Alex: only what he alone can decide, each with a proposal, 1/2 or yes/no.

## 5. Shortening and rework

The step that did most damage. Before it, note the list of P, S and D with their numbers and limits; after it, compare. Repetition may go: history of
reviews, a table that says what the decisions say. A scenario, a limit, a negative control or an exact text may not. There is no target length.

## 6. Before the hand-over

1. The maintainer's points from §1: each has a place in the spec, or §4 says why not.
2. Each P has a scenario, each S one part, each D a scenario. Numbers in the text, `TODO.md` and the pull request still fit.
3. The Gherkin check of §3, `tools/check_todo.py`, `tools/check_public_tree.py`, `git diff --check`. The row in `TODO.md` and the one in `docs/specs/README.md`.
4. `architecture-review` by a separate agent that does not know what the author hopes to hear. Check its findings in the code, answer them in the spec, let it
   read the answers once, and write its line into the head. A design change after the PASS needs that short look again; a change of text does not.
5. The pull request goes to `integration`, holds text only, and stays a draft until the PASS. It says what was not checked. "Refs #n", no word that closes the issue.
6. Then wait: no code before Alex agrees.

## 7. Learnings

- 2026-12-31 (T405): the first text was built around one core, because the person who asked works on it. It had to be reworked for every core.
- 2026-12-31 (T405): the form was taken from the newest specs instead of the template, and shortening dropped limits and left a new rule without a scenario.
- 2026-12-31 (T405): two of the maintainer's comments, a choice per core and patches, were first answered too thinly. The list in §1 exists for that.
- 2026-12-31 (T405): the first Gherkin read well and could not run: an outline, two steps on one line, several wordings for one step.
- 2026-12-31 (T405): the faults in the power-cut rules were found by reviewers who walked the files step by step, not by reading the text again.
- New learnings go here in the change that taught them.
