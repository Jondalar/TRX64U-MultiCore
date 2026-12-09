# T290 — A stock firmware started from the host sees the C64 Ultimate keyboard board (#285)

**Status:** PROPOSED (2026-12-10), building on `exp-285-bling-delay`.
**Repo:** TRX64U-MultiCore — host gateware (`host/`, configuration speed, `BLING_LED` gate, boot ROM), host application
(`host/app/lib/`: the stock flash copy, the fast-start record, the ESP32 power cycle).
**Number:** T290 (registry: `TODO.md`).
**Origin:** issue #285 (Starlight); Alex 2026-12-10, translated: "build that, so 1, 2, 3, 4, and then we test it".
**Depends on:** T112/T115 (the legacy start of a stock `.cor` through a flash copy and IPROG, `host/app/lib/legacy.cc`).
**Milestone:** M2.

---

## §1 The problem

A tester starts Commodore 1.2.1 (or another stock firmware) from the host. Its LED Lighting page shows only "LED Strip (if
installed)" and the keyboard lighting stays off. Flashed natively, the same firmware shows the keyboard and starts the rainbow.

Measured on Alex's board, 2026-12-09/10 (boundary-scan SAMPLE of G18 `CIA_PWR_EN`, J16 `BLING_KEYB`, R16 `BLING_LED`; the
host's `BLING_KEYB` edge recorder; JPROGRAM at a set time after power-on):

| Stock gateware configured after power-on | Keyboard board detected |
|---|---|
| 1.075 s (JPROGRAM at 0.001 s) | yes |
| 1.576 s (JPROGRAM at 0.502 s) | yes |
| 2.142 s (JPROGRAM right after the first configuration) | no |
| any reload without a power-on (JPROGRAM, IPROG) | no |

- **P1 The announce is once per power-on.** The keyboard board sends one byte (0x4C) to J16 after power-on and never again until
  the next power-on (the menu's ESP32 power cycle counts: the rainbow came after it). Only the stock gateware sets
  `BLING_RX_FLAGS` bit 2 from it; the application only reads the bit and waits for it forever when it is 0.
- **P2 The host is too slow.** Today the stock firmware starts about 13.5 s after the host's configuration (host application,
  menu, staging, IPROG). The deadline lies between 1.576 s and 2.142 s after power-on.
- **P3 Both bitstreams load slowly.** Stock 1.2.1 and our host both load SPIx1 with the same COR0 (`0x02223FE5`); the stock
  configuration takes 1.07 s. The host bitstream is 1,604,761 bytes compressed. The flash is a W25Q128JV; only D0/D1 are in
  Gideon's XDC, so quad SPI is not available; dual output read (0x3B) uses the same two lines.
- **P4 The host takes the announce.** The host's `bling_io` sends WS2812 frames from its configuration on; in the first
  measurement the byte came 0.3 ms into that frame, so the host can trigger the one announce before any stock gateware runs.
- **P5 A start from the menu has no power-on.** The board announces only after a power-on, so a menu start needs one.

## §2 Scenarios — what proves it is solved

```gherkin
Scenario: S1 direct start of a stock core detects the keyboard
  Given boot.cfg direct=1 with a stock .cor (Commodore 1.2.1) as the default, its flash copy written
  When  the board is powered on (switch or ESP32 power cycle)
  Then  the stock firmware runs, the LED Lighting category lists the keyboard (not "LED Strip (if installed)"), the rainbow runs
  And   its gateware is configured at most 1.5 s after power-on (boundary-scan log)
```
Proof: board; REST read of the stock firmware's LED category after an ESP32 power cycle, the bscan timing log, Alex's eye once.

```gherkin
Scenario: S2 menu start of a stock core detects the keyboard
  Given the host menu, a stock .cor in the list
  When  the person starts it
  Then  the host arms a one-shot fast start and triggers the ESP32 power cycle; the stock firmware comes up with the keyboard
  And   the next power-on after it returns to what boot.cfg says (the one-shot is used up)
```
Proof: board, REST.

```gherkin
Scenario: S3 the menu stays reachable
  Given S1's configuration
  When  C= or fire on port 1 is held at power-on
  Then  the host menu comes up; no fast start
```
Proof: board (Alex holds the key once).

```gherkin
Scenario: S4 the host still boots and updates
  Given the host bitstream loaded with the faster configuration (dual SPI, higher CCLK)
  When  the board is powered on with direct=0, and a host update (.txu, .ue2) is run
  Then  the host menu comes up; the update writes and the board starts the new host
```
Proof: board.

```gherkin
Scenario: S5 a broken fast start never leaves a dead board
  Given a fast-start record or flash copy that is damaged, missing or for another bitstream
  When  the board is powered on
  Then  the host starts normally (menu or today's direct start); nothing is erased by the boot ROM
```
Proof: unit tests of the record parser and the header patch (negative controls allowed: flash persistence), one board start
with a record whose CRC is wrong.

```gherkin
Scenario: S6 the stock picture is right after a fast start
  Given S1 or S2
  Then  the stock firmware's picture has HDMI and its border in place (the CDCE clock bytes legacy_clocks() sets today)
```
Proof: Alex's photo.

```gherkin
Scenario: S7 our own cores are unaffected
  Given the host menu
  When  trx64u and another core with keyboard lighting start
  Then  their keyboard lighting works as before
```
Proof: board.

## §3 The decision

- **D1** (Alex 2026-12-10, point 2) The **boot ROM** does the fast start: it reads a fast-start record from a fixed flash place,
  samples C= and fire (as `menukeys_sample()`), copies the stock application from flash into DDR2, writes the handover page and
  the clock bytes the record holds, and issues IPROG to the flash copy. No hashing on the way: the record carries a CRC32, the
  FPGA checks the bitstream's own CRC. Any doubt = normal host start.
- **D2** (point 1) The **host bitstream loads faster**: dual SPI and a higher CCLK in `host/pins.xdc`.
- **D3** (Alex 2026-12-10: "Ja patch den Bitstream im Flash / DDR2 dann") The **flash copy** of a stock bitstream gets a
  patched header: dual SPI (BSPI, read opcode 0x3B), a higher CCLK (COR0), the CRC made right. The vendor file on the medium is
  not changed. Note: BSPI is written before RCRC (outside the CRC), COR0 after it (inside).
- **D4** (point 3) The host keeps **`BLING_LED` silent** from its configuration until the host application enables it.
- **D5** (point 4) A **menu start** of a stock core writes a one-shot record and triggers the ESP32 power cycle (as the stock
  firmware's "Power Cycle"); the boot ROM marks a one-shot record used by programming a byte (no erase).
- **D6** (Alex 2026-12-10: "Ja, darfst du selbst auslösen klaro") The session may trigger the ESP32 power cycle itself for the
  T290 board tests.

## §4 Deliberately out

- No change to Gideon's or Commodore's applications or to the files on the medium (Alex 2026-12-09).
- Quad SPI: D2/D3 of the flash are not in Gideon's XDC.
- Detection after a reload without a power-on: impossible (P1).

## §5 Building

(filled in while building)
