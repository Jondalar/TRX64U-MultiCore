# T319 — The host reads every .cor once into one core table in RAM; the setup, F8 > Cores and ROMs and the ROM check read from it

**Status:** PROPOSED (2026-12-17, Alex). For 0.3.4.
**Repo:** TRX64U-MultiCore — the host app only (`host/app/lib`: `coremaint.*`, `hostfs.cc`, `host_core_cm.cc`, `host_core_wiz.cc`, and the start). No SDK
change, no core is rebuilt; it ships in the host update `.txu`.
**Number:** T319 (registry: the table in `TODO.md`).
**Origin:** Alex's board test of 0.3.4 (2026-12-17, T314 S2 note, translated): "Why does it load the cores 3 times on the way to Comparing ROM files?" Then,
on the explanation: "That is C++, isn't it? Why not one core array in RAM? Right at the start, then it is there for everything that has to read the cores,
and it updates itself only when I change something on the cores, or when I restart the wizard." And: "then into 0.3.4 too; an agent can do it separately."
**Depends on:** T314 (the setup's ROM step is the tour over F8 > Cores and ROMs), T318 (`known`).
**Milestone:** M3.

---

## §1 The problem

The host opens the `.cor` files again for every part that needs something from them. The interface `CmFs` (`host/app/lib/coremaint.h:32-38`) has
`core_name`, `core_roms` and `core_setting`; the board's implementation (`hostfs.cc:264`, `:299`) reads the file on every call. There is no shared table.

One run of F8 > Setup (2026-12-17, board, host a06e128b) shows "Reading cores" three times before "Comparing ROM files":

1. The step System Mode (`host_core_wiz.cc` `read_picture`, :153): every `.cor`, for its System Mode setting and name.
2. The step ROMs (`read_roms` -> `cm_rom_list`, `coremaint.cc:847`): every `.cor`, only for the tour text ($romcore, $rommissing, $romdir).
3. F8 > Cores and ROMs, where the tour goes (`scan_medium`, `coremaint.cc:631`): every `.cor` again, then the ROM files are compared.

- P1: the same `.cor` is read several times in one run; the person waits for each pass.
- P2: each part keeps its own copy of the names and ROM rows; nothing tells them that a `.cor` changed.
- P3: a change on the card (a `.cor` copied by FTP, installed, updated or deleted by the host) must still show.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The host builds the core table once (at its start, or at the first part that needs it if the start would get slower, measured): one read of each `.cor` (name, ROM rows, the settings the setup asks); counted reads per `.cor` = 1 | host unit test with a counting fake fs |
| S2 | P1 | One whole setup run (System Mode, folders, ROMs tour, F8 > Cores and ROMs, ROM check) and the F8 page opened again read no `.cor` a second time when nothing changed | host unit test, counted reads; menu simulator run |
| S3 | P2, P3 | A `.cor` whose size or date changed, a new `.cor`, a removed `.cor`: the next user of the table (F8 page, setup step) re-reads only that entry; the others are not opened | host unit test |
| S4 | P3 | The host's own actions on a `.cor` (install, update, delete, convert) update the table entry at once | host unit test of each action's path |
| S5 | P3 | A start of F8 > Setup checks the table against the card (size and date of each `.cor`) and re-reads what changed (Alex: "or when I restart the wizard") | host unit test |
| S6 | P1 | The table's RAM: bytes per entry and for `CM_CORES` entries, from the struct sizes, written in §5 (no "free" claim: where the bytes come from) | §5 |
| S7 | P1 | Board: F8 > Setup, the whole run: the cores are read at most once; F8 > Cores and ROMs opens without "Reading cores" when nothing changed | board step (Alex) |

## §3 Decision

- D1 (Alex, 2026-12-17): one core table in RAM, read once, for everything in the host that reads the cores; updated only when a `.cor` changes or the setup
  starts. In 0.3.4. Host app only.

## §4 Out

- The core apps: they never read other cores.
- The boot menu's own list and its identity check (hashes, `changed`), unless it reads names or ROM rows through `CmFs` too: then it reads from the table
  like the others.

## §5 Decisions taken while building

(filled in while building)
