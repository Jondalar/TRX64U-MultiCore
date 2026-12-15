# T310 — The SuperCPU core runs cartridges (.crt) behind the 65816 and starts programs with Mount & Run; the REU leaves the core

**Status:** PROPOSED (2026-12-14, Alex). Scope decided (T182 D18); design questions open.
**Repo:** TRX64U-MultiCore — `cores/c64scpu/` (gateware: the REU out, the 65816's hold for the app's DMA), its core app (`cores/c64scpu/app/`:
`sdk.toml` takes the cartridge block, `gateware.toml` describes the cartridge page), the shared cartridge library (`coreapp/cores/c64_cart.cc`),
benches under `cores/c64scpu/sim/`. Program and cartridge data of third parties never go into a repository.
**Issue:** [#331](https://github.com/Jondalar/TRX64U-MultiCore/issues/331) (0.3.4)
**Number:** T310 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-14, with `Space_Harrier_scpu.crt` (translated): "for 0.3.4 SuperCPU things pile up as one topic ... can you look at
them again, also whether we could get basic cartridge support in? I learn that you can actually plug a cartridge into the back of the SuperCPU."
Then, asked about T182 D15: "did the SuperCPU have an REU? ... the thing has the 16 MB RAM anyway" and "Yes, REU out exactly" (T182 D18).
Then: "that is so isolated, you can start it on a branch already, as one SuperCPU branch" (with T308, T309 and T311).
**Depends on:** T182 (the core; its 5.9 found the gaps), T33/T154 (the cartridge descriptors and the flash responder of `c64_cart_desc.h`).
**Milestone:** M3.

---

## §1 The problem

**Who.** A person who runs SuperCPU software on the c64scpu core, and the testers of #331 (Elrondo46: Space Harrier SCPU exists only as a `.crt`,
https://csdb.dk/release/?id=266559).

**What happens today.**
- **P1 No cartridge.** The core app cannot start a `.crt`: the core's `sdk.toml` takes no cartridge block and its `gateware.toml` does not describe the
  cartridge page ("Not described: ... the cartridge page 4"). The gateware has the slot already: `cart_slot_c64u` with the descriptor model (926 LUT),
  `cart_fill_c64u` (206 LUT) and the real port `slot_port_c64u` (139 LUT) are in the routed build of integration run 49303568998
  (`c64scpu_mono.utilization_hier.rpt`), and the 65816's map takes `{~game, ~exrom}` (`scpu_mem.v:116`). Not proven: a cartridge behind the 65816
  (T182 S12 was never run).
- **P2 No Mount & Run.** The app's DMA (Mount & Run, PRG inject, `c64_go`) starts only while the CPU is held on a read (`c64_top_c64scpu.v:1995`); at
  20 MHz in SRAM code that never happens (T182 5.9 gaps (b) and (f)). A program from the Library starts only through the drive.
- **P3 The REU is dead weight.** `c64_reu` (783 LUT, routed) is in the build, the app never switches it on, and it shares the DDR2 block
  `0x01000000-0x01FFFFFF` with the cartridge image. A SuperCPU has no REU (T182 D18).

Measured file of the origin: `Space_Harrier_scpu.crt`, 1,050,688 bytes, CRT hardware type 19 (Magic Desk), EXROM 0, GAME 1, 128 CHIP packets of
8 KiB at `$8000`, banks 0-127 (1 MiB, ROML only).

## §2 Scenarios

To be written with the design (one question at a time with Alex). Proofs named so far: the cartridge bench of T182 S12 with our own generated
images; Space Harrier SCPU on the board by hand; a hierarchy report without `c64_reu`.

## §3 Decisions

- **D1 (Alex, 2026-12-14, T182 D18):** the REU leaves the c64scpu core; step 7 of T182 is the cartridge behind the 65816 and the app's Mount & Run.
- Carried over from T182 until Alex changes them: D6 (the pass-through port as in the C64 core), D13 (every cartridge type of `c64_cart_desc.h`,
  EasyFlash 3 and the flash write-back included), D14 (the cartridge blocks already in the build stay; no new VICE-modelled RTL).

## §4 Out

- The REU (D1).

## §5 While building
