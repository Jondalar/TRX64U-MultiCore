# T378 — Optional checksums for the ROMs in a core's description

**Status:** IN PROGRESS (2026-12-28, #517, for 0.4.0). Alex, 2026-12-28, translated: "Candidates without the 0.4.0 label ... all into 0.4.0".
**Repo:** trx64-mc/sdk-foundation (`desc.toml`, record, menu), TRX64U-MultiCore (the ROM import, T373).
**Depends on:** T373.

## §1 The problem
- **P1** The ROM import of F8 finds a file by its name only; a known dump with another name is not found.
- **P2** The menu cannot say which version a ROM is.

## §2 Scenarios
| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The import finds a listed dump under any name and says for which core and role | host test, emulator |
| S2 | P1 | A file whose name and size fit and whose checksum is not in the list is accepted as today | host and core test |
| S3 | P1 | A core without the field behaves as before; an older host reads a `.cor` with it, a new host an old `.cor` | record test with the released readers |
| S4 | P2 | The core's menu names the version of a listed ROM | core test, emulator |

## §3 Decision
- **D1 (#517)** the field is optional and never refuses a file.
