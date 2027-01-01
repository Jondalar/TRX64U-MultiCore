---
name: issue-writing
description: Writing or revising an issue for MultiCore - a fault, a feature request, or a proposal that may become a spec. Use before opening an issue, before rewriting one, and before a proposal goes to Alex for a decision. Covers where a report belongs, what the forms need, how to check today's behaviour, and how to ask for the decision. CONTRIBUTING.md and the issue forms stay the rule; the spec afterwards is the spec-writing skill.
---

# Writing an issue: from what was seen to a decision

`CONTRIBUTING.md` and the forms in `.github/ISSUE_TEMPLATE/` are the rule. This skill says how to fill them well. Where it differs from them, they win.
Alex is the maintainer (`Jondalar` on GitHub); an answer signed "Clawde (Claude)" was written by his agent.
In the boot menu, F5 opens the cores (settings, download) and F8 the system page with "Bug report". A **T number** (T405) is the number of a spec.

## 1. Where it belongs

1. Search open and closed issues, pull requests, Discussions, `TODO.md` and `docs/specs/`. Read the comments of the closest match: a later decision may have
   replaced the first text. An open issue covers it: comment there. A finding after an issue was closed by a fix: a new issue.
2. Then choose the place:
   - host, official firmwares, generic core application, or how the host starts TRX64: "Bug report";
   - an experimental core: "Experimental core: bug", also when the core's code is in a repository of trx64-mc. Try more than one program first;
   - something the host or the cores should be able to do: "Feature request";
   - inside TRX64: the TRX64-Ultimate repository;
   - a question, a loose idea, the demos, the Port Diagnostics core: Discussions.
3. One fault per issue.

## 2. What to check before writing

- Try the current release and read the manual chapter of the function. Name the release or commit that was checked.
- **A fault:** every required field of the form, the report file (F8, "Bug report") included. The steps start at switching on, one per line.
- **A fault on the screen:** always add a photo or a short video, although the form leaves it optional. Name the monitor, the exact picture mode and the core's
  settings; for a picture or HDMI sound problem add the EDID from the Port Diagnostics core (#83, #189, #291).
- **A file that does not load or boot:** name the exact file (never attach it), its size and the file system. If it lies on USB, repeat from the SD card and
  give both results: USB answers later and behaves differently (#14, #232).
- **New hardware in a core:** it needs room in the FPGA, and several cores are full (#65). Say whether software alone can do it; otherwise write that the room
  is unknown.
- **Special hardware is needed to see it:** say who has it. What nobody can test is usually parked (label `hardware missing`).
- **A proposal:** follow one real item through every place a person meets it (published, installed, started, updated) and name the repository that owns each
  place. Quote file:line that you opened; comments and older specs are no evidence for what the code does.
- A stored or compared value would change: say what an old host does with the new value and a new host with the old one.
- Keep what was seen, what was read in the code and what is a guess apart. An unknown is written as an unknown.
- Never in an issue: ROMs, Kickstarts, BIOS or firmware files, disk, tape or cartridge images, the installer's backup files (`TRXBK*`, they hold the network password).

## 3. The text

- Title: name the fault or the wish itself. About half of the maintainer's titles name the area first (`Amiga: ...`, `Pipeline: ...`).
- Keep the form's headings. A feature request has `Where`, `What for` and `How it should behave`; more goes below them.
- Open with one concrete example in the words on the screen. A reader understands it without the code and without the earlier discussion.
- A proposal gives the smallest change that solves it, the behaviour from the outside as scenarios (Given / When / Then) where a decision or a spec is needed,
  and the components it touches.
- What else was weighed: one line each, what it is and why it lost. Leaving it as it is counts as a choice.
- The question to Alex: only what he alone can decide, with a proposal, answered by yes/no or 1/2. One at a time.

## 4. Before it is posted

- In a session of the maintainer an issue, a comment or an edit on GitHub needs Alex's go. A contributor's session posts only what its user asked for.
- **Labels:** the forms set them: "Bug report" `bug`, "Feature request" `enhancement`, "Experimental core: bug" `experimentalCore` and `triage`. An issue made
  without the form (`gh issue create` without `--web`, the API) gets none by itself: add those of the matching form, if you have the rights. The release labels
  (`0.4.1`) are normally set by the maintainer.
- After posting read the page once: labels, links, headings, tables.
- Shortening or revising: read the comments first; the example, what old versions do, and the open question stay.

## 5. After the answer

A yes to the idea is no build order. A change that needs a spec goes on with [spec-writing](../spec-writing/SKILL.md); it takes over the scenarios, every
comment and the open questions. A small fix goes straight to a pull request ([pr-writing](../pr-writing/SKILL.md)).

## 6. Learnings

- 2026-12-31 (#580): one version was a readable date on the web page and the key for updates in F5. Following one release from the page to the installed core,
  and reading how released hosts compare versions, changed the proposal.
- 2026-12-31 (#580): the issue was made without the form and had no label for the first hour and a half.
- New learnings go here in the change that taught them.
