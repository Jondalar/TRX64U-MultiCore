# T317 — The 0.3.4 core bugs without a spec of their own are found and fixed: the A1200 boots an HDF every time, Willy stands still, the SuperCPU core's sound does not pop, the diag delivery carries its EDID task

**Status:** PROPOSED (2026-12-15, Alex: "lay down the specs and the missing issues with the 0.3.4 tag", translated).
**Repo:** TRX64U-MultiCore: `cores/amiga1200/` (P1), `cores/zx/` (P2), `cores/c64scpu/` (P3), the diag core's delivery (P4). Gateware
or app, wherever the cause is found; no per-core code in `coreapp/` or `uicore/` (T192 D24).
**Number:** T317 (registry: the table in `TODO.md`).
**Origin:** issues #232 (P1), #291 (P2), #347 (P3), labelled 0.3.4 by Alex; P4 from the last comment of #314, its own issue #373 (0.3.4). Sprint planning of 2026-12-15:
the work is cut per core, not per spec (D2), so each part goes to the agent of its core.
**Depends on:** T234 (the Amiga cores' Frame follow); T308, T309, T310 (the other c64scpu work of 0.3.4, same agent); T316 (the other
work on `amiga1200` and `zx`, same agents).
**Milestone:** M3.

Open (one line, as in the TODO table): Proposed 12-15 (Alex): D1-D2; causes not found yet; one part per core package

---

## §1 The problem

- **P1 The A1200 does not always boot an HDF (#232).** Release 0.2.0 onward. AmigaVision (`.hdf`, about 10 GB) on exFAT, Kickstart 3.1
  (40.068). Ezella-Garnie (2026-12-06): after the core loads with the saved config, the boot starts, stops after about 8 s with a black
  screen; a second reset (C= RUN/STOP R, without the menu) boots. agent725 (2026-12-14): from SD and from USB the core hangs between 40 %
  and 50 % of the boots. Alex boots it every time with his config "AmigaVision" (both HDFs mounted, Chip 2M, Slow 1M, Fast 32M Zorro III).
  Alex asked both reporters on 2026-12-14 for the Kickstart config (bug report from F8), the exact paths and file versions and the
  procedure; no answer yet. The cause is not known: the IDE/HDD path of the gateware, the timing of the app's mount at start, or the
  config's RAM layout.
- **P2 Willy jumps by himself (#291).** Release 0.3.0. Manic Miner and Jet Set Willy (`.sna`, `.z80`): after ENTER Willy jumps
  continuously without input, no joystick plugged in; switching Kempston off in the Input menu does not help. The cause is not known: a key
  of the Spectrum's matrix held (the C64 keyboard's mapping), or a port bit read as pressed.
- **P3 The SuperCPU core's sound pops (#347).** Release 0.3.2, C64U. Elrondo46: the sound stutters and pops in the Popel demos (video
  2026-12-14, near the end of the film); core 0.2.0 does not, 0.3.2 does; SuperCPU ROM 2.04. Alex, ROM 1.40, hears no difference between
  0.2.1, 0.3.1 and 0.3.2. The difference of ROM version is the first lead (a ROM must not change hardware timing; if it does, that is the
  bug). The same core gets T308 (the SID settings) in 0.3.4.
- **P4 The diag delivery lacks its EDID task (#373, from #314).** zildac (2026-12-14) had to copy `edid.toml` from the source into `diag/tests/`
  before "Save the screen's EDID" worked. The task starts the shipped file `tests/edid.toml` (`cores/diag/app/lib/portdiag.cc:425-433`);
  the file is `cores/diag/sd/tests/edid.toml`, and `cores/diag/sd` is a folder of the diag lane's delivery (T260 D6). Which delivery he
  used and why it lacked the file is not read yet.

Parts: P1-P4 above, one per core; each is found and fixed in its core's package.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | The cause of the hang is named with the evidence (a log line, a register, a trace), then 20 boots of AmigaVision from the reporters' setup boot to Workbench, none hangs. | the evidence in §5; 20 boots | board (Alex) |
| S2 | P2 | Manic Miner and Jet Set Willy from `.sna` and `.z80`: after ENTER, without input, Willy stands for 30 s; the keys and a Kempston joystick still move him. | the core's test of the input path; the two games | the core's unit test; board |
| S3 | P3 | The Popel demo with SuperCPU ROM 2.04 and 1.40: no pop or stutter at the place of the video; the cause is named in §5. | an audio capture compared to core 0.2.0 at the same place | capture; board (Alex) |
| S4 | P4 | The diag delivery of the next release holds `tests/edid.toml`; "Save the screen's EDID" works from a fresh unpacked delivery without copying a file. | the delivery's listing; the task from it | CI; board |

## §3 Decision

- **D1 (Alex, 2026-12-15, translated):** "lay down the specs and the missing issues with the 0.3.4 tag." The four parts are one spec; each
  part keeps its issue.
- **D2 (Alex, 2026-12-15, translated):** "Important to me is to bundle the cores, so not 1 agent builds the cores with the setting and then
  another the Amiga and another the zxnext." The work of 0.3.4 is cut per core: one agent per core takes every part of every spec that
  touches that core, and the core's bitstream is built once.

## §4 Out

- New features of the three cores (T308, T309, T310, T316 are their own specs, done by the same agents).

## §5 Decisions taken while building

### diag (pkg034-diag)

- **P4, read 2026-12-15.** The delivery zildac used is the pre-release `main-eaf3714b` of `Jondalar/trx64mc-builds` (the link of the #314 answer: "Download `diag.cor` ... copy it into the folder with your other cores"). That pre-release holds `diag.cor` (3176624 bytes) and `SD.zip` (22930 bytes); `SD.zip` lists 24 entries `cores/diag/...`, among them `cores/diag/tests/edid.toml` (343 bytes). `unzip -Z1` of that `SD.zip` against `find cores/diag/sd` of the source tree: the same 24 paths. `main-4bcf94c0` (the commit of 0.3.3) carries the same `SD.zip` (22930 bytes, `cores/diag/tests/edid.toml` listed). The release bundles `trx64mc-0.3.2.zip` / `0.3.3.zip` and their `v0.3.x-<sha8>` pre-releases hold no diag file at all (0 entries; by design, `tools/make_release_mc.sh`, T239.5 D21).
- **Cause:** not the delivery step. `diag.cor` does not contain `tests/` (`cores/diag/mono/core.toml` excludes `cores/diag/sd`); the files are only in `SD.zip`, and the answer in #314 named `diag.cor` alone and not `SD.zip`, so the card had no `cores/diag/tests/edid.toml` until he copied it from the source. No file is missing from the delivery; nothing in `ci/` or `tools/` changes.
- **S4:** the listing of the current delivery's `SD.zip` above shows `tests/edid.toml`; the unpacked-delivery task run is board (Alex): unzip `SD.zip` at the card root beside `cores/diag.cor`, run "Save the screen's EDID".
