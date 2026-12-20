# T330 — The host's TLS work runs on a crypto co-processor next to the RISC-V where the measurement shows it pays

**Status:** IN PROGRESS (2026-12-20): AES-GCM and ECC blocks built and on the board (0.3.6); open: S2 (board profile), the SHA-256 block (D4). Before: PROPOSED (2026-12-19).
**Repo:** TRX64U-MultiCore — host gateware (`host/`), host application (the TLS client of T239.4.2), tools for the profile.
**Number:** T330 (registry: the table in `TODO.md`).
**Origin:** Alex, 2026-12-19 (translated): "Idea: we have an FPGA after all ... why not put a CoPro into the host (it becomes a large
core and the partials go away) that does it in hardware, next to the RISC-V?" and, once the three partial cores were in their own
repositories (T329): "Then we can already start the large-core host, with the CoPro in it."
**Depends on:** T284 P1 (the host as one full bitstream without the partition: the area of `pb_l2` becomes free), T239.4.2 (the
host's TLS client), the measurement of S1/S2 for the choice of the block.
**Milestone:** M3.

---

## §1 The problem

The host downloads cores from the registry over HTTPS (T239.4.2): TLS on the RISC-V in software. Measured in ue2emu on 2026-12-19
(an install of Amiga 0.4.0, 3.3 MB, comment in #437):

| Step | Time |
|---|---|
| github.com, full handshake (the session was refused again) | 11.3 s |
| redirect, release-assets resumed | 2.5 s |
| transfer of the 3.3 MB | 84.0 s (about 39 KB/s) |
| from the last byte to "installed" | 24.6 s |
| total | 123.4 s |

Where the CPU time goes inside these steps is not measured: the handshake is most likely ECDHE and the certificate's ECDSA (big-number
arithmetic), but the 84 s can be AES-GCM, lwIP's TCP window or the emulator's network model, and the 24.6 s can be SHA-256 or the
writes to the SD card. Nothing of this was measured on the board.

Parts:
- **P1 Profile.** Where the RISC-V spends its time during a handshake and a download, per function group (big numbers / ECP,
  AES-GCM, SHA-256, TCP/IP, file system and SD writes, the rest), in ue2emu and on the board.
- **P2 Choice.** Which block (or none) pays, from P1's numbers.
- **P3 Gateware.** The chosen block in the host bitstream (after T284 P1): area, timing, the bus to the RISC-V.
- **P4 Driver.** The TLS library uses the block; known-answer results equal the software path.
- **P5 Effect.** Handshake and download time on the board before and after.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test (bench / board step) | Where it runs |
|---|---|---|---|---|
| S1 | P1 | A profile of the host application over one github.com handshake and one core download gives the share of each function group. | program-counter samples in ue2emu, mapped to functions by the host app's map file; the table goes into §5 with its report line | ue2emu |
| S2 | P1 | The same profile on the board. | program-counter samples over JTAG (`tools/trxdbg.sh`) during an install; table in §5 | board session |
| S3 | P2 | The block (or none) is chosen from S1 and S2 and recorded as a decision with the numbers. | §3 entry with Alex's decision | spec |
| S4 | P3 | The host bitstream with the block routes; WNS not negative; its LUT/DSP/BRAM cost recorded. | Vivado report lines of the host job | CI bitstream |
| S5 | P4 | The driver's results equal the software path for the standard test vectors of the chosen algorithm. | host-app test unit with the vectors, against a model of the block | apptests |
| S6 | P5 | A core install on the board is measured before and after; the step the block serves is faster by the measured amount. | board, timed install, host log | board session |

## §3 Decision

- **D1 (Alex, 2026-12-19).** The CoPro goes into the host, next to the RISC-V; the host becomes a large core (T284), so the block costs
  area only in the host's bitstream, not in every core.
- **D2 (Alex, 2026-12-19, "Yes").** Measure first, then build: S1 and S2 come before any gateware; the block follows from the numbers
  (S3), not the other way round.

- **D3 (Alex, 2026-12-19, "Do 1").** S1 samples the program counter through ue2emu's monitor (`fw` reads the RISC-V registers) about
  20 times a second during a handshake and a core download, and maps the samples to function groups by the host app's symbols; no
  change to the emulator. The sampler is committed as a tool, not kept as scratch.

- **D4 (Alex, 2026-12-19, after S1).** "Yes, but since we now have so much room, why not ECC too?" (translated): the CoPro gets all three
  blocks: AES-GCM (the transfer, 61 % of its samples), SHA-256 (13 % of the transfer, 84 % from the last byte to installed) and ECC
  (the handshake, about 73 % with the big numbers' memcpy; every F5 list load and every download starts with one). Built in that order;
  each block's LUT/DSP/BRAM cost is measured in its host run (S4). Q1 is answered by this.
- **D5 (Alex, 2026-12-20, "Yes please").** The AES-GCM block is built now, on a branch over `t284-large-host` (the flat host: 12,090 of
  32,600 LUT and 24 of 75 block-RAM tiles in use), before S2 is measured on the board; S2 stays open and measures before and after (S6).

- **D6 (Alex, 2026-12-20, "Ok, do all 3 please", the three handshake levers of #437; T331 P1).** The ECC block comes now, before
  SHA-256 (#446): a modular arithmetic unit for P-256 and P-384 on an operand RAM (Montgomery multiplication, modular add and subtract),
  page 0xD, CAPS2 bit 3. The point arithmetic (Jacobian double and add, the scalar ladder, the inversion) stays in C in the registry app
  and replaces mbedTLS's point multiplication for both curves when the probe passes; any other curve and a failed probe keep the software
  path. The AES-GCM block goes to integration as it is (#445); the board passed its install on 2026-12-20.

## §4 Out

Nothing yet.

## §5 Decisions taken while building

- **S1 measured (2026-12-19, ue2emu, host 0.3.5 package 325ce6a7).** `tools/emu_pcprof.py` (branch `t330-profile`, 78c8f35bd) sampled the
  program counter through the monitor (`fw`, 5.6 ms per call, the machine does not pause; 0.999 emulated s per wall s) at 20 per second
  during an F5 install of Amiga 1200 0.6.0 (3,292,299 bytes). The TLS code is in the app `registry.u2a`, not in `hostapp.elf`; its ELF was
  rebuilt from the release tree, byte-identical `.u2a` (sha256 8650475b...817d6), so the symbols are exact. Phases (console stamps): full
  handshake github.com 11.25 s, redirect 0.6 s, resumed handshake release-assets 2.5 s, transfer 84.2 s (39 KB/s), last byte to
  "installed" 24.0 s. Share of samples (%):

  | Group | full handshake (239) | resumed (53) | transfer (1686) | last byte to installed (480) |
  |---|---|---|---|---|
  | big numbers / ECP | 50.2 | 35.8 | 0 | 0 |
  | AES / GCM | 1.3 | 0 | 61.3 | 0 |
  | SHA-256 | 0 | 0 | 13.4 | 84.2 |
  | other TLS / X.509 | 6.3 | 1.9 | 0.4 | 0 |
  | TCP/IP (lwIP) | 0 | 0 | 0.1 | 0 |
  | file system and SD (`sdio_crc16`) | 0 | 0 | 0.1 | 13.8 |
  | idle | 4.6 | 9.4 | 5.0 | 0 |
  | rest | 37.7 | 52.8 | 19.8 | 2.1 |

  In "rest", `memcpy`/`memset` by caller (`ra`): full handshake 55 of 63 from big numbers; transfer 45 of 60 from TLS record handling; the
  rest of the transfer is mostly LVGL redraw (`get_selector_style_prop`, `lv_draw_sw_blend_color_to_rgb565`). Top functions in the
  transfer: `gcm_mult` 43.7 %, `mbedtls_internal_aes_encrypt` 13.5 %, SHA-256 `block` 13.4 %. Read from the result: the transfer is
  CPU-bound (idle 5 %), not network-bound. The configuration chooses size over speed: `vendor/mbedtls/include/mbedtls/mbedtls_config.h`
  sets `MBEDTLS_AES_FEWER_TABLES`, `MBEDTLS_SHA256_SMALLER`, `MBEDTLS_ECP_WINDOW_SIZE 2`, `MBEDTLS_ECP_FIXED_POINT_OPTIM 0`, and offers
  only AES-128-GCM cipher suites. The emulator's instruction timing is not the board's: S2 measures the same on the board.
- **The AES-GCM block's interface (coordinator, 2026-12-20, D5).** The block is page 0xC of the host's register window at 0x101A0000
  (`host/host_menu.v`, byte registers on the 8-bit `cw_*` bus in `cpu_clk`, 100 MHz), so it lives in the host only, and a large core,
  whose copy of the host has no such page, costs nothing. CAPS2 (0x101A0005) bit 2 says the page is there; without it the driver keeps
  the software path (ue2emu, older hosts, the large cores). The block does two primitives; the GCM mode (counter, lengths, tag) stays
  in mbedTLS:

  | Offset (0x101AC000 +) | Access | Meaning |
  |---|---|---|
  | 0x000-0x00F | W | KEY: the AES-128 key, byte i = key byte i (FIPS-197 order) |
  | 0x010-0x01F | W | DIN: the input block |
  | 0x020-0x02F | R | DOUT: AES-128 of DIN under KEY |
  | 0x030 | W | CTRL: bit 0 starts the AES block, bit 1 starts the GHASH product |
  | 0x031 | R | STATUS: bit 0 AES busy, bit 1 GHASH busy (DOUT and GY are valid when their bit is 0) |
  | 0x040-0x04F | W | GH: the hash subkey H |
  | 0x050-0x05F | W | GX: the GHASH operand X (read during the product: written again only when STATUS bit 1 is 0) |
  | 0x060-0x06F | R | GY: X times H in GF(2^128), bit order of SP 800-38D (bit 0 is the top bit of byte 0) |

  Byte 0 of every block is the first byte as mbedTLS holds it in memory. The driver writes KEY and GH only when they differ from what
  it last wrote (TLS switches between the two directions' keys). SHA-256 and ECC get pages and CAPS2 bits of their own later (D4).
- **AES-GCM block built (2026-12-20, branch `t330-aesgcm` over `t284-large-host`, pushed; #445).**
  - Gateware `host/crypto_aesgcm.v`: AES-128 in 11 clocks (one clock expands round 1's key, then one round per clock with the round key
    one round ahead in a register, so the state's path holds no key S-box); GHASH 8 bits of X per clock (16 clocks); 20 S-boxes as case
    tables (Vivado maps most of them to block ROM, below). yosys `synth_xilinx` estimate: 2,556 LUT, 376 MUXF7, 168 MUXF8, 1,049 FF; longest path 7 nodes
    (`abc -lut 6`, the state's round). Vivado's numbers and the timing of `cpu_clk` come from the branch's run.
  - Bench `host/sim/crypto/run.sh` (reference `ref_aesgcm.py`, every published value asserted there): `PASS tb_aesgcm errors=0 checks=31`
    (FIPS-197 C.1 and B, SP 800-38A F.1.1, the GCM spec's test cases 2 and 4: E(K,0) and every GHASH step, busy timing, key switch,
    start while busy), `PASS tb_menu_crypto errors=0` (through `host_menu.v`: CAPS2 = 0x06, page 6 and the EEPROM window untouched).
  - Driver `apps/registry/src/trx_crypto.c`; hooks under `TRX_CRYPTO_HW` in `vendor/mbedtls/library/aes.c` (+15 lines, the key from
    the first four words of the schedule) and `gcm.c` (+38 lines, a fifth acceleration beside AESNI); the Mac build of the TLS client
    sets `TRX_NO_CRYPTO_HW`. The probe takes CAPS2 bit 2 and one FIPS-197 C.1 block: in the `trx_io` of a large core bit 2 is the CPU
    write path, and `registry.u2a` is loaded only by the host app (`host/app/lib/regload.cc`), so the host's CAPS2 is the one read.
  - S5, unit `crypto` (`tests/hostapp/run_crypto.sh`, a C model of the block behind the driver's I/O seam): 39 PASS, 0 FAIL,
    `run_crypto: ok` - the vectors above and GCM test cases 3 and 14 with the block present and absent, a key switch between two
    contexts, an AES-256 context on the software path, a stuck and a wrong block falling back to software.
  - Size: +1,196 bytes of text (aes +96, gcm +284, driver 816), +4 data, +40 bss: `registry.u2a` from 49 to 50 clusters of 4 KiB on
    `/Flash` expected (a plain file, no run of clusters needed). The free clusters of `/Flash` are a sum (T297 §5.2): the largest free
    run is not known.
  - Vivado, run 50612818911 (`8abc2c1ec`, green, every job): host `host-8707055adf7ce861`, WNS +0.375 ns, 13,336 LUT (40.9 %; +1,246
    against T284's 12,090), 15,893 FF, 28.5 of 75 block-RAM tiles (+4.5); the block itself 1,213 LUT, 1,058 FF, 9 RAMB18 (Vivado put the
    S-box tables into block ROM, which is why it is half of yosys' LUT estimate). The unit `crypto` ran in the apptests (`test_crypto: ok`);
    registry.u2a was built in the host lane.
  - Board, 2026-12-20 (branch run 50618390571, host `49d76c58`, the `.txu` through F3/U): Defender 0.3.3 (3,120,481 bytes) installed
    from F5 through the block and starts; from Alex's video, 5 s a frame: about 15 s to connect to github.com, about 35 s of bytes
    (about 90 KB/s), then 25 s and more at 100 % (the read-back, T331 P2). S2 is not measured: `tools/trxdbg.sh` has no program-counter
    sampler.
- **The ECC block's interface (coordinator, 2026-12-20, D6).** Page 0xD of the host's register window (0x101AD000 +), `cpu_clk`, byte
  registers like page 0xC; CAPS2 bit 3 says the page is there.

  | Offset (0x101AD000 +) | Access | Meaning |
  |---|---|---|
  | 0x000-0x2FF | R/W | The operand RAM: 16 slots of 48 bytes, slot k at k * 0x30, little-endian (byte 0 the lowest). A 256-bit operand uses the slot's first 32 bytes. Slot 15 holds the modulus p. Read and written only while STATUS bit 0 is 0 |
  | 0x300-0x303 | W | N0: -p^-1 mod 2^32, little-endian |
  | 0x304 | W | DST: the result's slot (bits 3:0) |
  | 0x305 | W | A: the first operand's slot (bits 3:0) |
  | 0x306 | W | B: the second operand's slot (bits 3:0) |
  | 0x307 | W | CTRL: bits 1:0 the operation (0 Montgomery product A * B * 2^-32n mod p, 1 A + B mod p, 2 A - B mod p), bit 2 the size (0: n = 8 words, 256 bits; 1: n = 12 words, 384 bits); writing it starts the operation |
  | 0x308 | R | STATUS: bit 0 busy |

  The operands are below p; the result is below p. DST may be A or B. The driver writes p and N0 when the curve changes and keeps
  values in the Montgomery domain (R = 2^32n; R^2 mod p from mbedTLS's big numbers).
- **ECC block built (2026-12-20, bundle `t331-036`, #446; S4, S5).** `host/crypto_ecc.v` on page 0xD, the driver in the registry app's mbedTLS
  (`apps/registry/src/trx_ecc.h`). The first host run of the bundle (3f3df7b7) missed timing, WNS -0.169 ns on `cpu_mmcm`: `ecc/state_reg` -> RAMD64E
  read -> CARRY4 chain -> the operand RAM's write data, 16 levels; the result word is now registered and written one clock later (828937208), the
  clocks per operation unchanged (Montgomery product 355 for n = 8, 627 for n = 12). Host run 50633893671 (82893720): "All user specified timing
  constraints are met", WNS 0.270 ns, WHS 0.051 ns; Slice LUTs 14,159 (43.43 %), registers 16,384, BRAM tiles 28.5, DSPs 37; `ecc` 766 LUT (596 logic,
  166 LUTRAM), 486 FF, 4 DSP; `crypto` (AES-GCM) 1,209 LUT, 1,058 FF, 9 RAMB18. Benches: `PASS tb_ecc errors=0 checks=7713`, `PASS tb_menu_ecc
  errors=0 checks=10`; the unit `run_ecc.sh` compares the driver with the software path.
- **S6, board (2026-12-20, bundle run 50636047303, host `97527276`, Alex's video, a frame every 2 s).** Amiga 0.5.0 (3,329,616 bytes) from F5:
  "Connecting to github.com" about 2-4 s (host `49d76c58` with AES-GCM only: about 15 s), about 35 s of bytes (about 95 KB/s; AES-GCM only: about
  90 KB/s), then about 11 s at 100 % (a second read-back, T331 §5.1, removed). The log: `github.com: handshake 1405 ms (full)`,
  `release-assets.githubusercontent.com: handshake 385 ms (resumed)`. The transfer did not get faster with the AES-GCM block: not measured where it
  goes (S2 is still open: `tools/trxdbg.sh` has no program-counter sampler). SHA-256 (D4) is not built.
