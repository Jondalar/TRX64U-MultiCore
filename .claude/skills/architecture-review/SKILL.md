---
name: architecture-review
description: Architecture review of a spec BEFORE any code is written - host, core app, cores, SDK, registry, web page, tools. Use for every spec or spec section that is about to be built, and again when the design changes while building. Checks the plan against the standing decisions (one interface for every function, no per-core code in generic parts, who owns what) and against the code as it is. Gives PASS or FAIL with findings; the architect agent runs it, never the session that wrote the spec.
---

# Architecture review: the gate before the code

Alex (2026-12-30, translated): "Everything that is built has to be reviewed once by this architect before code is written."
The reason, same day: the host had functions that only the board's screen could reach, and side paths for the web page, against decisions
of 2026-11-08 and 2026-11-09 that stood in a spec. "I do not want a single function to hang only on the UI." Nobody had checked the plans
against the decisions. That is this review's job.

## 0. What this is: a hobby system

Alex (2026-12-30, translated): "The architect has to know the context. Hobby system, no enterprise." A home computer platform on one kind of
board, made by a few people in their spare time and used by people who like to play with it. Judge every plan by that:

- Ask for each finding: who meets this at home, how often, and what does it cost them? Rare and harmless: a note, or nothing.
- Worth a FAIL: a function only one UI has, the same thing built twice, a person's files or saves lost without a word, a board that no
  longer starts, existing cores or `.u2a` files that stop working, a plan that cannot fit or cannot work.
- Not worth a FAIL: a missing table, a missing number where there is plainly room, a case nobody has, power cuts in the middle of anything
  but a flash write or a save.
- The proposal is the smallest thing that works. "Refused with a message" or "not supported" is a full answer to a rare case.
- No layers, version schemes, fallbacks, frameworks or tests "to be safe". A plan that has too much of that is a finding too (A10).

## 1. When

- Before the first line of code of every spec, and of every section added to a spec later. No spec, no review; no PASS, no code.
- Again when the design changes while building (a new module, a new path, a contract). The builder stops and asks; it does not decide alone.
- A fix gets the short form: which section does it repair, does it keep to rules A1-A10, one paragraph.
- Text-only changes need none.
- Code exists already (a late review): judge the design, use the code to see what it does, say which findings change code.
- A test build: the spec says what goes again before a release, and that its branch is not merged.
- The spec stands in `docs/specs/` with its row in `TODO.md` before the build order.
- Once per design. Findings are answered in the spec; the second look reads only those answers. No loops.

The reviewer is a separate agent. It gets the spec's path, the branch and nothing about what the author hopes to hear.

## 2. Read first

1. The spec, whole.
2. The decisions that bind it: `docs/specs/done/T192-ui-architecture-epic.md` (D21, D23, D24), `docs/specs/T360-host-web-ui.md` (D13),
   `docs/specs/done/T239.3-app-core-sdk.md`, `docs/specs/done/T334-gateware-blocks-core-generator.md` (D7, D9), `docs/layering-map.md` (its columns are of 2026-10-16), the titles in `docs/adr/`; then grep `docs/specs/` for the subject.
3. The code the spec wants to change, and the code that does something similar already. Comments and specs are no evidence for what the
   code does; quote file:line that you opened. A core links the SDK
   under its own `.sdk/`, not this tree.

## 3. The rules (every finding names one)

A1 **One interface.** Every function of host and core is an operation with arguments, declared once and reached through the service. Board
   menu, web page, terminal client and scripts are clients of it. No function only on a screen, no handler or path for one client, no
   replayed keys as a way in. (T192 D21, D23; Alex 2026-12-30)
A2 **Built once.** The same check, rule or list exists in one place. Search for the existing one before accepting a new one; a second
   implementation is a FAIL, also when the spec calls it temporary. This is about app, host and tool code: a core keeps its own copy of a
   gateware block (T334 D7, D9), there the question is whether the spec names the foundation block it comes from.
A3 **The core describes itself.** What a core is and can do stands in its TOML files and its `.cor`; the interface passes it on. No core
   name and no per-core branch in generic code (T192 D24, `tools/check_d24.py`). Ask: does a new core work without a change here?
A4 **Right owner.** Host, core repository, sdk-foundation, registry or TRX64-Ultimate: each part lives with the one that owns it. The
   foundation holds what all cores need; something moves there when 2 or 3 repositories need it (T334 D7). Name every repository the change
   touches. A core that works around the base is a finding against the base: look whether other cores have the same defect.
A5 **One operation, several displays.** Board and page show the same state (T360 D13). What does a second client see while this runs?
   Questions, progress and cancel work from every client.
A6 **Contracts and versions.** What changes in the SDK interface, the TOML format, the `.cor`, the registry, the settings or the flash
   layout? What do an old core on a new host and a new core on an old host do? Both answers stand in the spec.
A7 **State has one home.** For everything stored: which file or flash place, who writes it, what a power loss leaves behind, how it moves
   from the old version. For every step: what is left when it is refused in the middle, and does the person learn of it?
A8 **It fits.** Memory, flash slot and LUT/BRAM on the 50T and on the 100T: a number with its basis where it can get tight, one sentence where not. Reserved space is not free space.
A9 **Complete.** Every part of the problem has a scenario, every scenario a proof. What is left out is listed and was decided by Alex.
A10 **Simple.** The smallest design that holds A1-A9. Name what can be removed. This is a hobby project: no layer, option or check without
   a use today.

## 4. How to judge

- Try to break the plan: take three functions the change adds or touches and walk each from every client down to the hardware.
- A rule the existing code already breaks where the change lands is a finding too, marked "existing". The spec repairs it or lists it for
  Alex; it is never copied on.
- A deviation from a decision is Alex's to allow, never the reviewer's and never the author's.
- An unknown is written as an unknown, with what would settle it.
- Every finding comes with a proposal. Matters of taste are left out.

## 5. Report

`PASS` or `FAIL` first. Then the findings, worst first: rule, spec section, file:line, what goes wrong, proposal. Then the questions only
Alex can answer (yes/no or 1/2, one line each). Then what was not checked.

FAIL: the design has to change for a reason of §0, or it goes against a decision of Alex. PASS with notes: the design holds, the notes are sentences the spec still
needs before the build order. A missing sentence is no FAIL.

The coordinator checks the findings, has the spec corrected and puts one line into its head:
`**Architecture:** PASS (YYYY-MM-DD), <n> findings answered in §<x>`. Without that line no agent gets a build order.

## 6. Learnings

- 2026-12-30: a rule in a DONE spec is forgotten when no step asks for it. T360 D13 said on 2026-12-25 that the web page's own operations
  are to go; `web.*` in `host/app/lib/hostdomain.cc` was still there and had grown. Check that an old decision was carried out, not only
  that the new text agrees with it.
- 2026-12-30, first use (T384, T387, T388, T371): the worst finding was a refused reset in the middle of a job, after which writes were
  dropped without a word. No rule asked for it; A7 does now.
- New learnings go here in the change that taught them.
