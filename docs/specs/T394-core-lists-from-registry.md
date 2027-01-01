# T394 — Every public list of the cores is made from the registry and the core files, never by hand

**Status:** BUILT (2027-01-01): registry, website and tool merged; the wiki page is made by the tool (by hand 2027-01-01, second run). The hourly workflow starts with the merge of 0.4.1 into `main` (D7); S1's scheduled run is proven then.
**Repo:** trx64-mc/registry (`notes/`, check, trigger); TRX64U-MultiCore (the generator of the wiki's tables and its workflow) and its wiki (`Cores.md`); the website repository (ROM lists).
**Number:** T394.
**Origin:** issue #569; Alex, 2026-12-30, translated: "if it is not built, that has to be a todo too, in 0.4.1 please. More deterministic, less of an LLM having to remember it."
**Depends on:** nothing.
**Milestone:** M3, release 0.4.1.
**Architecture:** PASS (2026-12-30), 7 findings answered in §3 and §2.

---

## §1 The problem

What exists: `publish.yml` of the registry builds the index and the README on every push to its `main`, then the job `refresh-downloads` starts `pages.yml` of the website; that run makes the download page and `data/roms.txt`, `.csv`, `.json` (`tools/build-mc-rom-list.py` there). The website also builds every six hours.

- **P1 The wiki's core list is kept by hand.** `Cores.md` had Acorn Archimedes at 0.3.10 on 2026-12-30, the registry 0.4.0. `tools/wiki_core_parts.py` fills the columns 50T and 100T only, and only when somebody starts it.
- **P2 What works and what does not is nowhere as data.** It stands in texts, so no list can be made from it.
- **P3 21 of 47 cores say nothing about ROMs.** 16 have a description without a ROM row, 5 have no description (`ddt_mandel`, `ecru`, `egal2`, `meridian`, `vectrex`). A reader cannot tell "needs none" from "not said". No row does not mean none: `zxnext` has no row and needs `next.img`.
- **P4 A missing trigger is not seen.** Without `TRX64_PAGES_DISPATCH_TOKEN`, `refresh-downloads` prints a warning and ends green. (An expired or refused token is red already: `gh` fails.)

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | A core's new version is merged in the registry: the wiki's tables show it at the next hourly run without anybody doing anything; every text outside the markers stays byte for byte | unit with a made-up registry folder and page; one started run and one scheduled run on the real wiki | MultiCore lint; GitHub |
| S2 | P1 | A made-up core with a new id, maintainer and repository appears in the right group without a change of the tool; a hidden entry does not appear; a test entry is marked | unit | MultiCore lint |
| S3 | P2 | The maintainer writes what works and what is missing into `notes/<id>.toml`; both stand in the wiki's table. The core's next release, published by a workflow pinned to an old registry commit, leaves the texts as they are | unit with made-up notes; the entry files are untouched by the change | MultiCore lint; registry tests |
| S4 | P2 | A notes file with an unknown key, a text that is too long, a line break, a `\|` or an id without an entry: the check of the pull request is red and names it | unit | registry tests |
| S5 | P3 | The changed file of an entry lists no ROM and `notes/<id>.toml` has no `roms`: the check shows a warning that names the line to write, and stays green | unit with made-up core files | registry tests |
| S6 | P3 | The ROM lists of the website tell three cases apart: the files, "needs none" (or the author's sentence), "not stated" | the lists made from the real registry, read once | website, local run |
| S7 | P4 | The token for the website is missing or refused: the registry's run is red and names the reason; the index is published all the same | read from the workflow (`needs: publish`); the script's empty-token branch run once in a shell | registry |

## §3 Decision

- **D1 What works, what is missing and the ROM statement stand in `notes/<id>.toml` of the registry, not in the entry.** Reason: a new field in `cores/<id>.toml` stops releases. publish-entry writes the entry new from the `.cor` files at every release (`tools/publish_entry.py` `toml`), so a text written by hand would be gone. Worse, the code pinned by the core repositories (`7f571837` and others) reads the registry's entry first (`kept_parts`) and dies on an unknown field; tried on 2026-12-30 with `works` in `vc20.toml`: "the registry's entry cannot be read, its other part would be lost". The signature covers the whole entry, so every edit of a text would also need the maintainer's key.
- **D2 The boards see nothing of it.** The notes do not go into the index: entry, signature, index and publish-entry stay as they are, so no host (0.3.x, 0.4.0) and no pinned workflow is touched. (The host's reader would skip an unknown key; it is not needed.)
- **D3 The file.** All keys optional, at least one; an unknown key is an error; at most 4 KiB; the id must have an entry. The checks are one module, `tools/notes.py`, called by `checkpr.py`.

  ```toml
  # notes/zxnext.toml
  works = "Boots SD card images; System Mode follows the machine"   # 1 to 600 characters
  missing = "..."                                                   # 1 to 600 characters
  roms = "next.img, a whole SD card image"                          # "none", or a sentence of at most 200 characters
  docs = "https://github.com/..."                                   # where the core's manual is; absent: the README of its repository
  ```

  Texts are one line, UTF-8, Markdown links allowed, no `|`, `<`, `>` or control character. Reason for 600: the longest text of a core in the wiki today has 461 characters.
- **D4 Who writes them.** The core's maintainer, by a pull request; the team merges it. `mergepolicy.py` stays as it is: a pull request with any other file than an entry and its signature already waits for the team. Reason: the texts go onto our wiki, and they change seldom.
- **D5 The generator lives in MultiCore: `tools/wiki_cores.py`, in place of `tools/wiki_core_parts.py`, which goes.** It reads a checkout of the registry as data (`cores/*.toml`, `notes/*.toml`) and the wiki's `Cores.md`. Reason: the page and the login that may write it are there, and no code of another repository runs with that login.
- **D6 The workflow `.github/workflows/wiki.yml` in MultiCore runs every hour and by hand, and pushes with the job's own `GITHUB_TOKEN`** (`contents: write` for this one job; top level stays `contents: read`, as `check_workflows.py` wants). It commits only when the page changed. Reason: the registry's own token cannot write another owner's repository, and the token for the website belongs to the owner `trex64-dev` only; a start by the registry would need one more secret that expires. An hourly run needs none. It carries `if: github.repository == 'Jondalar/TRX64U-MultiCore'`, so a fork does nothing. A wiki edit at the same moment makes the push fail: that run is red, the next one repairs it.
- **D7 Schedules run from the default branch only.** The workflow works from the merge of 0.4.1 into `main` on; until then the tool is run by hand on a wiki checkout.
- **D8 The four groups come from three fields of the entry, first match wins.** Checked on 2026-12-30 against the registry: the result is T274 D1's grouping and today's page, core for core.

  | Group | Rule | Today |
  |---|---|---|
  | Community-managed | `maintainer` is not `Jondalar` | 22 |
  | Unmanaged / experimental | `state` is not `maintained` | 16 |
  | Owned by TRX64 | the owner in `repository` is `Jondalar` | host, `trx64u`, `trx64uk` |
  | Managed in this project | the rest | 7 |

  The login stands once in the tool. No core id stands in it. Entries of the kind `patch` and entries with `listed = "hidden"` are left out; `listed = "test"` adds "(test entry)" to the name.
- **D9 The tables.** Five generated blocks between markers in `Cores.md`, as the registry's README has them: one per group and one for what works. A missing marker is an error and changes nothing.
  - Group: Core (`name`), Id, Maintainer, 50T, 100T, State, Docs, Source. The cells 50T and 100T hold the version, linked to the entry's file, or `–`.
  - Works: Core, Works, Does not work; a row for every core whose notes have one of the two texts.
  - By hand stay all texts outside the markers, the rows "Host" and "Generic core application" of today's works table (in a small table of their own: neither is a core, and the host's text has 2,100 characters) and a line for the Atari 2600, which is not in the registry.
- **D10 The ROM statement: the `.cor` first, then `roms` in the notes.** A core whose file lists ROMs needs no `roms`. Reason: no new SDK, no new record, no rebuild; a core that gets `[[rom]]` rows later wins over its note by itself.
- **D11 The check warns, it does not refuse,** for new and existing cores alike, and only for a part table the pull request changes. The child that reads the `.cor` (`tools/sdkchild.py`, `cor_check`) also returns how many ROM rows the description has (`cp.descrec.parse_desc` of record 6: `rom` and `romset`), none when there is no description or it cannot be read. `parse_desc` joins the list of what the registry uses of the SDK, on both sides (`sdkchild.py`, MultiCore `tools/test_registry_contract.py`); the SDK itself does not change. Reason: publish-entry's pull request holds entries only and comes after the release is out; a refusal would stop a finished release for a sentence, and a second file in it would end the merge by itself. What is not said stays visible in public: the ROM lists say "not stated".
- **D12 The 21 existing cores.** One pass writes `notes/<id>.toml` from the wiki's works table, manual chapter 12 and the README of each core. `roms` is written only where one of these says it; otherwise the core stays "not stated" until its author says it. Nothing is guessed from a missing row.
- **D13 The website reads the notes from a checkout of the registry** (a second `actions/checkout` in `pages.yml`, before the ROM lists) and writes the statement into `roms.txt`, `.csv` and `.json`. Reason: it holds no ROM text of its own. In the `.csv` a core without rows has `none`, `note` (the sentence in the column `rom`) or `unknown` in the column `need`.
- **D14 The trigger.** In `refresh-downloads` the empty-token branch becomes `::error::` and `exit 1`. The index cannot be blocked by it: the job has `needs: publish`, so the index is out before it starts. The sentence about it in `CONTRIBUTING.md` changes with it.
- **D15 Notes of a maintainer's own core merge by themselves** (Alex, 2027-01-01, translated: "I don't want to have to approve the notes every time"; replaces the waiting of D4). A pull request with only `notes/<id>.toml` merges when the check is green and the
  entry on the default branch names the author as `maintainer` (and `core-ids.toml` names nobody else). No signature and no key: notes change no file a board loads. Somebody else's core, a removed file, a host entry or any other file beside it still waits.
  Built in trx64-mc/registry #222 (`tools/mergepolicy.py`, `mergepr.py`; 263 registry tests pass); works once it is merged.

## §4 Out

- Notes on the board (F5) and on the download page: nobody asked for them.
- A start of the wiki run by the registry (D6): possible later with one more secret, if an hour is too long.
- A check that the texts are true or current: only the maintainer knows.
- The ROM table of manual chapter 12 and the lists of cores in the texts of `README.md` and manual 11.21: not in issue #569.

## §5 Decisions taken while building

- **`notes.py` (D3).** `docs` is an `https://` address without spaces and brackets (it is a link target in a table cell). "Control character" includes the Unicode line and paragraph separators. A notes file under another path than `notes/<id>.toml` is an error.
- **The warning (D11).** `corcheck.check` keeps its two return values and hands the count out through an optional `info` dict. The warning is a `WARN` line of the check, as the ones for unchanged tables.
- **The tool (D5, D8, D9).** Rows are sorted by name. A version links to the `.cor` (or `.txu`) its table names. **Docs** is `docs` of the notes, else the README of the repository. The works table takes cores only; the host's text stays by hand. A registry folder without one entry is an error, so a wrong path does not empty the page.
- **The workflow (D6).** Hourly at minute 41; it checks out this repository, the registry and the wiki.
- **The page (D9).** The two works rows by hand stand in a table of their own above the generated one. The intro text of the page was brought in line with the new columns (no **Download** column; the version is the link).
- **The first notes (D12).** `works` and `missing` are the wiki's rows as they were; `trx64uk` got the TRX64 row without the Protopad part. `docs` keeps the manual links of the old **Docs** column (and `NebulaSleuth/VIC-X` for VIC-X). `lynx`, `exelvision`, `msx`, `msx2` had no row: their texts come from their READMEs. Community cores got no `works` or `missing`: their maintainers write them (D4). Not stated: `ecru`, `gameboy`, `megadrive`.
- **Order of the merges.** The notes (registry) go in before the wiki page with the markers is pushed and the workflow runs: without them the works table is empty.
- **Website (D13).** `roms.json` got `need` (`files`, `none`, `note`, `unknown`) and `note` per core; the `.csv` value `none listed` is gone.

