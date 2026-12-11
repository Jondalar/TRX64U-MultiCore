# T296 — + and - page every list of the menu by default; a view may give the keys another meaning

**Status:** PROPOSED (2026-12-11), asked by Alex for 0.3.2; scenarios and design not written yet.
**Repo:** TRX64U-MultiCore — the shared list code of the SDK (host menu and core app), the host's Cores and ROMs page.
**Number:** T296 (registry: the table in `TODO.md`).
**Issue:** [#311](https://github.com/Jondalar/TRX64U-MultiCore/issues/311) (0.3.2 backlog item, Alex 2026-12-11).
**Origin:** board test of 0.3.1 (2026-12-11, T292 S5): in the host's Cores and ROMs page `+` and `-` do not page. Alex (translated):
"+/- do not page here .. that should be the SDK's default and the view can rewrite it (see Edit F5 in the boot menu)."
**Depends on:** T209 (one-line lists), T292 P3 (Cores and ROMs with up to 64 cores).
**Milestone:** M3.

---

## §1 The problem

(to write: which lists page today and how, where the list code lives, which views give + and - another meaning - the boot menu's
editor F5 moves an entry)

## §2 Scenarios — what proves it is solved

(to write)

## §3 Decision

- **D1 (Alex, 2026-12-11): built for 0.3.2.** Asked: "In the board test, + and - did not page in Cores and ROMs. Does that go into
  0.3.2?" Alex (translated): "Yes."

## §4 Deliberately out

(to decide with Alex)

## §5 Building

(empty)
