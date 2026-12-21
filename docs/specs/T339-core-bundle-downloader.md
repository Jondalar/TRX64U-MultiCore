# T339 — On trx64.org a person picks cores from the registry by click and downloads a bundle of their own

**Status:** PROPOSED (2026-12-21).
**Repo:** the site trx64.org (served by GitHub Pages); the registry `trx64-mc/registry` (its index, read only); TRX64U-MultiCore (the host
files a bundle starts from).
**Number:** T339.
**Origin:** Alex, 2026-12-21 (translated): "Core Bundle Downloader. On trx64.org a page on which you can select by click from the registry
what you want and then put your bundle together yourself."
**Depends on:** the registry index (`index-t50.json`, `index-t100.json`, release `index` of `trx64-mc/registry`); the release shape (installer,
`.txu`, registry snapshot); T336, T337 (more cores come only from the registry).
**Milestone:** M3.

---

## §1 The problem

Since the cores move out of MultiCore (T329, T336, T337, T338), a release carries the host and a snapshot of the registry; a person who wants
other cores, or fewer, installs them one by one from F5 Download on the board. There is no way to choose the cores before the board is set
up, offline, in one download.

- **P1** The page lists every core of the registry index for the person's board (the index per FPGA part), with name, version, state
  (maintained, experimental) and size.
- **P2** The person ticks the cores they want; the page shows the total size.
- **P3** The page gives one download: the host files and the chosen cores' `.cor`, laid out as the board takes them (the folders of
  `tools/board_put.sh`), each file checked against the sha256 the registry entry names.

## §2 Scenarios — what proves it is solved

To be written with the design (§3).

## §3 Decision

- **D1 (Alex, 2026-12-21).** The quote above: a page on trx64.org, a pick from the registry, a bundle per person.

Open questions, asked one at a time:
- Where the bundle is put together: in the browser (it fetches the files and zips them) or as a prepared download per choice.
- Whether the browser may fetch the release files of the core repositories at all (cross-origin reads of GitHub release assets).
- What a bundle holds beside the cores: the installer (`.ue2`/`.cfw`), the `.txu`, the offline script.

## §4 Out

To be decided with Alex.

## §5 Decisions taken while building

(empty)
