# T365: documentation and website, one source for every piece of information

Status: PROPOSED, 2026-12-25, asked by Alex (his epic "MultiCore Documentation & Architecture as Code"). In discussion: what we want first, tooling after that. Nothing is built.

## 1. Problem
- P1 (Alex) "What annoys me is that we have to adapt documentation by hand all the time, and that the website is completely disjoint." (translated)
- P2 The same information stands in several places: manual, website, release notes, discussions, copies in `core-example`.
- P3 The manual (18 chapters, about 55,000 words, 552 paragraphs numbered by hand, about 400 references to such numbers) is a reference; short instructions for a task are missing.

## 2. What we want (decided so far)
- D1 (Alex) The website is for people who are interested and for users. Developers find a way out there, to a developer documentation or to git.
- D2 (Alex) MultiCore, the host, stands in the centre. The cores are pages below it to look things up, kept up to date automatically as far as possible.
- D3 (Alex) The website describes the newest release only.
- D4 (Alex) A corrected text goes live at once, without a release. Text about a function that is not released stays with that function until its release.
- D5 (Alex) Missing or outdated documentation only warns: a list of what is to be written. It never holds a release back, neither the host's nor a core's.
- D6 (Alex) The texts for users live in the website's repository and only there; the manual leaves MultiCore's repository. A new function has its text as a pull request there,
  merged with the release.
- D7 (Alex) Markdown. No new site generator: the website's own build script stays and is extended.
- D8 (Alex) The texts go by what the user needs, as Codex's guide on the website does ("What does the user need"); "our manual still reads like a technical instruction" (translated).
  That guide is the starting point, not the manual.
- D9 (Alex) Nothing is built now, no pilot.

Proposed structure (coordinating session, not yet decided): what it is - getting started - the host (F1, F3, F5, F7, F8, as at the board) - instructions, one page per task - cores,
one generated page each - when something does not work - new in this version.

Principle proposed: every piece of information has one place; everything else is generated from it.

## 3. Open
- How core pages are made from `desc.toml` and the registry; pictures from the emulator; LikeC4 for the developers' side.
