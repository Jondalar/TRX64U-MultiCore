# T345 — The diag core switches every LED line by itself, so a user can find out what P6 drives

**Status:** IN PROGRESS (2026-12-22).
**Repo:** TRX64U-MultiCore, `cores/diag/app` and `cores/diag/sd/panels`. No gateware change.
**Number:** T345.
**Origin:** issue #430 (LEDs at the P6 header). Alex, 2026-12-22 (translated): "Can't that be done with the diag core? We should know the pins from the xdc. Then a test in diag where
they can be switched separately, in an overview. Then the user can 'measure' it himself until it fits, and afterwards we have what we need."
**Depends on:** T260 (pin bank, panels).
**Milestone:** M3.

---

## §1 The problem

The issue asks for a two-colour LED or two LEDs at P6, each with a function of its own. The FPGA has three case LED lines (`LED_CASE1n` H19, `LED_CASE2n` H17, `LED_CASE3n` G17) and the two lines
of the LED strip (`LED_DATA` M15, `LED_CLOCK` R14). `case_leds.v` drives the first two; the third is held off in every core. Nobody has recorded which of them reach P6, on which pin, and which level lights an LED.

- **P1** Each line switched alone, all of them visible in one list. **P2** The lines go back to normal afterwards. **P3** The user can send the result.

The bitstream can do it already: the lines are pins 85 to 90 of the bank. Panel rows only write registers so far; the pins are driven by the probe engine.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1 | Panel "LED lines": LEFT / RIGHT on a row sets Normal, Low, High; the engine's program drives exactly the lines that are not Normal | unit `panel` on the engine model |
| S2 | P2 | "Defaults" and leaving the panel release every line; a line the bank does not let drive, or an unknown pin, is an error with the line of the file | unit `panel` |
| S3 | P1, P3 | On the board with an LED at P6: which row and which level lights it | board: Alex or the reporter |

## §3 Decision

- **D1** A panel row may name an LED line of the pin bank as its register: `reg = "pin.LED_CASE1n"`. Its values are 0 Normal (released), 1 Low, 2 High. Only the six LED lines have such a name.
- **D2** A change stops the engine, loads one DRIVE per line that is not Normal and a WAIT_USER, and runs it. The lines are released for some microseconds in between. Leaving the panel stops the engine.
- **D3** `panels/leds.toml` lists the six lines with their FPGA pin.

## §4 Out

- The function per LED in the host and the cores (#430 itself): a spec of its own once P6 is known.
- Data for addressable strips: the panel sets levels only.

## §5 Built

- 2026-12-22: `panel.cc` (pin rows on the probe engine), `pdnames.cc` (the six names), `panels/leds.toml`. S1 and S2: unit `panel`, 137 checks on the engine model, the names compared with the
  generated pin table; the diag lane's unit, service and API steps green. The bitstream is unchanged. Open: S3 on the board.
