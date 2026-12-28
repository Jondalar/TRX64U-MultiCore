# T379 — A patch (.txp) in the registry: install and update prkl with F5

**Status:** IN PROGRESS (2026-12-28, #531, for 0.4.0). Alex, 2026-12-28, translated: "Candidates without the 0.4.0 label ... all into 0.4.0". The author (jusii) agreed in principle on 2026-12-27.
**Repo:** trx64-mc/registry (entry, workflow, index), TRX64U-MultiCore (registry app, F5).
**Depends on:** T374 (the makers' firmware in F5), T271 (`.txp`).

## §1 The problem
- **P1** A `.txp` has to be found and copied by hand; the registry knows cores and hosts only.

## §2 Scenarios
| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | F5 has a row for prkl; RETURN downloads and checks it and puts it where the boot menu's entry finds it | host test, emulator |
| S2 | P1 | A newer version is an update, also with U; DEL removes it | host test |
| S3 | P1 | The patch names the firmware it belongs to; when that is not installed, or another version is, the row says so | host test, emulator |
| S4 | P1 | Hosts 0.3.5 to 0.3.10 read the new index as before | the readers of the tags over the index |
| S5 | P1 | The author's release job calls the registry's workflow; pre-releases (`nN`) are left out; versions `1.2.1s2pNN` are ordered by the number after `p` | registry tests with made-up releases |
| S6 | P1 | Cancel, no room, wrong checksum: the installed patch stays | host test |

## §3 Decision
- **D1 (#531)** the registry holds link, size, SHA-256 and version, the file stays at the author's. The author sees the entry and the workflow before anything goes live.
