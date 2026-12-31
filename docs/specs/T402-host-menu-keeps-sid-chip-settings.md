# T402 — A SIDKick in a SID socket keeps its settings while the host menu is open

**Status:** PROPOSED (2026-12-31).
**Repo:** TRX64U-MultiCore, host gateware (`host/host_pins.v`) and its copies in the cores' port lock (`portlock_clk.v`), if the measurement confirms §1.
**Number:** T402.
**Origin:** Alex, 2026-12-31, on the finding of T371 §10 (translated): "Let us do this right once, please."
**Depends on:** the board measurement M0 below (the C264 0.7.0 test core, T371 §10); T135 D6a (the clocks run while RESET is held, for the Kung Fu Flash).
**Milestone:** after 0.4.1 (a new host bitstream; not part of PR #574).
**Architecture:** open.

Open (one line, as in the TODO table): read in the chip's source, not measured; M0 with the C264 test core first; then architect, D1

---

## §1 The problem

- **Who:** everybody with a SIDKick pico in a SID socket of the board.
- **What happens:** while the host menu is open the port's RESET is low and PHI2 runs (`host/host_pins.v`: `SLOT_RST_O = 1`, `SLOT_PHI2` from `cnt`). The SIDKick pico counts PHI2 cycles while RESET is low (its source,
  `Source/SKpico.c`; README line 319): 4,000,000 (about 4 s) and it changes its bus timing, 8,000,000 (about 8 s) and it takes its factory settings; it does so when RESET goes high, and writes them to its flash. RESET goes
  high at the next core start that opens the port.
- **Why it matters:** what a person has set in the chip (model, volume, DigiBoost, second SID) is lost without a word. By reading only; nobody has measured it yet.

Parts: P1 the host menu; P2 the same lock in the cores (closed while no core part uses the port); P3 the Kung Fu Flash and other cartridges must stay as they are (T135 D6a).

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| M0 | P1 | The chip's bytes 54, 55, 56 after a stay in the host menu of more than 10 s: 3, 12, 4 are the traces of the factory reset | board, the log line of the C264 test core |
| S1 | P1 | A mode set and saved in the chip is still there after 60 s in the host menu and a core start | board |
| S2 | P1 | At the pins RESET is never low for more than 2 s of PHI2 cycles without a break | bench of `host_pins` |
| S3 | P2 | The same with a core running that has the lock closed | bench, board |
| S4 | P3 | A Kung Fu Flash in the port starts as before after the host menu | board; Alex or a tester with one |

## §3 Decision (proposed, for the architect)

- **D1 A short break in RESET:** RESET goes high for about 100 PHI2 cycles every 2 s, everything else as today. The pico then only restarts; its count begins again. A cartridge sees one more reset.
- Not taken: stopping PHI2 (T135 D6a: the Kung Fu Flash then restarts itself again and again); leaving RESET high in the menu (a cartridge would run on a bus without a machine).

## §4 Out

- Repairing settings that are already lost: the person sets them again with the chip's own program.
