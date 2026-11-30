# T274 — Every core has an owner: the SDK is the central piece, community cores are developed outside this repository, and the wiki's Cores page shows who looks after which core

**Status:** PROPOSED (2026-11-30).
**Repo:** TRX64U-MultiCore — the SDK, the wiki (page Cores), `CORES.md`; later a registry of community cores.
**Number:** T274 (TODO.md table).
**Origin:** Alex, 2026-11-30, before the 0.3.0 release candidate (translated): "Before you do that, I want to tackle 2 things
fundamentally now, beside the 0.3.0 bugs/issues/enhancements, namely 1. the SDK as the central building block 2. SEPARATE community
core development. It cannot be that all cores rest on us 3. with it the Core page in the wiki (and the Markdown too, if we have one)
is reworked", followed by the four groups of D1. On 0.3.0 itself (translated): "it addresses mainly the testers in the project, but may
stand as a normal release. The release notes of 0.2.1 are far too long and confusing, and in parts simply wrong."
**Depends on:** T239.3 (the SDK), T261 (SDK releases), T267 (the SDK guide).
**Milestone:** M3.

---

## §1 The problem

Every core of the release is built, tested and answered for in this repository: the TRX64 cores, the Commodore cores, the consoles
and the other computers alike. Outside authors have started cores of their own (PR #102, the TI-99/4A by OldMan2525; issue #149, a
C64 core with NebulaSleuth's VIC-X), and they have no place of their own to build and ship them.

What there is today (read 2026-11-30):

- The wiki page Cores is the state of 2026-11-02: one table of every machine with its build figures, no owner per core.
- `CORES.md` (repository root) is the state of 2026-11-09 with a support text of its own.
- `docs/manual/11-cores.md` is the manual chapter that ships in every package (`ci/lane.sh` copies it): each core's ROMs, media, keys.

Parts:

- **P1 The SDK as the central piece:** what an outside author needs to build, pack and ship a core and its application.
- **P2 Community core development, separate:** where a community core lives, who builds it, how a user gets it.
- **P3 The Cores page:** the four groups of D1; the Markdown overview in the repository becomes a link to the wiki.
- **P4 A registry of community cores:** prepared by the list in P3.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P3 | the wiki's Cores page shows the four groups with the members of D1 and D2; Port Diagnostics is not on it | the page read |
| S2 | P3 | `CORES.md` holds a link to the wiki page and nothing else | the file |

P1, P2 and P4 get their scenarios with Alex.

## §3 Decisions

- **D1 (Alex, 2026-11-30): four groups.**
  - Cores owned by TRX64: the host, TRX64U, other TRX64 cores to come.
  - Cores managed in this project: all Commodore-based cores and the Amiga.
  - Community-managed cores (translated): "start a list here for the ones of OldMan and the Meridian and the VIC-X core -> already a
    preparation for a registry".
  - Unmanaged / experimental: the consoles; the other computers (Apple, CPC, ZX, etc.).
- **D2 (Alex, 2026-11-30, translated: "The Diag core does not belong in the list at all. And the DDT cores are experimental / show
  cases. I will still ask him whether he wants them with him, as soon as the registry runs").** Port Diagnostics is on no list; the two
  DDT cores are in Unmanaged / experimental as showcases.
- **D3 (Alex, 2026-11-30, translated: "there was markdown somewhere too, that should rather go and be a link into the wiki").** The
  overview `CORES.md` becomes a link to the wiki page.

## §4 Out

To be decided with Alex.

## §5 Build notes

- P3, 2026-11-30: the wiki page Cores rewritten in the four groups; `CORES.md` is a link to it. The manual chapter 11 is not the overview:
  it ships in the package with each core's ROMs, media and keys, and the page links to it.
