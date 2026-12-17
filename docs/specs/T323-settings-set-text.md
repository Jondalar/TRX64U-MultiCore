# T323 — A library core keeps the path of a file row: the settings group of the SDK writes a text without calling the row's apply

**Status:** PROPOSED (2026-12-17).
**Repo:** TRX64U-MultiCore — the SDK's settings group (`coreapp/src/svc_settings.h` and the base that fills it), its contract (`app/sdkpkg/api.md` 4.13),
its unit test; published by the SDK's own pipeline (T303). The user is TRX64-Ultimate's trx64u core (a library core on the SDK) and Kawari's trx64uk.
**Number:** T323. Issue: [#402](https://github.com/Jondalar/TRX64U-MultiCore/issues/402).
**Origin:** the TRX64U-FW session (TRX64-Ultimate), 2026-12-17, with Alex's go: trx64u's ROM rows should work like the file rows of the MultiCore
cores (C128 "JiffyDOS C64 ROM": `file = true`, RETURN opens the selector); their issue #49, spec U45 D2/D3.
**Depends on:** T239.3 (the SDK, base 3.3 settings group), T303 (the SDK release pipeline).
**Milestone:** M3.

---

## §1 The problem

- **Who:** a core built as a library on the SDK (trx64u, trx64uk) that declares a file row (`file = true`, setting kind 3) in its menu TOML.
- **What it wants:** RETURN on the row opens the file selector; the picked path is kept as the row's text, shown in the menu, saved in the `.cfg`,
  and used by the core.
- **What happens today:** `descrec.py` compiles the row, and the base calls the row's apply with the path. The apply has to store the path itself.
  A core of the base does that with `c->settings->set_text` (`coreapp/src/settings.h:72`), but that needs the base's internal headers. A library
  gets only `svc_settings.h`, whose table has no text write: `set` takes an int and refuses a text, `override_value`, `apply`, `extra_set`
  (`coreapp/src/svc_settings.h:31-68`). The REST and `.cfg` paths call the apply too, so `set` from inside the apply would call it again.
- **Why it matters:** trx64u's ROM rows cannot be file rows. Their #49 waits on this; #48 builds on the plain text rows meanwhile.

Parts:
- **P1** The write: a call of the settings group that stores the text of a text or file setting (kinds 1-4) without calling its apply.
- **P2** The ABI: appended at the end of the table, so a library built against an older SDK is unaffected (a minor version of the base).
- **P3** The contract: `api.md` 4.13 describes the call, which task may call it, and what it returns.
- **P4** The delivery: an SDK release that carries it, so trx64u and trx64uk can move their pin.

## §2 Scenarios

| # | Part | Behaviour | Proof |
|---|---|---|---|
| S1 | P1 | A library's apply of a file row calls `settings->set_text(ix, path)`: `text(ix)` returns the path, the row shows it, the apply runs once (not again from the write) | unit test of the settings group (the test builds the state with the base's own functions) |
| S2 | P1 | `set_text` on a list or range setting, on a bad index, or with a text longer than the setting holds: `false`, nothing changed | the same unit test |
| S3 | P1 | The path written by `set_text` is in the `.cfg` the base saves and comes back from it at the next start | the same unit test (save, load) |
| S4 | P2 | The table's earlier entries keep their offsets; the base's minor version names the new entry; a library that checks the version before calling it is safe on an older base | the SDK lane's ABI check / unit test |
| S5 | P3 | `api.md` 4.13 lists `set_text` among the writers (4.13.2) and has its own subsection | the SDK lint (`api.md` against the headers), review |
| S6 | P4 | An SDK release `sdk-X.Y.Z` holds the new header and base; TRX64U-FW is told | the release (T303 pipeline) |

The board step of trx64u's file rows (#49) is TRX64-Ultimate's.

## §3 Decisions

- **D1 (Alex, 2026-12-17, translated):** "You build it, with an agent, after 377 - that is faster." MultiCore builds it, not the TRX64U-FW session.
- **D2** The shape the request proposed: `bool (*set_text)(int ix, const char *text)`, appended at the end of `SvcSettings`; it stores the text of a
  text or file setting (kinds 1-4) in the core layer and calls no apply; `false` and nothing changed for any other setting, a bad index or a text
  that does not fit.

## §4 Out

- A kind-3 apply that returns the path for the base to keep (the request's alternative): not built; D2 covers the use case with one entry.

## §5 Build notes

(filled in while building)
