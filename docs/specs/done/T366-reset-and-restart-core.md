# T366 — Every core has the same two actions: Reset, and Restart Core, which starts the whole unit again

**Status:** DONE (2026-12-30): in every core with SDK 0.10.0, board PASS with the A1200, #429 closed. The state before the release is in §5.
**Repo:** trx64-mc/sdk-foundation (core app base: menu, `boot.cc`), then every core with the SDK that carries it; the manual here.
**Number:** T366.
**Origin:** Alex, 2026-12-26 (translated): "I think we need Reset, Restart Core (reloads roms, full unit) as options in general. Then the restart core option in F8
can go." The same wish came from a tester (#429).
**Depends on:** nothing. Goes with the next SDK release (#515, #519), so that the cores are rebuilt once.

---

## §1 The problem

- **P1 The names and places differ.** F1 has "Reset" and, in the cores with ROMs, "Reload ROMs, reset" ("Reset Amiga", "Reload Kickstart, Reset"); F8 has "Restart core".
- **P2 Restart core is not a full restart.** `boot_restart` (`coreapp/src/boot.cc`) reads the ROMs again, clears the RAM where the core declares it
  (`cold_ram_bytes`), writes the settings and releases the machine. The gateware is not loaded again: what no reset reaches keeps its value.
- **Seen:** C264 and CPC stay broken after a crash, a second SNES game does not start (#429). Amiga 1200, 2026-12-26: AmigaVision mounted in the menu over another
  hard disk stopped with "Read 2 Error 173" (block outside the disk), because the gateware kept the old disk's size; only a new load of the core helped. That defect is
  repaired in the Amiga cores by itself (trx64-mc/amiga 324b65f); it shows what a restart has to reach.

## §2 Scenarios

- **S1** Given any core, when F1 opens, then it shows `Reset` and `Restart Core` under these names, and no other reset or reload row of the base; F8 has no `Restart core`.
  Proof: golden menu lists, emulator picture.
- **S2** Given a running core, when `Reset` is chosen, then the machine is reset as today and the menu closes. Proof: board.
- **S3** Given a core whose machine hangs or whose RAM is full of a crashed program, when `Restart Core` is chosen, then the core is in the state of a start from the
  host menu: gateware loaded again, RAM and registers at their start values, ROMs read from the medium again, settings applied. Proof: board, C264, CPC, SNES (#429).
- **S4** Given a changed ROM file, when `Restart Core` is chosen, then the new file runs. Proof: board.

- **S5** Given a running core with other media and settings, when a config is loaded, then the core starts again from its start state with the config's settings and media. Proof:
  board, Amiga 1200: Horst's Workbench runs, load the AmigaVision config.

## §3 The decision

- **D1** (Alex, 2026-12-26) Two actions in every core: `Reset`, and `Restart Core` (loads the ROMs again, the full unit). `Restart core` leaves F8.
- **D4** (Alex, 2026-12-26, translated: "It happened to me with Load Config. That should then do a core restart, not only a reset.") Loading a config restarts the core as
  `Restart Core` does, with the config's settings and media. The AmigaVision error of P2 came up this way. How: the core starts again with the config named, as the host menu
  starts a core with a config (proposal).
- **D2** (proposal) Both stand in F1, first in the list. `Restart Core` takes the place of "Reload ROMs, reset" and "Reload Kickstart, Reset".
- **D3** (proposal) `Restart Core` loads the core's own bitstream and application again, as the start from the host menu does, instead of a list of registers per core.
- **D5** (Alex, 2026-12-27) Disks, tapes and cartridges that are inserted stay inserted over `Restart Core`, as in a real machine that is switched off and on.

## §4 Deliberately out

Nothing decided.

## §5 Building

**D4, Load config (2026-12-26; Alex: "Build that in too, please. Into the SDK as well! Load config starts the core completely new."):**
- Core side (sdk-foundation, SDK 0.8.2): `config.load` and the menu's job write the pending media back, then leave through the way back to the host with a request in the hand-over page
  (`handover_restart_request`: the .cor, the config). No slot is touched before.
- Host side (0.4.0): `direct_restart` (`hostui.cc`) takes the request at the start of its decision and starts that .cor with the config, without key window or menu; C= or fire held, a file that
  is gone or a start that fails bring the menu with the reason.
- The host tells the core that it knows the request (`restart=1` in the start file). Under an older host, and for a core started with a patch, Load config changes the media and resets, as before.
- Proof: `tests/hostapp/emu_t366.sh` with the real host application and the Amiga 1200 on SDK 0.8.2: 0 FAIL; unit tests in `test_handover.cc` and `test_media_mounts_engines.cc`.
- Board, 2026-12-26: Alex on the test cores (SDK 0.8.2, bitstreams 324b65f2) and host 60a487ed, translated: "Amiga works!" The single steps (Load config, disk change by hand,
  back to the host menu) are not ticked on the Board Test page.
- `Restart Core` itself (D1 to D3, D5) uses the same way; being built for the next SDK.
