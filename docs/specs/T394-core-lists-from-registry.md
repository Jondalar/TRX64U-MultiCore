# T394 — Every public list of the cores is made from the registry and the core files, never by hand

**Status:** PROPOSED (2026-12-30).
**Repo:** trx64-mc/registry (entry fields, check, trigger), the wiki of TRX64U-MultiCore (`Cores.md`), the website repository (exists).
**Number:** T394.
**Origin:** issue #569; Alex, 2026-12-30, translated: "if it is not built, that has to be a todo too, in 0.4.1 please. More deterministic, less of an LLM having to remember it."
**Depends on:** nothing.
**Milestone:** M3, release 0.4.1.
**Architecture:** open.

---

## §1 The problem

What exists: `publish.yml` of the registry builds the index and the README on every push to its `main`, then the job `refresh-downloads` starts `pages.yml` of the website; that run makes the download page and `data/roms.txt`, `.csv`, `.json` (`tools/build-mc-rom-list.py` there). The website also builds every six hours.

- **P1 The wiki's core list is kept by hand.** `Cores.md` had Acorn Archimedes at 0.3.10 on 2026-12-30, the registry 0.4.0. `tools/wiki_core_parts.py` fills the columns 50T and 100T only, and only when somebody starts it.
- **P2 What works and what does not is nowhere as data.** It stands in texts, so no list can be made from it.
- **P3 21 of 47 cores say nothing about ROMs.** 16 have a description without a ROM row, 5 have no description. A reader cannot tell "needs none" from "not said".
- **P4 A missing trigger is not seen.** Without `TRX64_PAGES_DISPATCH_TOKEN`, `refresh-downloads` prints a warning and ends green.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | A core's new version is merged in the registry: the wiki's table shows it without anybody doing anything; texts outside the tables stay | unit with a made-up registry; one real entry | registry tests; by hand |
| S2 | P2 | The maintainer writes what works and what is missing into the entry; both stand in the wiki's table | unit with made-up entries | registry tests |
| S3 | P3 | A new entry whose core says neither which ROMs it needs nor that it needs none: the check of the pull request says so | unit with made-up core files | registry tests |
| S4 | P4 | The website cannot be started: the registry's run is red and names the reason; the index is published all the same | unit, or read from the workflow | registry |

## §3 Decision

Open: after the architect's review. To settle there: which login writes the wiki (it is a git repository of its own), whether the four groups of the page come from `state` and the owner of the repository, and whether S3 refuses an entry or only warns.

## §4 Out

Nothing decided yet.

## §5 Decisions taken while building
